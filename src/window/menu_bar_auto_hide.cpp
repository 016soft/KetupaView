#include "menu_bar_auto_hide.h"

#include <QApplication>
#include <QCursor>
#include <QEnterEvent>
#include <QEvent>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QTimer>

#include <algorithm>
#include <utility>

namespace {

constexpr int menuBarRevealHeight = 8;

bool isContextMenuPopupOpen()
{
    QWidget *popup = QApplication::activePopupWidget();
    while (popup != nullptr) {
        if (popup->objectName() == QStringLiteral("ketupaviewContextMenu")) {
            return true;
        }
        popup = popup->parentWidget();
    }
    return false;
}

} // namespace

MenuBarAutoHide::MenuBarAutoHide(QMainWindow *window, QMenuBar *menuBar, QWidget *titleBar,
                                 ChromeAreaTest isInChromeArea, ChromeChanged chromeChanged,
                                 QObject *parent)
    : QObject(parent)
    , window_(window)
    , menuBar_(menuBar)
    , titleBar_(titleBar)
    , isInChromeArea_(std::move(isInChromeArea))
    , chromeChanged_(std::move(chromeChanged))
{
    hideTimer_ = new QTimer(this);
    hideTimer_->setObjectName(QStringLiteral("menuBarAutoHideTimer"));
    hideTimer_->setSingleShot(true);
    hideTimer_->setInterval(ketupaview::ViewerPreferences{}.menuBarHideDelaySeconds * 1000);
    connect(hideTimer_, &QTimer::timeout, this, [this] { hideIfPointerAway(QCursor::pos()); });
    window_->installEventFilter(this);
}

void MenuBarAutoHide::setPreferences(const ketupaview::ViewerPreferences &preferences)
{
    alwaysShowMenuBar_ = preferences.alwaysShowMenuBar;
    const int hideDelayMilliseconds =
        std::clamp(preferences.menuBarHideDelaySeconds, 0,
                   ketupaview::MaximumMenuBarHideDelaySeconds) * 1000;
    // setInterval() restarts a running countdown, so only touch it on change.
    if (hideTimer_->interval() != hideDelayMilliseconds) {
        hideTimer_->setInterval(hideDelayMilliseconds);
    }
}

void MenuBarAutoHide::syncVisibility()
{
    if (alwaysShowMenuBar_) {
        hideTimer_->stop();
        menuBar_->show();
    } else if (window_->isVisible()) {
        updateForPointer(QCursor::pos());
    } else {
        menuBar_->show();
    }
}

void MenuBarAutoHide::watchMenus()
{
    for (QMenu *menu : menuBar_->findChildren<QMenu *>()) {
        connect(menu, &QMenu::aboutToHide, this, [this] { startHideCountdown(); });
    }
}

void MenuBarAutoHide::startHideCountdown()
{
    if (!alwaysShowMenuBar_) {
        hideTimer_->start();
    }
}

void MenuBarAutoHide::startCountdownIfShown()
{
    // Keep one delay from leaving the menu instead of restarting on each move.
    if (menuBar_->isVisible() && !hideTimer_->isActive()) {
        hideTimer_->start();
    }
}

void MenuBarAutoHide::showMenuBar()
{
    menuBar_->show();
    if (chromeChanged_) {
        chromeChanged_();
    }
}

void MenuBarAutoHide::hideMenuBar()
{
    menuBar_->hide();
    if (chromeChanged_) {
        chromeChanged_();
    }
}

bool MenuBarAutoHide::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == window_) {
        if (event->type() == QEvent::Leave) {
            // On Wayland the global cursor position can be stale outside our surface.
            pointerOutsideWindow_ = true;
            if (!alwaysShowMenuBar_) {
                startCountdownIfShown();
            }
        } else if (event->type() == QEvent::Enter) {
            pointerOutsideWindow_ = false;
            const auto *enterEvent = static_cast<QEnterEvent *>(event);
            updateForPointer(enterEvent->globalPosition().toPoint());
        }
    }
    return QObject::eventFilter(watched, event);
}

bool MenuBarAutoHide::isInRevealZone(const QPoint &globalPosition) const
{
    const QRect frame = window_->frameGeometry();
    const bool inFrameTopEdge = frame.contains(globalPosition) &&
                                globalPosition.y() <= frame.top() + menuBarRevealHeight;
    return inFrameTopEdge || (isInChromeArea_ && isInChromeArea_(globalPosition));
}

bool MenuBarAutoHide::isOverMenuBar(const QPoint &globalPosition) const
{
    return menuBar_->isVisible() &&
           menuBar_->rect().contains(menuBar_->mapFromGlobal(globalPosition));
}

bool MenuBarAutoHide::isOverTitleBar(const QPoint &globalPosition) const
{
    return titleBar_ != nullptr && titleBar_->isVisible() &&
           titleBar_->rect().contains(titleBar_->mapFromGlobal(globalPosition));
}

void MenuBarAutoHide::updateForPointer(const QPoint &globalPosition)
{
    if (alwaysShowMenuBar_) {
        hideTimer_->stop();
        showMenuBar();
        return;
    }
    if (isContextMenuPopupOpen()) {
        return;
    }
    if (pointerOutsideWindow_) {
        // Child leave events may still report the last position inside this window.
        startCountdownIfShown();
        return;
    }

    const bool popupOpen = QApplication::activePopupWidget() != nullptr;
    if (isInRevealZone(globalPosition) || isOverMenuBar(globalPosition) ||
        isOverTitleBar(globalPosition) || popupOpen) {
        hideTimer_->stop();
        showMenuBar();
    } else {
        startCountdownIfShown();
    }
}

void MenuBarAutoHide::hideIfPointerAway(const QPoint &globalPosition)
{
    if (alwaysShowMenuBar_) {
        showMenuBar();
        return;
    }
    if (QApplication::activePopupWidget() != nullptr) {
        if (!isContextMenuPopupOpen() || menuBar_->isVisible()) {
            if (hideTimer_->interval() == 0) {
                // Zero-delay timers must not spin continuously while a popup stays open.
                QTimer::singleShot(100, this, [this] { hideIfPointerAway(QCursor::pos()); });
            } else {
                hideTimer_->start();
            }
        }
        return;
    }
    if (pointerOutsideWindow_) {
        hideMenuBar();
        return;
    }

    if (!isInRevealZone(globalPosition) && !isOverMenuBar(globalPosition) &&
        !isOverTitleBar(globalPosition)) {
        hideMenuBar();
    }
}
