// UpdateController end to end with its real dialogs (answered by the test):
// a Linux AppImage finds a newer local release, downloads and verifies it,
// replaces itself and closes; the next start reports the update. Also the
// report of an update that did not complete, and the refusal of a release
// whose checksum is wrong. The "AppImages" are shell scripts that answer
// --version like KetupaView does.

#include "update/update_controller.h"
#include "update/update_settings.h"
#include "update_test_server.h"

#include <QAbstractButton>
#include <QApplication>
#include <QClipboard>
#include <QCryptographicHash>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QTemporaryDir>
#include <QWidget>

#include <iostream>

using namespace ketupaview::update;

namespace {

bool check(bool condition, const char *description)
{
    if (!condition) {
        std::cerr << "FAIL: " << description << '\n';
        return false;
    }
    std::cout << "PASS: " << description << '\n';
    return true;
}

QByteArray fakeAppImage(const char *version)
{
    return QByteArray("#!/bin/sh\necho 'KetupaView ") + version + "'\n";
}

bool writeFile(const QString &path, const QByteArray &contents)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) &&
           file.write(contents) == contents.size();
}

QByteArray readFile(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// Answers the updater's message boxes: clicks the button with this object
// name (or the given standard button) and records which dialogs appeared.
class DialogAnswerer final : public QObject {
public:
    DialogAnswerer(QString buttonName, QStringList *seen)
        : buttonName_(std::move(buttonName))
        , seen_(seen)
    {
        timer_.setInterval(50);
        connect(&timer_, &QTimer::timeout, this, [this] { answer(); });
        timer_.start();
    }

private:
    void answer()
    {
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            auto *box = qobject_cast<QMessageBox *>(widget);
            if (box == nullptr || !box->isVisible()) {
                continue;
            }
            seen_->push_back(box->objectName());
            auto *button = box->findChild<QAbstractButton *>(buttonName_);
            if (button != nullptr) {
                button->click();
            } else if (QAbstractButton *close = box->button(QMessageBox::Close)) {
                close->click();
            } else {
                box->button(QMessageBox::Ok) ? box->button(QMessageBox::Ok)->click() : box->reject();
            }
        }
    }

    QString buttonName_;
    QStringList *seen_;
    QTimer timer_;
};

QByteArray releaseJson(const QString &base, const QByteArray &package)
{
    const QString sha = QString::fromLatin1(
        QCryptographicHash::hash(package, QCryptographicHash::Sha256).toHex());
    return QStringLiteral(R"({"tag_name": "v9.0.0", "draft": false, "prerelease": false,
        "html_url": "%1/r", "body": "New things\n<!-- build-info -->\nhidden",
        "assets": [
          {"name": "KetupaView-9.0.0-Linux-x86_64.AppImage", "size": %2,
           "url": "%1/api/1", "browser_download_url": "%1/package", "digest": "sha256:%3"},
          {"name": "SHA256SUMS.txt", "size": 10, "url": "%1/api/2",
           "browser_download_url": "%1/sums"}]})")
        .arg(base)
        .arg(package.size())
        .arg(sha)
        .toUtf8();
}

struct Fixture {
    QTemporaryDir directory;
    FakeServer server{QHostAddress(QStringLiteral("127.0.0.1"))};
    QString appImage;
    QString settings;
    QByteArray newPackage = fakeAppImage("9.0.0");

    explicit Fixture(bool goodChecksum)
    {
        appImage = directory.filePath(QStringLiteral("KetupaView.AppImage"));
        settings = directory.filePath(QStringLiteral("KetupaView.ini"));
        writeFile(appImage, fakeAppImage("0.1.0"));
        const QString sha = QString::fromLatin1(
            QCryptographicHash::hash(newPackage, QCryptographicHash::Sha256).toHex());
        const QString listed = goodChecksum ? sha : QString(64, QLatin1Char('0'));
        server.routes.insert("/latest", {200, releaseJson(server.base(), newPackage), {}});
        server.routes.insert("/tags/v9.0.0", server.routes.value("/latest"));
        server.routes.insert("/package", {200, newPackage, {}});
        server.routes.insert(
            "/flatpak", {200, releaseJson(server.base(), newPackage).replace(
                                  "x86_64.AppImage", "x86_64.flatpak"), {}});
        server.routes.insert(
            "/sums", {200, (listed + QStringLiteral("  KetupaView-9.0.0-Linux-x86_64.AppImage\n")).toUtf8(), {}});
        qputenv("KETUPAVIEW_UPDATE_FEED_URL", (server.base() + QStringLiteral("/latest")).toUtf8());
        qunsetenv("KETUPAVIEW_UPDATE_GITHUB_TOKEN");
    }

    InstalledPackage package() const
    {
        return InstalledPackage{PackageKind::LinuxAppImage, appImage, false};
    }
};

bool testInstallAndReport(QWidget &window)
{
    bool ok = true;
    Fixture fixture(true);
    QCoreApplication::setApplicationVersion(QStringLiteral("0.1.0"));
    QStringList seen;
    DialogAnswerer answerer(QStringLiteral("updateInstallButton"), &seen);
    bool closed = false;
    std::function<void()> finished;
    UpdateController::Callbacks callbacks;
    callbacks.showToast = [](const QString &) {};
    callbacks.closeApplication = [&closed, &finished] {
        closed = true;
        finished();
    };
    UpdateController controller(&window, fixture.settings, fixture.package(), std::move(callbacks));
    waitFor([&](auto done) {
        finished = done;
        controller.checkInteractively();
    });
    ok &= check(seen.contains(QStringLiteral("updateOfferDialog")), "newer release is offered");
    ok &= check(closed, "after installing KetupaView closes to restart");
    ok &= check(readFile(fixture.appImage) == fixture.newPackage,
                "the AppImage file is replaced by the verified new version");
    const std::optional<PendingUpdate> pending = UpdateSettings(fixture.settings).pendingUpdate();
    ok &= check(pending && pending->toVersion == QStringLiteral("9.0.0") &&
                    pending->fromVersion == QStringLiteral("0.1.0"),
                "the update is recorded for the next start");

    // The restarted, new version reports the update once.
    QCoreApplication::setApplicationVersion(QStringLiteral("9.0.0"));
    QString toast;
    UpdateController::Callbacks restarted;
    restarted.showToast = [&toast](const QString &message) { toast = message; };
    restarted.closeApplication = [] {};
    UpdateController after(&window, fixture.settings, fixture.package(), std::move(restarted));
    UpdateSettings(fixture.settings).setAutomaticChecks(false);
    waitFor([&](auto done) {
        after.startAfterLaunch();
        QTimer::singleShot(200, done);
    });
    ok &= check(toast.contains(QStringLiteral("9.0.0")), "the next start reports the new version");
    ok &= check(!UpdateSettings(fixture.settings).pendingUpdate(), "the report is shown only once");
    return ok;
}

bool testFailedUpdateReport(QWidget &window)
{
    bool ok = true;
    Fixture fixture(true);
    QCoreApplication::setApplicationVersion(QStringLiteral("0.1.0"));
    UpdateSettings settings(fixture.settings);
    settings.setAutomaticChecks(false);
    settings.setPendingUpdate({QStringLiteral("0.1.0"), QStringLiteral("9.0.0"), {}, {},
                               QDateTime::currentDateTimeUtc()});
    QStringList seen;
    DialogAnswerer answerer(QStringLiteral("none"), &seen);
    UpdateController::Callbacks callbacks;
    callbacks.showToast = [](const QString &) {};
    callbacks.closeApplication = [] {};
    UpdateController controller(&window, fixture.settings, fixture.package(), std::move(callbacks));
    waitFor([&](auto done) {
        controller.startAfterLaunch();
        QTimer::singleShot(500, done);
    });
    ok &= check(seen.contains(QStringLiteral("updateFailedDialog")),
                "a still-old version reports that the update did not complete");
    ok &= check(!settings.pendingUpdate(), "the failure is reported only once");
    return ok;
}

bool testBadChecksum(QWidget &window)
{
    bool ok = true;
    Fixture fixture(false);
    QCoreApplication::setApplicationVersion(QStringLiteral("0.1.0"));
    QStringList seen;
    DialogAnswerer answerer(QStringLiteral("updateInstallButton"), &seen);
    bool closed = false;
    UpdateController::Callbacks callbacks;
    callbacks.showToast = [](const QString &) {};
    callbacks.closeApplication = [&closed] { closed = true; };
    UpdateController controller(&window, fixture.settings, fixture.package(), std::move(callbacks));
    controller.checkInteractively();
    waitFor([&](auto done) {
        QTimer *poll = new QTimer(&controller);
        QObject::connect(poll, &QTimer::timeout, poll, [&seen, done, poll] {
            if (seen.contains(QStringLiteral("updateErrorDialog"))) {
                poll->stop();
                done();
            }
        });
        poll->start(50);
    });
    ok &= check(seen.contains(QStringLiteral("updateErrorDialog")) && !closed,
                "disagreeing checksums stop the update with an error");
    ok &= check(readFile(fixture.appImage) == fakeAppImage("0.1.0"),
                "the old AppImage is untouched");
    ok &= check(!QFile::exists(QDir(fixture.directory.path())
                                   .filePath(QStringLiteral(".KetupaView-9.0.0-Linux-x86_64.AppImage.part"))),
                "nothing is left staged");
    return ok;
}

// The Flatpak only shows commands: copying keeps the dialog open, nothing is
// downloaded, and unticking the box turns the daily check off.
bool testFlatpakCommands(QWidget &window)
{
    bool ok = true;
    Fixture fixture(true);
    qputenv("KETUPAVIEW_UPDATE_FEED_URL", (fixture.server.base() + QStringLiteral("/flatpak")).toUtf8());
    QCoreApplication::setApplicationVersion(QStringLiteral("0.1.0"));
    bool closed = false;
    UpdateController::Callbacks callbacks;
    callbacks.showToast = [](const QString &) {};
    callbacks.closeApplication = [&closed] { closed = true; };
    UpdateController controller(&window, fixture.settings,
                                InstalledPackage{PackageKind::LinuxFlatpak, QStringLiteral("/x"), true},
                                std::move(callbacks));
    ok &= check(controller.automaticChecksAccess().available() &&
                    controller.automaticChecksAccess().enabled(),
                "the Flatpak has the daily check, on by default");
    QString shown;
    QString copied;
    bool openAfterCopy = false;
    controller.checkInteractively();
    waitFor([&](auto done) {
        auto *poll = new QTimer(&controller);
        QObject::connect(poll, &QTimer::timeout, poll, [&, done, poll] {
            auto *dialog = window.findChild<QDialog *>(QStringLiteral("flatpakUpdateDialog"));
            if (dialog == nullptr || !dialog->isVisible()) {
                return;
            }
            poll->stop();
            shown = dialog->findChild<QPlainTextEdit *>(QStringLiteral("flatpakUpdateCommands"))->toPlainText();
            dialog->findChild<QAbstractButton *>(QStringLiteral("updateCopyCommandsButton"))->click();
            copied = QGuiApplication::clipboard()->text();
            openAfterCopy = dialog->isVisible();
            dialog->findChild<QAbstractButton *>(QStringLiteral("updateAutomaticChecks"))->setChecked(false);
            dialog->findChild<QAbstractButton *>(QStringLiteral("updateSkipButton"))->click();
            QTimer::singleShot(0, done);
        });
        poll->start(50);
    });
    ok &= check(shown.contains(QStringLiteral("v9.0.0")) && shown.contains(QStringLiteral("--system")),
                "the Flatpak dialog shows the commands for this version and installation");
    ok &= check(copied == shown && openAfterCopy, "Copy commands copies them and keeps the dialog open");
    ok &= check(!closed, "the Flatpak is not closed");
    const UpdateSettings settings(fixture.settings);
    ok &= check(!settings.automaticChecks() && settings.skippedVersion() == QStringLiteral("9.0.0"),
                "the check box and Skip this version are remembered");
    return ok;
}

// Runs --force-update; returns whether KetupaView closed to restart. Without
// that, waits for the error dialog.
bool runForcedUpdate(QWidget &window, const Fixture &fixture, PackageKind kind, const Version &version,
                     QStringList *seen)
{
    DialogAnswerer answerer(QStringLiteral("none"), seen);
    bool closed = false;
    std::function<void()> finished;
    UpdateController::Callbacks callbacks;
    callbacks.showToast = [](const QString &) {};
    callbacks.closeApplication = [&] {
        closed = true;
        finished();
    };
    UpdateController controller(&window, fixture.settings,
                                InstalledPackage{kind, fixture.appImage, false}, std::move(callbacks));
    waitFor([&](auto done) {
        finished = done;
        auto *poll = new QTimer(&controller);
        QObject::connect(poll, &QTimer::timeout, poll, [seen, done, poll] {
            if (!seen->isEmpty()) {
                poll->stop();
                done();
            }
        });
        poll->start(50);
        controller.startAfterLaunch(version);
    });
    return closed;
}

bool testForcedUpdate(QWidget &window)
{
    bool ok = true;
    const QByteArray current = fakeAppImage("0.1.0");
    for (const char *running : {"10.0.0", "9.0.0"}) {
        Fixture fixture(true);
        UpdateSettings(fixture.settings).setAutomaticChecks(false);
        QCoreApplication::setApplicationVersion(QString::fromLatin1(running));
        QStringList seen;
        ok &= check(runForcedUpdate(window, fixture, PackageKind::LinuxAppImage, Version{9, 0, 0}, &seen) &&
                        readFile(fixture.appImage) == fixture.newPackage && seen.isEmpty(),
                    "a forced update installs an older or the same version without asking");
    }
    QCoreApplication::setApplicationVersion(QStringLiteral("10.0.0"));
    const auto refused = [&](const Fixture &fixture, PackageKind kind, const Version &version) {
        QStringList seen;
        return !runForcedUpdate(window, fixture, kind, version, &seen) &&
               seen.contains(QStringLiteral("updateErrorDialog")) &&
               readFile(fixture.appImage) == current;
    };
    ok &= check(refused(Fixture(true), PackageKind::LinuxAppImage, Version{8, 0, 0}),
                "a forced version that is not released is reported and changes nothing");
    ok &= check(refused(Fixture(true), PackageKind::LinuxAppImageLegacy, Version{9, 0, 0}),
                "a forced release without this package is reported and changes nothing");
    ok &= check(refused(Fixture(false), PackageKind::LinuxAppImage, Version{9, 0, 0}),
                "a forced update still refuses a wrong checksum");
    return ok;
}

} // namespace

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QWidget window;
    bool ok = true;
    ok &= testInstallAndReport(window);
    ok &= testFailedUpdateReport(window);
    ok &= testBadChecksum(window);
    ok &= testFlatpakCommands(window);
    ok &= testForcedUpdate(window);
    return ok ? 0 : 1;
}
