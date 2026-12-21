// Preferences → OS Integration runs its OS work off the GUI thread.
//
// A fake update-desktop-database on PATH sleeps, as a hanging helper or a
// slow (NFS) home directory would. The tests check that the event loop keeps
// running while changes are applied, that the page shows a busy state and
// returns to the right state, that overlapping requests are refused, and
// that closing or destroying the dialog mid-operation is safe.
//
// Linux only: every path is a temporary XDG data/config home (the dialog reads
// XDG_DATA_HOME and APPIMAGE like the application does); the live desktop
// integration directories are never touched.

#include "os_integration_page_wait.h"
#include "preferences/os_integration_page.h"
#include "preferences/preferences_dialog.h"

#include <QApplication>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTimer>

#include <algorithm>
#include <iostream>

using ketupaview::platform::IntegrationOptions;

namespace {

constexpr int helperSleepSeconds = 2;

bool check(bool condition, const char *message)
{
    std::cout << (condition ? "PASS: " : "FAIL: ") << message << '\n';
    return condition;
}

// Measures how long the GUI event loop goes without running a 10 ms timer.
class EventLoopProbe final {
public:
    EventLoopProbe()
    {
        timer_.setInterval(10);
        QObject::connect(&timer_, &QTimer::timeout, [this] {
            longestGapMs_ = std::max(longestGapMs_, sinceTick_.restart());
            ++ticks_;
        });
        sinceTick_.start();
        timer_.start();
    }
    [[nodiscard]] qint64 longestGapMs() const { return longestGapMs_; }
    [[nodiscard]] int ticks() const { return ticks_; }

private:
    QTimer timer_;
    QElapsedTimer sinceTick_;
    qint64 longestGapMs_ = 0;
    int ticks_ = 0;
};

// Runs the event loop until `done` or the timeout.
template <typename Done>
bool spinUntil(Done done, int timeoutMs = 20000)
{
    QElapsedTimer elapsed;
    elapsed.start();
    while (!done()) {
        if (elapsed.elapsed() > timeoutMs) {
            return false;
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents | QEventLoop::WaitForMoreEvents, 20);
    }
    return true;
}

// The helper's behaviour for the next operations.
void setHelper(int sleepSeconds, int exitCode)
{
    qputenv("KETUPAVIEW_TEST_UPDATER_SLEEP", QByteArray::number(sleepSeconds));
    qputenv("KETUPAVIEW_TEST_UPDATER_EXIT", QByteArray::number(exitCode));
}

bool installSlowHelper(const QString &directory)
{
    QDir().mkpath(directory);
    QFile script(directory + QStringLiteral("/update-desktop-database"));
    if (!script.open(QIODevice::WriteOnly)) {
        return false;
    }
    script.write("#!/bin/sh\n"
                 "sleep \"${KETUPAVIEW_TEST_UPDATER_SLEEP:-0}\"\n"
                 "exit \"${KETUPAVIEW_TEST_UPDATER_EXIT:-0}\"\n");
    script.close();
    return script.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner |
                                 QFileDevice::ExeOwner);
}

bool rowsDisabled(const QWidget &root)
{
    const auto boxes = root.findChildren<QCheckBox *>();
    return std::none_of(boxes.cbegin(), boxes.cend(), [](const QCheckBox *box) {
        return box->objectName().startsWith(QStringLiteral("osIntegration")) && box->isEnabled();
    });
}

QString appImageDesktopFile(const QString &dataHome)
{
    const QStringList entries = QDir(dataHome + QStringLiteral("/applications"))
        .entryList({QStringLiteral("ketupaview-user-*.desktop")}, QDir::Files);
    return entries.isEmpty() ? QString() : entries.first();
}

bool testPageAppliesInBackground(const QString &root, const QString &executable)
{
    bool ok = true;
    IntegrationOptions options;
    options.dataHome = root + QStringLiteral("/page-data");
    options.executablePath = executable;
    options.forceFilesystemBackend = true;
    options.appImage = true;

    OsIntegrationPage page(ketupaview::ViewerPreferences::defaults(), nullptr, options);
    auto *association = page.findChild<QCheckBox *>(QStringLiteral("osIntegrationAssociation"));
    auto *associationStatus = page.findChild<QLabel *>(QStringLiteral("osIntegrationAssociationStatus"));
    auto *activity = page.findChild<QLabel *>(QStringLiteral("osIntegrationActivity"));
    auto *error = page.findChild<QLabel *>(QStringLiteral("osIntegrationError"));
    if (association == nullptr || associationStatus == nullptr || activity == nullptr ||
        error == nullptr) {
        return check(false, "OS integration page has its rows and status labels");
    }
    page.show();
    ok &= check(page.isBusy() && !page.isApplying() && rowsDisabled(page) &&
                    !activity->isHidden() && !activity->text().isEmpty(),
                "the page opens at once and reads the state in the background");
    ok &= check(preferences_test::waitForOsIntegrationIdle(page) && association->isEnabled() &&
                    !association->isChecked() && activity->isHidden() &&
                    !associationStatus->text().isEmpty(),
                "the rows fill in and enable when the state was read");
    ok &= check(!page.hasPendingChanges() && !page.startApplyingChanges(),
                "reading the state is not a change, and nothing is applied without one");

    bool finished = false;
    bool success = false;
    // applyingChanged(false) comes first; changesApplied() follows at once
    // when everything succeeded, needsAttention() otherwise.
    QObject::connect(&page, &OsIntegrationPage::applyingChanged, &page, [&](bool applying) {
        finished = !applying;
    });
    QObject::connect(&page, &OsIntegrationPage::changesApplied, &page, [&] { success = true; });
    setHelper(helperSleepSeconds, 0);
    association->setChecked(true);
    ok &= check(page.hasPendingChanges(), "toggling a row is a pending change");
    QElapsedTimer startCall;
    startCall.start();
    const bool started = page.startApplyingChanges();
    const qint64 startMs = startCall.elapsed();
    ok &= check(started && startMs < 500, "starting an apply returns at once");
    ok &= check(page.isBusy() && page.isApplying() && rowsDisabled(page) &&
                    !activity->isHidden() && !activity->text().isEmpty(),
                "the page shows a busy state with its rows disabled while applying");
    ok &= check(!page.startApplyingChanges(), "an overlapping apply request is refused");

    EventLoopProbe probe;
    QElapsedTimer applying;
    applying.start();
    ok &= check(spinUntil([&] { return finished; }), "the apply finishes");
    const qint64 applyMs = applying.elapsed();
    std::cout << "apply took " << applyMs << " ms; longest event-loop gap " << probe.longestGapMs()
              << " ms; " << probe.ticks() << " timer ticks\n";
    ok &= check(applyMs >= (helperSleepSeconds * 1000) - 100,
                "the slow cache-refresh helper ran during the apply");
    ok &= check(probe.longestGapMs() < 250 && probe.ticks() > applyMs / 40,
                "the GUI event loop keeps running while the slow apply runs");
    ok &= check(success && !page.isBusy() && !page.isApplying() && association->isEnabled() &&
                    association->isChecked() && activity->isHidden() && error->text().isEmpty() &&
                    !page.hasPendingChanges() &&
                    !appImageDesktopFile(options.dataHome).isEmpty(),
                "the page returns to normal with the applied state");

    // A failing helper: the page reports the failure and keeps the change
    // pending, so OK can try again.
    finished = false;
    success = false;
    setHelper(0, 1);
    association->setChecked(false);
    association->setChecked(true);
    ok &= check(page.startApplyingChanges() && spinUntil([&] { return finished; }),
                "a second apply runs after the first finished");
    ok &= check(!success && !page.isBusy() && association->isEnabled() &&
                    error->text().contains(QStringLiteral("File associations")) &&
                    page.hasPendingChanges(),
                "a failed apply shows its diagnostic and keeps the change pending");
    setHelper(0, 0);
    return ok;
}

bool testDialogWaitsForApply()
{
    bool ok = true;
    PreferencesDialog dialog(ketupaview::ViewerPreferences::defaults());
    dialog.show();
    ok &= check(preferences_test::waitForOsIntegrationIdle(dialog), "dialog reads the state");
    auto *page = dialog.findChild<OsIntegrationPage *>();
    auto *association = dialog.findChild<QCheckBox *>(QStringLiteral("osIntegrationAssociation"));
    auto *buttons = dialog.findChild<QDialogButtonBox *>();
    if (page == nullptr || association == nullptr || buttons == nullptr ||
        !association->isEnabled()) {
        return check(false, "dialog has an enabled file-association row");
    }
    setHelper(helperSleepSeconds, 0);
    association->setChecked(!association->isChecked());
    EventLoopProbe probe;
    buttons->button(QDialogButtonBox::Ok)->click();
    ok &= check(dialog.isVisible() && page->isApplying() && !buttons->isEnabled(),
                "OK starts the apply in the background and disables the dialog buttons");
    dialog.reject();
    ok &= check(dialog.isVisible() && page->isApplying(),
                "Cancel, Escape or closing the window waits for a running apply");
    ok &= check(spinUntil([&] { return !dialog.isVisible(); }) &&
                    dialog.result() == QDialog::Accepted && !page->isBusy() &&
                    buttons->isEnabled(),
                "the dialog is accepted when the apply succeeded");
    ok &= check(probe.longestGapMs() < 250, "the dialog stays responsive during the apply");
    setHelper(0, 0);
    return ok;
}

bool testDestroyingDuringWorkIsSafe(const QString &dataHome)
{
    bool ok = true;
    {
        // Destroyed while the first state read still runs.
        PreferencesDialog dialog(ketupaview::ViewerPreferences::defaults());
        ok &= check(dialog.findChild<OsIntegrationPage *>()->isBusy(),
                    "a new dialog is still reading the state");
    }
    auto *dialog = new PreferencesDialog(ketupaview::ViewerPreferences::defaults());
    dialog->show();
    ok &= check(preferences_test::waitForOsIntegrationIdle(*dialog), "dialog reads the state");
    auto *association = dialog->findChild<QCheckBox *>(QStringLiteral("osIntegrationAssociation"));
    const bool wasChecked = association->isChecked();
    setHelper(helperSleepSeconds, 0);
    association->setChecked(!wasChecked);
    dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
    ok &= check(dialog->findChild<OsIntegrationPage *>()->isApplying(), "apply is running");
    QPointer<PreferencesDialog> guard(dialog);
    delete dialog;
    ok &= check(guard.isNull(), "the dialog can be destroyed while the apply runs");
    // The detached apply finishes on its own; nothing is delivered to the
    // destroyed page. A new page reads the result once it is done.
    QElapsedTimer settle;
    settle.start();
    spinUntil([&] { return settle.elapsed() > helperSleepSeconds * 1000 + 500; });
    PreferencesDialog reopened(ketupaview::ViewerPreferences::defaults());
    ok &= check(preferences_test::waitForOsIntegrationIdle(reopened),
                "a reopened dialog reads the state");
    auto *reopenedAssociation =
        reopened.findChild<QCheckBox *>(QStringLiteral("osIntegrationAssociation"));
    ok &= check(reopenedAssociation->isChecked() == !wasChecked &&
                    appImageDesktopFile(dataHome).isEmpty() == wasChecked,
                "the apply of the destroyed dialog completed in the background");
    setHelper(0, 0);
    return ok;
}

} // namespace

int main(int argc, char **argv)
{
    QTemporaryDir temporary;
    if (!temporary.isValid()) {
        return 2;
    }
    const QString root = temporary.path();
    const QString helpers = root + QStringLiteral("/bin");
    if (!installSlowHelper(helpers)) {
        std::cerr << "could not create the fake update-desktop-database\n";
        return 2;
    }
    // Before QApplication: the integration code finds the helper on PATH and
    // the dialog uses this data home and AppImage, like the application.
    qputenv("PATH", (helpers + QLatin1Char(':') + qEnvironmentVariable("PATH")).toUtf8());
    const QString dialogDataHome = root + QStringLiteral("/dialog-data");
    qputenv("XDG_DATA_HOME", dialogDataHome.toUtf8());
    // Caja's script goes to the config home.
    qputenv("XDG_CONFIG_HOME", (root + QStringLiteral("/dialog-config")).toUtf8());
    setHelper(0, 0);
    QApplication app(argc, argv);

    const QString executable = root + QStringLiteral("/KetupaView-test.AppImage");
    if (!QFile::copy(QCoreApplication::applicationFilePath(), executable) ||
        !QFile::setPermissions(executable, QFile::permissions(executable) |
                                               QFileDevice::ExeOwner)) {
        std::cerr << "could not create the AppImage fixture\n";
        return 2;
    }
    qputenv("APPIMAGE", executable.toUtf8());

    bool ok = testPageAppliesInBackground(root, executable);
    ok &= testDialogWaitsForApply();
    ok &= testDestroyingDuringWorkIsSafe(dialogDataHome);
    return ok ? 0 : 1;
}
