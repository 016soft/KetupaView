#pragma once

#include "core/viewer_preferences.h"

#include <QObject>
#include <QPoint>
#include <QRect>

#include <functional>

class QMainWindow;
class QMenuBar;
class QStatusBar;
class QToolButton;
class QWidget;
class QLabel;
class QEvent;
class FramelessWindowController;
class MenuBarAutoHide;
class QVBoxLayout;
namespace ketupaview::ui {
class TitleBarButton;
}

class WindowChrome final : public QObject {
public:
    WindowChrome(QMainWindow *window, QWidget *canvas, QStatusBar *statusBar,
                 std::function<void()> compactCounterUpdater);

    [[nodiscard]] QMenuBar *menuBar() const noexcept;
    [[nodiscard]] QWidget *centralContainer() const noexcept;
    [[nodiscard]] QWidget *chromePanel() const noexcept;
    [[nodiscard]] QStatusBar *overlayStatusBar() const noexcept;
    [[nodiscard]] int imageInformationTopInset() const noexcept;
    // Height of the status bar drawn over the bottom of the image area when
    // it is enabled (also while auto-hidden); 0 when it sits below the image.
    [[nodiscard]] int statusBarOverlayInset() const noexcept;
    [[nodiscard]] QWidget *titleBar() const noexcept;
    [[nodiscard]] QToolButton *minimizeButton() const noexcept;
    [[nodiscard]] QToolButton *maximizeButton() const noexcept;
    [[nodiscard]] QToolButton *fullscreenButton() const noexcept;
    [[nodiscard]] QToolButton *closeButton() const noexcept;
    [[nodiscard]] MenuBarAutoHide *menuBarAutoHide() const noexcept;

    void setPreferences(const ketupaview::ViewerPreferences &preferences);
    void applyPreferences(const ketupaview::ViewerPreferences &preferences);
    // Call once the menus exist: closing any of them restarts the auto-hide delay.
    void connectMenuAutoHideSignals();
    void updateWindowTitle(const QString &title);
    void retranslate();
    void handleShow();
    void handleWindowStateChange();
    void handlePaletteChange();
    void handleActivationChange();
    void handleWindowActivationEvent();
    void updateWindowBorder();
    // Derives title bar, status bar and overlay visibility from the menu
    // bar's current (possibly auto-hidden) state.
    void updateAutoHideChrome();

private:
    void createWidgets(QWidget *canvas);
    void setChromeOverlayMode(bool enabled);
    [[nodiscard]] QRect centralContentRect() const;
    void updateOverlayGeometry();
    void updateChromeBackgrounds();
    void updateTitleBarButtons();
    [[nodiscard]] int topChromeHeight() const;
    [[nodiscard]] bool isInTopChromeArea(const QPoint &globalPosition) const;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    QMainWindow *window_ = nullptr;
    QStatusBar *statusBar_ = nullptr;
    std::function<void()> compactCounterUpdater_;
    FramelessWindowController *interactions_ = nullptr;
    ketupaview::ViewerPreferences preferences_;
    QWidget *centralContainer_ = nullptr;
    QWidget *chromePanel_ = nullptr;
    QWidget *titleBar_ = nullptr;
    QLabel *titleIcon_ = nullptr;
    QLabel *titleLabel_ = nullptr;
    ketupaview::ui::TitleBarButton *minimizeButton_ = nullptr;
    ketupaview::ui::TitleBarButton *maximizeButton_ = nullptr;
    ketupaview::ui::TitleBarButton *fullscreenButton_ = nullptr;
    ketupaview::ui::TitleBarButton *closeButton_ = nullptr;
    QMenuBar *menuBar_ = nullptr;
    QStatusBar *overlayStatusBar_ = nullptr;
    QVBoxLayout *centralLayout_ = nullptr;
    MenuBarAutoHide *menuBarAutoHide_ = nullptr;
    bool chromeOverlayMode_ = false;
    bool titleBarWindowStateInitialized_ = false;
    bool titleBarWasMaximized_ = false;
    bool titleBarWasFullscreen_ = false;
};
