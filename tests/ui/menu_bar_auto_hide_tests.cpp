// Tests the menu bar auto-hide policy on its own: reveal and hide decisions,
// the shared hide countdown, Wayland-style window leave/re-entry, menus
// closing, the pinned mode and delay clamping. WindowChrome's layout is
// replaced by a fixed "top chrome area" so only the policy is exercised.
#include "window/menu_bar_auto_hide.h"

#include <QApplication>
#include <QEnterEvent>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QTimer>
#include <QVBoxLayout>

#include <iostream>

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

struct Fixture {
    QMainWindow window;
    QWidget *central = nullptr;
    QWidget *titleBar = nullptr;
    QMenuBar *menuBar = nullptr;
    QMenu *fileMenu = nullptr;
    MenuBarAutoHide *autoHide = nullptr;
    QTimer *timer = nullptr;
    bool inChromeArea = false;
    int chromeChanges = 0;

    Fixture()
    {
        central = new QWidget(&window);
        auto *layout = new QVBoxLayout(central);
        titleBar = new QWidget(central);
        titleBar->setFixedHeight(32);
        menuBar = new QMenuBar(central);
        fileMenu = menuBar->addMenu(QStringLiteral("File"));
        layout->addWidget(titleBar);
        layout->addWidget(menuBar);
        layout->addStretch(1);
        window.setCentralWidget(central);
        window.resize(640, 480);
        autoHide = new MenuBarAutoHide(
            &window, menuBar, titleBar,
            [this](const QPoint &) { return inChromeArea; }, [this] { ++chromeChanges; },
            &window);
        timer = autoHide->findChild<QTimer *>(QStringLiteral("menuBarAutoHideTimer"));
    }

    void apply(bool alwaysShow, int delaySeconds = 1)
    {
        ketupaview::ViewerPreferences preferences;
        preferences.alwaysShowMenuBar = alwaysShow;
        preferences.menuBarHideDelaySeconds = delaySeconds;
        autoHide->setPreferences(preferences);
    }

    // A point in the lower half of the window: not in the reveal zone and
    // not over the title or menu bar.
    [[nodiscard]] QPoint awayPosition() const
    {
        return window.mapToGlobal(QPoint(window.width() / 2, window.height() - 20));
    }

    [[nodiscard]] QPoint menuPosition() const
    {
        return menuBar->mapToGlobal(menuBar->rect().center());
    }

    void sendEnter(const QPoint &globalPosition)
    {
        const QPoint local = window.mapFromGlobal(globalPosition);
        QEnterEvent event{QPointF(local), QPointF(local), QPointF(globalPosition)};
        QCoreApplication::sendEvent(&window, &event);
    }

    void sendLeave()
    {
        QEvent event(QEvent::Leave);
        QCoreApplication::sendEvent(&window, &event);
    }
};

bool revealAndHide()
{
    Fixture f;
    f.apply(false);
    f.window.show();
    bool ok = check(f.timer != nullptr && f.timer->interval() == 1000,
                    "the hide timer is named and uses the configured delay");
    if (f.timer == nullptr) {
        return false;
    }

    f.autoHide->updateForPointer(f.menuPosition());
    ok &= check(f.menuBar->isVisible() && !f.timer->isActive() && f.chromeChanges == 1,
                "hovering the menu bar keeps it shown without a countdown");

    f.autoHide->updateForPointer(f.awayPosition());
    ok &= check(f.timer->isActive() && f.menuBar->isVisible(),
                "moving away starts the countdown but keeps the bar until it ends");
    const int remaining = f.timer->remainingTime();
    f.autoHide->updateForPointer(f.awayPosition());
    ok &= check(f.timer->isActive() && f.timer->remainingTime() <= remaining,
                "further moves do not restart the running countdown");

    f.timer->stop();
    f.autoHide->hideIfPointerAway(f.awayPosition());
    ok &= check(f.menuBar->isHidden() && f.chromeChanges == 2,
                "the countdown hides the bar and reports the chrome change");

    f.autoHide->updateForPointer(f.awayPosition());
    ok &= check(f.menuBar->isHidden() && !f.timer->isActive(),
                "hovering away from a hidden bar changes nothing");

    f.inChromeArea = true;
    f.autoHide->updateForPointer(f.awayPosition());
    ok &= check(f.menuBar->isVisible() && !f.timer->isActive(),
                "the hidden bar's former area reveals it");
    f.autoHide->hideIfPointerAway(f.awayPosition());
    ok &= check(f.menuBar->isVisible(), "the bar stays while the pointer is in that area");
    f.inChromeArea = false;

    f.autoHide->hideIfPointerAway(f.awayPosition());
    const QPoint frameTop = f.window.frameGeometry().topLeft() + QPoint(40, 2);
    f.autoHide->updateForPointer(frameTop);
    ok &= check(f.menuBar->isVisible(), "the top edge of the window frame reveals the bar");
    return ok;
}

bool leavingTheWindow()
{
    Fixture f;
    f.apply(false);
    f.window.show();
    f.autoHide->updateForPointer(f.menuPosition());

    f.sendLeave();
    bool ok = check(f.timer->isActive(), "leaving the window starts the countdown");
    const int remaining = f.timer->remainingTime();
    // On Wayland the global cursor position can still point at the menu bar.
    f.autoHide->updateForPointer(f.menuPosition());
    ok &= check(f.timer->isActive() && f.timer->remainingTime() <= remaining,
                "a stale position over the menu does not cancel the countdown");
    f.timer->stop();
    f.autoHide->hideIfPointerAway(f.menuPosition());
    ok &= check(f.menuBar->isHidden(), "after leaving, a stale position still hides the bar");

    f.inChromeArea = true;
    f.sendEnter(f.menuPosition());
    ok &= check(f.menuBar->isVisible() && !f.timer->isActive(),
                "re-entering over the chrome area reveals the bar");
    return ok;
}

bool menusAndPinnedMode()
{
    Fixture f;
    f.apply(false);
    f.window.show();
    f.autoHide->watchMenus();
    Q_EMIT f.fileMenu->aboutToHide();
    bool ok = check(f.timer->isActive(), "closing a menu starts the countdown");
    f.timer->stop();
    f.autoHide->startHideCountdown();
    ok &= check(f.timer->isActive(), "the window-shown countdown starts in auto-hide mode");

    f.apply(true);
    f.autoHide->syncVisibility();
    ok &= check(f.menuBar->isVisible() && !f.timer->isActive(),
                "pinning the menu bar shows it and stops the countdown");
    Q_EMIT f.fileMenu->aboutToHide();
    f.autoHide->startHideCountdown();
    ok &= check(!f.timer->isActive(), "a pinned bar never starts a countdown");
    f.autoHide->hideIfPointerAway(f.awayPosition());
    ok &= check(f.menuBar->isVisible(), "a pinned bar is never hidden");

    f.apply(false);
    f.autoHide->hideIfPointerAway(f.awayPosition());
    f.window.hide();
    f.autoHide->syncVisibility();
    ok &= check(!f.menuBar->isHidden(), "the bar is shown again while the window is hidden");
    return ok;
}

bool delayIsClamped()
{
    Fixture f;
    f.apply(false, 0);
    bool ok = check(f.timer->interval() == 0, "a zero delay is kept");
    f.apply(false, ketupaview::MaximumMenuBarHideDelaySeconds + 100);
    ok &= check(f.timer->interval() == ketupaview::MaximumMenuBarHideDelaySeconds * 1000,
                "an oversized delay is clamped to the maximum");
    f.apply(false, -5);
    ok &= check(f.timer->interval() == 0, "a negative delay is clamped to zero");
    return ok;
}

} // namespace

int main(int argc, char *argv[])
{
    QApplication application(argc, argv);
    bool ok = revealAndHide();
    ok &= leavingTheWindow();
    ok &= menusAndPinnedMode();
    ok &= delayIsClamped();
    return ok ? 0 : 1;
}
