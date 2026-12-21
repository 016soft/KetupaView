#pragma once

#include "core/viewer_preferences.h"

#include <QObject>
#include <QPoint>

#include <functional>

class QEvent;
class QMainWindow;
class QMenuBar;
class QTimer;
class QWidget;

// Decides when the menu bar is shown or hidden while "Always show menu bar"
// is off: it reveals the bar when the pointer reaches the top chrome area and
// hides it after the configured delay once the pointer has moved away, the
// window was left, or a menu closed. It only toggles the menu bar itself;
// WindowChrome derives the title/status bar visibility and overlay layout
// from the result through the chromeChanged callback.
class MenuBarAutoHide final : public QObject {
public:
    // Whether a global position lies where the title and menu bars normally
    // sit. WindowChrome owns that layout, so it answers for hidden bars too.
    using ChromeAreaTest = std::function<bool(const QPoint &)>;
    using ChromeChanged = std::function<void()>;

    MenuBarAutoHide(QMainWindow *window, QMenuBar *menuBar, QWidget *titleBar,
                    ChromeAreaTest isInChromeArea, ChromeChanged chromeChanged,
                    QObject *parent = nullptr);

    // Stores the auto-hide mode and hide delay without changing visibility.
    void setPreferences(const ketupaview::ViewerPreferences &preferences);
    // Brings the menu bar in line with the stored mode: shown when it is
    // pinned or the window is not visible yet, otherwise judged by the pointer.
    void syncVisibility();
    // Restarts the hide delay whenever one of the menu bar's menus closes.
    void watchMenus();
    // Starts the hide delay, e.g. when the window is first shown.
    void startHideCountdown();
    void updateForPointer(const QPoint &globalPosition);
    void hideIfPointerAway(const QPoint &globalPosition);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    [[nodiscard]] bool isInRevealZone(const QPoint &globalPosition) const;
    [[nodiscard]] bool isOverMenuBar(const QPoint &globalPosition) const;
    [[nodiscard]] bool isOverTitleBar(const QPoint &globalPosition) const;
    void showMenuBar();
    void hideMenuBar();
    void startCountdownIfShown();

    QMainWindow *window_ = nullptr;
    QMenuBar *menuBar_ = nullptr;
    QWidget *titleBar_ = nullptr;
    ChromeAreaTest isInChromeArea_;
    ChromeChanged chromeChanged_;
    QTimer *hideTimer_ = nullptr;
    bool alwaysShowMenuBar_ = ketupaview::ViewerPreferences{}.alwaysShowMenuBar;
    bool pointerOutsideWindow_ = false;
};
