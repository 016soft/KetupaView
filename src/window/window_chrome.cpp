#include "window_chrome.h"
#include "frameless_window_controller.h"
#include "title_bar_button.h"
#include "ui/application_theme.h"

#include <QApplication>
#include <QColor>
#include <QCoreApplication>
#include <QCursor>
#include <QEnterEvent>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QPalette>
#include <QStatusBar>
#include <QSizePolicy>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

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

WindowChrome::WindowChrome(QMainWindow *window, QWidget *canvas, QStatusBar *statusBar,
                           std::function<void()> compactCounterUpdater)
    : QObject(window)
    , window_(window)
    , statusBar_(statusBar)
    , compactCounterUpdater_(std::move(compactCounterUpdater))
{
    createWidgets(canvas);
    window_->installEventFilter(this);
    interactions_ = new FramelessWindowController(
        window_, titleBar_, titleLabel_, titleIcon_,
        [this](const QPoint &position) { updateMenuBarAutoHide(position); }, this);
    menuBarAutoHideTimer_ = new QTimer(this);
    menuBarAutoHideTimer_->setObjectName(QStringLiteral("menuBarAutoHideTimer"));
    menuBarAutoHideTimer_->setSingleShot(true);
    menuBarAutoHideTimer_->setInterval(preferences_.menuBarHideDelaySeconds * 1000);
    connect(menuBarAutoHideTimer_, &QTimer::timeout, this,
            [this] { hideMenuBarIfPointerAway(QCursor::pos()); });
}

void WindowChrome::createWidgets(QWidget *canvas)
{
    centralContainer_ = new QWidget(window_);
    centralContainer_->setObjectName(QStringLiteral("ketupaviewCentralContainer"));
    centralContainer_->setMouseTracking(true);

    centralLayout_ = new QVBoxLayout(centralContainer_);
    centralLayout_->setContentsMargins(0, 0, 0, 0);
    centralLayout_->setSpacing(0);

    chromePanel_ = new QWidget(centralContainer_);
    chromePanel_->setObjectName(QStringLiteral("ketupaviewChromePanel"));
    auto *chromeLayout = new QVBoxLayout(chromePanel_);
    chromeLayout->setContentsMargins(0, 0, 0, 0);
    chromeLayout->setSpacing(0);

    titleBar_ = new QWidget(centralContainer_);
    titleBar_->setObjectName(QStringLiteral("ketupaviewTitleBar"));
    titleBar_->setFixedHeight(32);
    titleBar_->setAutoFillBackground(true);
    titleBar_->setMouseTracking(true);
    auto *titleLayout = new QHBoxLayout(titleBar_);
    titleLayout->setContentsMargins(8, 0, 0, 0);
    titleLayout->setSpacing(6);

    titleIcon_ = new QLabel(titleBar_);
    titleIcon_->setObjectName(QStringLiteral("ketupaviewWindowIcon"));
    titleIcon_->setFixedSize(18, 18);
    titleIcon_->setPixmap(window_->windowIcon().pixmap(18, 18));
    titleLayout->addWidget(titleIcon_);

    titleLabel_ = new QLabel(window_->windowTitle(), titleBar_);
    titleLabel_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    titleLabel_->setMinimumWidth(80);
    titleLayout->addWidget(titleLabel_, 1);

    const auto makeTitleButton = [this, titleLayout](
                                     const QString &name, const QString &tooltip,
                                     ketupaview::ui::TitleBarGlyph glyph) {
        auto *button = new ketupaview::ui::TitleBarButton(
            glyph, preferences_.appearanceMode, titleBar_);
        button->setObjectName(name);
        button->setFixedSize(42, 32);
        button->setToolTip(tooltip);
        titleLayout->addWidget(button);
        return button;
    };

    fullscreenButton_ = makeTitleButton(QStringLiteral("fullscreenWindowButton"),
                                        QCoreApplication::translate("MainWindow", "Enter fullscreen"),
                                        ketupaview::ui::TitleBarGlyph::Fullscreen);
    connect(fullscreenButton_, &QToolButton::clicked, this, [this] {
        window_->isFullScreen() ? window_->showNormal() : window_->showFullScreen();
        updateAutoHideChrome();
    });
    maximizeButton_ = makeTitleButton(QStringLiteral("maximizeWindowButton"),
                                      QCoreApplication::translate("MainWindow", "Maximize"),
                                      ketupaview::ui::TitleBarGlyph::Maximize);
    connect(maximizeButton_, &QToolButton::clicked, this, [this] {
        window_->isMaximized() ? window_->showNormal() : window_->showMaximized();
        updateTitleBarButtons();
    });
    minimizeButton_ = makeTitleButton(QStringLiteral("minimizeWindowButton"),
                                      QCoreApplication::translate("MainWindow", "Minimize"),
                                      ketupaview::ui::TitleBarGlyph::Minimize);
    connect(minimizeButton_, &QToolButton::clicked, window_, &QWidget::showMinimized);
    closeButton_ = makeTitleButton(QStringLiteral("closeWindowButton"),
                                   QCoreApplication::translate("MainWindow", "Close"),
                                   ketupaview::ui::TitleBarGlyph::Close);
    connect(closeButton_, &QToolButton::clicked, window_, &QWidget::close);

    menuBar_ = new QMenuBar(centralContainer_);
    menuBar_->setMouseTracking(true);
    canvas->setParent(centralContainer_);
    canvas->setMouseTracking(true);
    chromeLayout->addWidget(titleBar_);
    chromeLayout->addWidget(menuBar_);
    centralLayout_->addWidget(chromePanel_);
    centralLayout_->addWidget(canvas, 1);

    overlayStatusBar_ = new QStatusBar(centralContainer_);
    overlayStatusBar_->setObjectName(QStringLiteral("ketupaviewOverlayStatusBar"));
    overlayStatusBar_->setSizeGripEnabled(false);
    overlayStatusBar_->hide();
    connect(statusBar_, &QStatusBar::messageChanged, overlayStatusBar_,
            [this](const QString &message) {
                if (message.isEmpty()) {
                    overlayStatusBar_->clearMessage();
                } else {
                    overlayStatusBar_->showMessage(message);
                }
            });

    window_->setCentralWidget(centralContainer_);
    centralContainer_->installEventFilter(this);
}

QMenuBar *WindowChrome::menuBar() const noexcept
{
    return menuBar_;
}

QWidget *WindowChrome::centralContainer() const noexcept
{
    return centralContainer_;
}

QWidget *WindowChrome::chromePanel() const noexcept
{
    return chromePanel_;
}

QStatusBar *WindowChrome::overlayStatusBar() const noexcept
{
    return overlayStatusBar_;
}

int WindowChrome::imageInformationTopInset() const noexcept
{
    if (!chromeOverlayMode_) {
        return 0;
    }
    const int titleHeight = preferences_.borderlessWindow || window_->isFullScreen()
                                ? 0
                                : titleBar_->sizeHint().height();
    return titleHeight + menuBar_->sizeHint().height();
}

QWidget *WindowChrome::titleBar() const noexcept
{
    return titleBar_;
}

QToolButton *WindowChrome::minimizeButton() const noexcept
{
    return minimizeButton_;
}

QToolButton *WindowChrome::maximizeButton() const noexcept
{
    return maximizeButton_;
}

QToolButton *WindowChrome::fullscreenButton() const noexcept
{
    return fullscreenButton_;
}

QToolButton *WindowChrome::closeButton() const noexcept
{
    return closeButton_;
}

void WindowChrome::applyPreferences(const ketupaview::ViewerPreferences &preferences)
{
    setPreferences(preferences);
    const int hideDelayMilliseconds =
        std::clamp(preferences_.menuBarHideDelaySeconds, 0,
                   ketupaview::MaximumMenuBarHideDelaySeconds) * 1000;
    if (menuBarAutoHideTimer_->interval() != hideDelayMilliseconds) {
        menuBarAutoHideTimer_->setInterval(hideDelayMilliseconds);
    }
    updateChromeBackgrounds();
    setChromeOverlayMode(!preferences_.alwaysShowMenuBar);
    if (preferences_.alwaysShowMenuBar) {
        menuBarAutoHideTimer_->stop();
        menuBar_->show();
    } else if (window_->isVisible()) {
        updateMenuBarAutoHide(QCursor::pos());
    } else {
        menuBar_->show();
    }
    updateAutoHideChrome();
    updateWindowBorder();
}

void WindowChrome::setPreferences(const ketupaview::ViewerPreferences &preferences)
{
    preferences_ = preferences;
}

void WindowChrome::connectMenuAutoHideSignals()
{
    for (QMenu *menu : menuBar_->findChildren<QMenu *>()) {
        connect(menu, &QMenu::aboutToHide, this, [this] {
            if (!preferences_.alwaysShowMenuBar) {
                menuBarAutoHideTimer_->start();
            }
        });
    }
}

void WindowChrome::updateWindowTitle(const QString &title)
{
    titleLabel_->setText(title);
}

void WindowChrome::retranslate()
{
    minimizeButton_->setToolTip(QCoreApplication::translate("MainWindow", "Minimize"));
    closeButton_->setToolTip(QCoreApplication::translate("MainWindow", "Close"));
    maximizeButton_->setToolTip(QCoreApplication::translate(
        "MainWindow", window_->isMaximized() ? "Restore" : "Maximize"));
    fullscreenButton_->setToolTip(QCoreApplication::translate(
        "MainWindow", window_->isFullScreen() ? "Leave fullscreen" : "Enter fullscreen"));
}

void WindowChrome::handleShow()
{
    updateAutoHideChrome();
    updateWindowBorder();
    if (!preferences_.alwaysShowMenuBar) {
        menuBarAutoHideTimer_->start();
    }
}

void WindowChrome::handleWindowStateChange()
{
    updateTitleBarButtons();
    updateAutoHideChrome();
}

void WindowChrome::handlePaletteChange()
{
    updateTitleBarButtons();
    updateChromeBackgrounds();
    updateWindowBorder();
}

void WindowChrome::handleActivationChange()
{
    updateWindowBorder();
}

void WindowChrome::handleWindowActivationEvent()
{
    updateWindowBorder();
}

void WindowChrome::updateTitleBarButtons()
{
    if (titleBar_ == nullptr || maximizeButton_ == nullptr) {
        return;
    }
    const bool maximized = window_->isMaximized();
    const bool fullscreen = window_->isFullScreen();
    minimizeButton_->setAppearanceMode(preferences_.appearanceMode);
    maximizeButton_->setAppearanceMode(preferences_.appearanceMode);
    fullscreenButton_->setAppearanceMode(preferences_.appearanceMode);
    closeButton_->setAppearanceMode(preferences_.appearanceMode);
    const bool windowStateChanged = !titleBarWindowStateInitialized_ ||
                                    titleBarWasMaximized_ != maximized ||
                                    titleBarWasFullscreen_ != fullscreen;

    if (windowStateChanged) {
        maximizeButton_->setGlyph(maximized ? ketupaview::ui::TitleBarGlyph::Restore
                                            : ketupaview::ui::TitleBarGlyph::Maximize);
        maximizeButton_->setToolTip(maximized ? QCoreApplication::translate("MainWindow", "Restore") : QCoreApplication::translate("MainWindow", "Maximize"));
        maximizeButton_->setEnabled(!fullscreen);
        fullscreenButton_->setToolTip(fullscreen ? QCoreApplication::translate("MainWindow", "Leave fullscreen")
                                                 : QCoreApplication::translate("MainWindow", "Enter fullscreen"));
        titleBarWasMaximized_ = maximized;
        titleBarWasFullscreen_ = fullscreen;
        titleBarWindowStateInitialized_ = true;
    }
}

void WindowChrome::updateWindowBorder()
{
    if (centralContainer_ == nullptr || centralContainer_->layout() == nullptr) {
        return;
    }
    if (!preferences_.showWindowBorder) {
        centralContainer_->setStyleSheet(QString());
        centralContainer_->layout()->setContentsMargins(0, 0, 0, 0);
        updateOverlayGeometry();
        return;
    }

    const int width = std::clamp(preferences_.windowBorderWidth, 1, 30);
    const bool focused = window_->isActiveWindow();
    const QColor configuredColor(preferences_.windowBorderColor);
    QString borderColor;
    if (focused || preferences_.showBorderWhenUnfocused) {
        borderColor = (configuredColor.isValid() ? configuredColor
                                                 : QColor(QStringLiteral("#00FFFF")))
                          .name();
    } else if (preferences_.blendBorderIntoWindowWhenUnfocused) {
        borderColor = window_->palette().color(QPalette::Window).name();
    } else {
        borderColor = QStringLiteral("transparent");
    }
    centralContainer_->setStyleSheet(
        QStringLiteral("QWidget#ketupaviewCentralContainer { border: %1px solid %2; }")
            .arg(width)
            .arg(borderColor));
    centralContainer_->layout()->setContentsMargins(width, width, width, width);
    updateOverlayGeometry();
}

void WindowChrome::updateChromeBackgrounds()
{
    const ketupaview::ui::ThemeColors colors =
        ketupaview::ui::themeColors(preferences_.appearanceMode);
    const QColor background = colors.surface;
    const int alpha = qRound(std::clamp(preferences_.chromeOpacityPercent, 0, 100) * 255.0 /
                             100.0);
    const QString rgba = QStringLiteral("rgba(%1, %2, %3, %4)")
                             .arg(background.red())
                             .arg(background.green())
                             .arg(background.blue())
                             .arg(alpha);
    const QString foreground = colors.text.name();
    const auto rgbaColor = [](const QColor &color) {
        return QStringLiteral("rgba(%1, %2, %3, %4)")
            .arg(color.red())
            .arg(color.green())
            .arg(color.blue())
            .arg(color.alpha());
    };
#if !defined(Q_OS_WIN)
    const QString border = colors.border.name();
    const QString selection = colors.selection.name();
    const QString selectionText = colors.selectionText.name();
#endif
    const QString titleBarStyle =
        QStringLiteral(
            "QWidget#ketupaviewTitleBar { background-color: %1; color: %2; }"
            "QWidget#ketupaviewTitleBar QToolButton { border: none; border-radius: 0px; "
            "padding: 0px; }")
            .arg(rgba, foreground);
    titleBar_->setStyleSheet(titleBarStyle);
#if defined(Q_OS_WIN)
    const QString menuBarStyle =
        QStringLiteral(
            "QMenuBar { background-color: %1; color: %2; }"
            "QMenuBar::item { background-color: transparent; color: %2; padding: 4px 8px; }"
            "QMenuBar::item:selected { background-color: %3; color: %2; }")
            .arg(rgba, foreground, rgbaColor(colors.hoverOverlay));
    const QString menuStyle =
        ketupaview::ui::menuWidgetStyleSheet(preferences_.appearanceMode);
    for (QMenu *menu : menuBar_->findChildren<QMenu *>()) {
        menu->setStyleSheet(menuStyle);
    }
#else
    const QString menuBarStyle =
        QStringLiteral(
            "QMenuBar { background-color: %1; color: %2; }"
            "QMenuBar::item { background-color: transparent; color: %2; padding: 4px 8px; }"
            "QMenuBar::item:selected { background-color: %3; color: %2; }"
            "QMenu { background-color: %1; color: %2; border: 1px solid %4; }"
            "QMenu::item { padding: 5px 24px 5px 24px; }"
            "QMenu::item:selected { background-color: %5; color: %6; }"
            "QMenu::separator { height: 1px; background-color: %4; margin: 4px 8px; }")
            .arg(rgba, foreground, rgbaColor(colors.hoverOverlay), border, selection,
                 selectionText);
#endif
    menuBar_->setStyleSheet(menuBarStyle);
    const QString statusBarStyle =
        QStringLiteral("QStatusBar { background-color: %1; color: %2; }")
            .arg(rgba, foreground);
    statusBar_->setStyleSheet(statusBarStyle);
    overlayStatusBar_->setStyleSheet(statusBarStyle);
}

void WindowChrome::setChromeOverlayMode(bool enabled)
{
    if (chromeOverlayMode_ == enabled) {
        return;
    }
    chromeOverlayMode_ = enabled;
    if (enabled) {
        centralLayout_->removeWidget(chromePanel_);
        chromePanel_->setParent(centralContainer_);
        statusBar_->hide();
    } else {
        overlayStatusBar_->hide();
        centralLayout_->insertWidget(0, chromePanel_);
        statusBar_->setVisible(preferences_.showStatusBar);
    }
    centralLayout_->activate();
    updateOverlayGeometry();
}

QRect WindowChrome::centralContentRect() const
{
    // QLayout::contentsRect() may be empty during an unactivated/reconfigured
    // overlay layout even while the central widget has a valid size. The widget
    // geometry and our explicitly configured border margins remain reliable.
    return centralContainer_->rect().marginsRemoved(centralLayout_->contentsMargins());
}

void WindowChrome::updateOverlayGeometry()
{
    if (!chromeOverlayMode_ || centralLayout_ == nullptr) {
        return;
    }
    const QRect contentRect = centralContentRect();
    const int chromeHeight = chromePanel_->sizeHint().height();
    const int statusHeight = overlayStatusBar_->sizeHint().height();
    chromePanel_->setGeometry(contentRect.x(), contentRect.y(), contentRect.width(), chromeHeight);
    overlayStatusBar_->setGeometry(contentRect.x(), contentRect.bottom() - statusHeight + 1,
                                   contentRect.width(), statusHeight);
    chromePanel_->raise();
    overlayStatusBar_->raise();
}

void WindowChrome::updateAutoHideChrome()
{
    if (menuBar_ == nullptr || titleBar_ == nullptr) {
        return;
    }
    const bool menuBarAutoHidden = !preferences_.alwaysShowMenuBar && menuBar_->isHidden();
    const bool hideTitleBar = preferences_.borderlessWindow ||
                              (preferences_.hideTitleBarWithMenuBar && menuBarAutoHidden);
    const bool showTitleBar = !window_->isFullScreen() && !hideTitleBar;
    if (titleBar_->isHidden() == showTitleBar) {
        titleBar_->setVisible(showTitleBar);
    }
    chromePanel_->setVisible(!titleBar_->isHidden() || !menuBar_->isHidden());
    const bool statusBarAutoHidden = preferences_.hideStatusBarWithMenuBar &&
                                     menuBarAutoHidden;
    const bool showStatusBar = preferences_.showStatusBar && !statusBarAutoHidden;
    if (chromeOverlayMode_) {
        statusBar_->hide();
        overlayStatusBar_->setVisible(showStatusBar);
    } else if (statusBar_->isHidden() == showStatusBar) {
        statusBar_->setVisible(showStatusBar);
    }
    if (compactCounterUpdater_) {
        compactCounterUpdater_();
    }
    updateTitleBarButtons();
    updateOverlayGeometry();
}

bool WindowChrome::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == centralContainer_ && event->type() == QEvent::Resize) {
        updateOverlayGeometry();
    } else if (watched == window_) {
        if (event->type() == QEvent::Leave) {
            // On Wayland the global cursor position can be stale outside our surface.
            pointerOutsideWindow_ = true;
            if (!preferences_.alwaysShowMenuBar && menuBar_->isVisible() &&
                !menuBarAutoHideTimer_->isActive()) {
                menuBarAutoHideTimer_->start();
            }
        } else if (event->type() == QEvent::Enter) {
            pointerOutsideWindow_ = false;
            const auto *enterEvent = static_cast<QEnterEvent *>(event);
            updateMenuBarAutoHide(enterEvent->globalPosition().toPoint());
        }
    }
    return QObject::eventFilter(watched, event);
}

bool WindowChrome::isInMenuBarRevealZone(const QPoint &globalPosition) const
{
    const QRect frame = window_->frameGeometry();
    const bool inFrameTopEdge = frame.contains(globalPosition) &&
                                globalPosition.y() <= frame.top() + menuBarRevealHeight;

    // Hidden chrome widgets cannot receive hover events, and their geometry can collapse.
    // Reconstruct the original top chrome area so hovering where the menu used to be
    // reveals it without requiring the pointer to reach the narrow window edge.
    const QPoint localPosition = centralContainer_->mapFromGlobal(globalPosition);
    const QRect contentRect = centralContentRect();
    const int titleHeight = preferences_.borderlessWindow || window_->isFullScreen()
                                ? 0
                                : titleBar_->sizeHint().height();
    const QRect chromeRevealRect(contentRect.left(), contentRect.top(), contentRect.width(),
                                 titleHeight + menuBar_->sizeHint().height());
    return inFrameTopEdge || chromeRevealRect.contains(localPosition);
}

bool WindowChrome::isOverTitleBar(const QPoint &globalPosition) const
{
    return titleBar_ != nullptr && titleBar_->isVisible() &&
           titleBar_->rect().contains(titleBar_->mapFromGlobal(globalPosition));
}

void WindowChrome::updateMenuBarAutoHide(const QPoint &globalPosition)
{
    if (preferences_.alwaysShowMenuBar) {
        menuBarAutoHideTimer_->stop();
        menuBar_->show();
        updateAutoHideChrome();
        return;
    }
    if (isContextMenuPopupOpen()) {
        return;
    }
    if (pointerOutsideWindow_) {
        // Child leave events may still report the last position inside this window.
        if (menuBar_->isVisible() && !menuBarAutoHideTimer_->isActive()) {
            menuBarAutoHideTimer_->start();
        }
        return;
    }

    const bool inRevealZone = isInMenuBarRevealZone(globalPosition);
    const bool overMenuBar = menuBar_->isVisible() &&
                             menuBar_->rect().contains(menuBar_->mapFromGlobal(globalPosition));
    const bool overTitleBar = isOverTitleBar(globalPosition);
    const bool popupOpen = QApplication::activePopupWidget() != nullptr;
    if (inRevealZone || overMenuBar || overTitleBar || popupOpen) {
        menuBarAutoHideTimer_->stop();
        menuBar_->show();
        updateAutoHideChrome();
    } else if (menuBar_->isVisible() && !menuBarAutoHideTimer_->isActive()) {
        // Keep one delay from leaving the menu instead of restarting on each move.
        menuBarAutoHideTimer_->start();
    }
}

void WindowChrome::hideMenuBarIfPointerAway(const QPoint &globalPosition)
{
    if (preferences_.alwaysShowMenuBar) {
        menuBar_->show();
        updateAutoHideChrome();
        return;
    }
    if (QApplication::activePopupWidget() != nullptr) {
        if (!isContextMenuPopupOpen() || menuBar_->isVisible()) {
            if (menuBarAutoHideTimer_->interval() == 0) {
                // Zero-delay timers must not spin continuously while a popup stays open.
                QTimer::singleShot(100, this,
                                   [this] { hideMenuBarIfPointerAway(QCursor::pos()); });
            } else {
                menuBarAutoHideTimer_->start();
            }
        }
        return;
    }
    if (pointerOutsideWindow_) {
        menuBar_->hide();
        updateAutoHideChrome();
        return;
    }

    const bool inRevealZone = isInMenuBarRevealZone(globalPosition);
    const bool overMenuBar = menuBar_->isVisible() &&
                             menuBar_->rect().contains(menuBar_->mapFromGlobal(globalPosition));
    const bool overTitleBar = isOverTitleBar(globalPosition);
    if (!inRevealZone && !overMenuBar && !overTitleBar) {
        menuBar_->hide();
        updateAutoHideChrome();
    }
}
