#include "viewer_actions.h"

#include "image/image_canvas.h"
#include "platform/file_manager_reveal.h"
#include "ui/application_theme.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QFileInfo>
#include <QKeySequence>
#include <QMainWindow>
#include <QMouseEvent>
#include <QMenu>
#include <QMenuBar>
#include <QSignalBlocker>
#include <QSet>
#include <QUrl>

#if defined(Q_OS_WIN)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dwmapi.h>
#endif

#include <utility>

namespace {

class PersistentActionMenu final : public QMenu {
public:
    using QMenu::QMenu;

    void keepOpenOnTrigger(QAction *action)
    {
        persistentActions_.insert(action);
    }

protected:
    void mouseReleaseEvent(QMouseEvent *event) override
    {
        QAction *action = actionAt(event->position().toPoint());
        if (event->button() == Qt::LeftButton && persistentActions_.contains(action)) {
            if (action->isEnabled()) {
                action->trigger();
            }
            event->accept();
            return;
        }
        const bool closeParentMenu = event->button() == Qt::LeftButton && action != nullptr &&
                                     action->isEnabled();
        QMenu::mouseReleaseEvent(event);
        if (closeParentMenu) {
            if (auto *parentMenu = qobject_cast<QMenu *>(parentWidget())) {
                parentMenu->close();
            }
        }
    }

private:
    QSet<QAction *> persistentActions_;
};

void removeDarkContextMenuShadow(QMenu *menu, ketupaview::AppearanceMode appearanceMode)
{
#if defined(Q_OS_WIN)
    if (appearanceMode == ketupaview::AppearanceMode::Dark) {
        menu->setWindowFlag(Qt::NoDropShadowWindowHint, true);
        const DWM_WINDOW_CORNER_PREFERENCE squareCorners = DWMWCP_DONOTROUND;
        const HWND menuWindow = reinterpret_cast<HWND>(menu->winId());
        DwmSetWindowAttribute(menuWindow, DWMWA_WINDOW_CORNER_PREFERENCE, &squareCorners,
                              sizeof(squareCorners));
    }
#else
    Q_UNUSED(menu)
    Q_UNUSED(appearanceMode)
#endif
}

} // namespace

ViewerActions::ViewerActions(QMainWindow *window, QMenuBar *menuBar, Callbacks callbacks)
    : QObject(window)
    , window_(window)
    , menuBar_(menuBar)
    , callbacks_(std::move(callbacks))
{
}

void ViewerActions::create(const ketupaview::ViewerPreferences &preferences)
{
    appearanceMode_ = preferences.appearanceMode;
    createFileMenu(preferences);
    createSlideshowMenu(preferences);
    createNavigationMenu();
    createViewMenu(preferences);
    retranslate();
}

void ViewerActions::retranslate()
{
    const auto setMenuTitle = [this](const char *name, const char *text) {
        if (QMenu *menu = menuBar_->findChild<QMenu *>(QString::fromLatin1(name))) {
            menu->setTitle(QCoreApplication::translate("MainWindow", text));
        }
    };
    const auto setActionText = [this](const char *name, const char *text) {
        if (QAction *action = window_->findChild<QAction *>(QString::fromLatin1(name))) {
            action->setText(QCoreApplication::translate("MainWindow", text));
        }
    };
    setMenuTitle("fileMenu", "&File");
    setMenuTitle("slideshowMenu", "&Slideshow");
    setMenuTitle("navigationMenu", "&Navigate");
    setMenuTitle("viewMenu", "&View");

    setActionText("openImageAction", "&Open…");
    setActionText("openFolderAction", "Open folder…");
    setActionText("openNewInstanceAction", "Open as new instance");
    setActionText("closeCurrentSourceAction", "Close");
    setActionText("deleteCurrentFileAction", "Delete current file…");
    setActionText("preferencesAction", "Preferences…");
    setActionText("exitAction", "Exit");
    setActionText("slideshowStopAction", "Stop Slideshow");
    setActionText("slideshowRepeatAction", "Repeat");
    setActionText("slideshowRandomAction", "Random");
    setActionText("previousPageAction", "Previous image/page");
    setActionText("nextPageAction", "Next image/page");
    setActionText("previousCollectionAction", "Previous folder/archive");
    setActionText("nextCollectionAction", "Next folder/archive");
    setActionText("fitWindowAction", "Fit to window");
    setActionText("fitWidthAction", "Fit to width");
    setActionText("actualSizeAction", "Actual size");
    setActionText("zoomInAction", "Zoom in");
    setActionText("zoomOutAction", "Zoom out");
    setActionText("rotateClockwiseAction", "Rotate clockwise");
    setActionText("rotateCounterClockwiseAction", "Rotate counter-clockwise");
    setActionText("flipHorizontalAction", "Flip horizontally");
    setActionText("flipVerticalAction", "Flip vertically");
    setActionText("toggleFullscreenAction", "Fullscreen");
    setActionText("leaveFullscreenAction", "Leave fullscreen");
    setActionText("showExifInformationAction", "Show EXIF information");
    setActionText("keepMenuBarVisibleAction", "Keep menu bar visible");
    if (showExifInformationAction_ != nullptr) {
        showExifInformationAction_->setToolTip(QCoreApplication::translate(
            "MainWindow",
            "Show the image filename, file size, modification date, and image type."));
    }
    if (alwaysShowMenuBarAction_ != nullptr) {
        alwaysShowMenuBarAction_->setToolTip(QCoreApplication::translate(
            "MainWindow",
            "When unchecked, move the pointer to the top edge to reveal the menu bar and any "
            "auto-hidden title or status bars."));
    }
    for (auto it = slideshowIntervalActions_.cbegin();
         it != slideshowIntervalActions_.cend(); ++it) {
        it.value()->setText(QCoreApplication::translate("MainWindow", "%n second(s)",
                                                        nullptr, it.key()));
    }
}

void ViewerActions::createSlideshowMenu(const ketupaview::ViewerPreferences &preferences)
{
    QMenu *slideshowMenu =
        menuBar_->addMenu(QCoreApplication::translate("MainWindow", "&Slideshow"));
    slideshowMenu->setObjectName(QStringLiteral("slideshowMenu"));
    slideshowIntervalGroup_ = new QActionGroup(this);
    slideshowIntervalGroup_->setExclusive(true);

    slideshowStopAction_ = slideshowMenu->addAction(
        QCoreApplication::translate("MainWindow", "Stop Slideshow"));
    slideshowStopAction_->setObjectName(QStringLiteral("slideshowStopAction"));
    slideshowStopAction_->setCheckable(true);
    slideshowIntervalGroup_->addAction(slideshowStopAction_);
    registerWindowShortcut(slideshowStopAction_);
    connect(slideshowStopAction_, &QAction::triggered, this, [this] {
        callbacks_.slideshowIntervalSelected(0);
    });

    const auto addInterval = [this, slideshowMenu](int seconds, bool quickShortcut) {
        const QString objectName = QStringLiteral("slideshowInterval%1Action").arg(seconds);
        const QString text = QCoreApplication::translate("MainWindow", "%n second(s)",
                                                         nullptr, seconds);
        QAction *action = slideshowMenu->addAction(text);
        action->setObjectName(objectName);
        action->setCheckable(true);
        slideshowIntervalGroup_->addAction(action);
        slideshowIntervalActions_.insert(seconds, action);
        if (quickShortcut) {
            registerWindowShortcut(action);
        }
        connect(action, &QAction::triggered, this, [this, seconds] {
            callbacks_.slideshowIntervalSelected(seconds);
        });
    };
    for (int seconds = 1; seconds <= 9; ++seconds) {
        addInterval(seconds, true);
    }
    slideshowMenu->addSeparator();
    for (const int seconds : ketupaview::AdditionalSlideshowIntervalsSeconds) {
        addInterval(seconds, false);
    }
    slideshowMenu->addSeparator();
    slideshowRepeatAction_ =
        slideshowMenu->addAction(QCoreApplication::translate("MainWindow", "Repeat"));
    slideshowRepeatAction_->setObjectName(QStringLiteral("slideshowRepeatAction"));
    slideshowRepeatAction_->setCheckable(true);
    slideshowRepeatAction_->setChecked(preferences.slideshowRepeat);
    connect(slideshowRepeatAction_, &QAction::toggled, this,
            [this](bool repeat) { callbacks_.slideshowRepeatChanged(repeat); });
    slideshowRandomAction_ =
        slideshowMenu->addAction(QCoreApplication::translate("MainWindow", "Random"));
    slideshowRandomAction_->setObjectName(QStringLiteral("slideshowRandomAction"));
    slideshowRandomAction_->setCheckable(true);
    slideshowRandomAction_->setChecked(preferences.slideshowRandom);
    connect(slideshowRandomAction_, &QAction::toggled, this,
            [this](bool random) { callbacks_.slideshowRandomChanged(random); });
    setSlideshowInterval(0);
}

void ViewerActions::registerWindowShortcut(QAction *action)
{
    action->setShortcutContext(Qt::WindowShortcut);
    window_->addAction(action);
}

void ViewerActions::bindCommand(QAction *action, ketupaview::ViewerCommand command)
{
    registerWindowShortcut(action);
    connect(action, &QAction::triggered, this,
            [this, command] { callbacks_.dispatchCommand(command, QStringLiteral("unknown")); });
}

void ViewerActions::createFileMenu(const ketupaview::ViewerPreferences &preferences)
{
    QMenu *fileMenu = menuBar_->addMenu(QCoreApplication::translate("MainWindow", "&File"));
    fileMenu->setObjectName(QStringLiteral("fileMenu"));
    auto *openAction = fileMenu->addAction(QCoreApplication::translate("MainWindow", "&Open…"));
    openAction->setObjectName(QStringLiteral("openImageAction"));
    openAction->setShortcut(QKeySequence::Open);
    bindCommand(openAction, ketupaview::ViewerCommand::OpenImage);

    auto *openFolderAction =
        fileMenu->addAction(QCoreApplication::translate("MainWindow", "Open folder…"));
    openFolderAction->setObjectName(QStringLiteral("openFolderAction"));
    openFolderAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_O));
    bindCommand(openFolderAction, ketupaview::ViewerCommand::OpenFolder);

    openNewInstanceAction_ = new QAction(
        QCoreApplication::translate("MainWindow", "Open as new instance"), window_);
    openNewInstanceAction_->setObjectName(QStringLiteral("openNewInstanceAction"));
    bindCommand(openNewInstanceAction_, ketupaview::ViewerCommand::OpenAsNewInstance);
    closeCurrentSourceAction_ = new QAction(
        QCoreApplication::translate("MainWindow", "Close"), window_);
    closeCurrentSourceAction_->setObjectName(QStringLiteral("closeCurrentSourceAction"));
    bindCommand(closeCurrentSourceAction_, ketupaview::ViewerCommand::CloseCurrentSource);

    auto *deleteCurrentFileAction =
        new QAction(QCoreApplication::translate("MainWindow", "Delete current file…"), window_);
    deleteCurrentFileAction->setObjectName(QStringLiteral("deleteCurrentFileAction"));
    deleteCurrentFileAction->setShortcut(QKeySequence(Qt::Key_Delete));
    bindCommand(deleteCurrentFileAction, ketupaview::ViewerCommand::DeleteCurrentFile);
    auto *preferencesAction =
        fileMenu->addAction(QCoreApplication::translate("MainWindow", "Preferences…"));
    preferencesAction->setObjectName(QStringLiteral("preferencesAction"));
    preferencesAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Comma));
    bindCommand(preferencesAction, ketupaview::ViewerCommand::OpenPreferences);
    fileMenu->addSeparator();
    auto *exitAction = fileMenu->addAction(QCoreApplication::translate("MainWindow", "Exit"));
    exitAction->setObjectName(QStringLiteral("exitAction"));
    exitAction->setShortcut(QKeySequence::Quit);
    registerWindowShortcut(exitAction);
    connect(exitAction, &QAction::triggered, window_, &QWidget::close);
}

void ViewerActions::createNavigationMenu()
{
    QMenu *navigationMenu =
        menuBar_->addMenu(QCoreApplication::translate("MainWindow", "&Navigate"));
    navigationMenu->setObjectName(QStringLiteral("navigationMenu"));
    auto *previousPageAction = navigationMenu->addAction(
        QCoreApplication::translate("MainWindow", "Previous image/page"));
    previousPageAction->setObjectName(QStringLiteral("previousPageAction"));
    previousPageAction->setShortcut(QKeySequence(Qt::Key_Left));
    bindCommand(previousPageAction, ketupaview::ViewerCommand::PreviousPage);
    auto *nextPageAction = navigationMenu->addAction(
        QCoreApplication::translate("MainWindow", "Next image/page"));
    nextPageAction->setObjectName(QStringLiteral("nextPageAction"));
    nextPageAction->setShortcut(QKeySequence(Qt::Key_Right));
    bindCommand(nextPageAction, ketupaview::ViewerCommand::NextPage);
    navigationMenu->addSeparator();
    auto *previousCollectionAction = navigationMenu->addAction(
        QCoreApplication::translate("MainWindow", "Previous folder/archive"));
    previousCollectionAction->setObjectName(QStringLiteral("previousCollectionAction"));
    previousCollectionAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Left));
    bindCommand(previousCollectionAction, ketupaview::ViewerCommand::PreviousCollection);
    auto *nextCollectionAction = navigationMenu->addAction(
        QCoreApplication::translate("MainWindow", "Next folder/archive"));
    nextCollectionAction->setObjectName(QStringLiteral("nextCollectionAction"));
    nextCollectionAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Right));
    bindCommand(nextCollectionAction, ketupaview::ViewerCommand::NextCollection);
}

void ViewerActions::createViewMenu(const ketupaview::ViewerPreferences &preferences)
{
    QMenu *viewMenu = menuBar_->addMenu(QCoreApplication::translate("MainWindow", "&View"));
    viewMenu->setObjectName(QStringLiteral("viewMenu"));
    const auto addCommand = [this, viewMenu](const QString &text, const QString &name,
                                             const QKeySequence &shortcut,
                                             ketupaview::ViewerCommand command) {
        auto *action = viewMenu->addAction(text);
        action->setObjectName(name);
        action->setShortcut(shortcut);
        bindCommand(action, command);
    };
    addCommand(QCoreApplication::translate("MainWindow", "Fit to window"), QStringLiteral("fitWindowAction"),
               QKeySequence(Qt::Key_F), ketupaview::ViewerCommand::FitToWindow);
    addCommand(QCoreApplication::translate("MainWindow", "Fit to width"), QStringLiteral("fitWidthAction"),
               QKeySequence(Qt::Key_W), ketupaview::ViewerCommand::FitToWidth);
    addCommand(QCoreApplication::translate("MainWindow", "Actual size"), QStringLiteral("actualSizeAction"),
               QKeySequence(Qt::Key_1), ketupaview::ViewerCommand::ActualSize);
    addCommand(QCoreApplication::translate("MainWindow", "Zoom in"), QStringLiteral("zoomInAction"),
               QKeySequence(Qt::Key_Plus),
               ketupaview::ViewerCommand::ZoomIn);
    addCommand(QCoreApplication::translate("MainWindow", "Zoom out"), QStringLiteral("zoomOutAction"),
               QKeySequence(Qt::Key_Minus),
               ketupaview::ViewerCommand::ZoomOut);
    addCommand(QCoreApplication::translate("MainWindow", "Rotate clockwise"),
               QStringLiteral("rotateClockwiseAction"),
               QKeySequence(Qt::Key_R), ketupaview::ViewerCommand::RotateClockwise);
    addCommand(QCoreApplication::translate("MainWindow", "Rotate counter-clockwise"),
               QStringLiteral("rotateCounterClockwiseAction"),
               QKeySequence(Qt::SHIFT | Qt::Key_R),
               ketupaview::ViewerCommand::RotateCounterClockwise);
    addCommand(QCoreApplication::translate("MainWindow", "Flip horizontally"),
               QStringLiteral("flipHorizontalAction"),
               QKeySequence(Qt::Key_H), ketupaview::ViewerCommand::FlipHorizontal);
    addCommand(QCoreApplication::translate("MainWindow", "Flip vertically"),
               QStringLiteral("flipVerticalAction"),
               QKeySequence(Qt::Key_V), ketupaview::ViewerCommand::FlipVertical);
    addCommand(QCoreApplication::translate("MainWindow", "Fullscreen"),
               QStringLiteral("toggleFullscreenAction"),
               QKeySequence(Qt::Key_F11), ketupaview::ViewerCommand::ToggleFullscreen);
    addCommand(QCoreApplication::translate("MainWindow", "Leave fullscreen"),
               QStringLiteral("leaveFullscreenAction"),
               QKeySequence(Qt::Key_Escape), ketupaview::ViewerCommand::ExitFullscreen);

    viewMenu->addSeparator();
    showExifInformationAction_ = viewMenu->addAction(
        QCoreApplication::translate("MainWindow", "Show EXIF information"));
    showExifInformationAction_->setObjectName(QStringLiteral("showExifInformationAction"));
    showExifInformationAction_->setCheckable(true);
    showExifInformationAction_->setChecked(preferences.showExifInformation);
    registerWindowShortcut(showExifInformationAction_);
    showExifInformationAction_->setToolTip(
        QCoreApplication::translate(
            "MainWindow", "Show the image filename, file size, modification date, and image type."));
    connect(showExifInformationAction_, &QAction::toggled, this,
            [this](bool enabled) { callbacks_.showExifInformationChanged(enabled); });

    viewMenu->addSeparator();
    alwaysShowMenuBarAction_ = viewMenu->addAction(
        QCoreApplication::translate("MainWindow", "Keep menu bar visible"));
    alwaysShowMenuBarAction_->setObjectName(QStringLiteral("keepMenuBarVisibleAction"));
    alwaysShowMenuBarAction_->setCheckable(true);
    alwaysShowMenuBarAction_->setChecked(preferences.alwaysShowMenuBar);
    alwaysShowMenuBarAction_->setToolTip(
        QCoreApplication::translate(
            "MainWindow", "When unchecked, move the pointer to the top edge to reveal the menu bar and any "
                           "auto-hidden title or status bars."));
    connect(alwaysShowMenuBarAction_, &QAction::toggled, this, [this](bool alwaysShow) {
        callbacks_.alwaysShowMenuBarChanged(alwaysShow);
    });
}

void ViewerActions::applyPreferences(const ketupaview::ViewerPreferences &preferences)
{
    appearanceMode_ = preferences.appearanceMode;
    if (alwaysShowMenuBarAction_ != nullptr) {
        const QSignalBlocker blocker(alwaysShowMenuBarAction_);
        alwaysShowMenuBarAction_->setChecked(preferences.alwaysShowMenuBar);
    }
    if (showExifInformationAction_ != nullptr) {
        const QSignalBlocker blocker(showExifInformationAction_);
        showExifInformationAction_->setChecked(preferences.showExifInformation);
    }
    if (slideshowRepeatAction_ != nullptr) {
        const QSignalBlocker blocker(slideshowRepeatAction_);
        slideshowRepeatAction_->setChecked(preferences.slideshowRepeat);
    }
    if (slideshowRandomAction_ != nullptr) {
        const QSignalBlocker blocker(slideshowRandomAction_);
        slideshowRandomAction_->setChecked(preferences.slideshowRandom);
    }
    for (const int seconds : ketupaview::AdditionalSlideshowIntervalsSeconds) {
        if (QAction *action = slideshowIntervalActions_.value(seconds, nullptr)) {
            action->setVisible(preferences.slideshowAdditionalIntervalsSeconds.contains(seconds));
        }
    }
    for (auto it = preferences.keyboardShortcuts.cbegin();
         it != preferences.keyboardShortcuts.cend(); ++it) {
        if (QAction *action = window_->findChild<QAction *>(it.key())) {
            if (it.key() == QStringLiteral("zoomInAction") && it.value() == QStringLiteral("+")) {
                action->setShortcuts({QKeySequence(Qt::Key_Plus),
                                      QKeySequence(Qt::SHIFT | Qt::Key_3),
                                      QKeySequence(Qt::Key_Plus | Qt::KeypadModifier)});
            } else if (it.key() == QStringLiteral("zoomOutAction") &&
                       it.value() == QStringLiteral("-")) {
                action->setShortcuts({QKeySequence(Qt::Key_Minus),
                                      QKeySequence(Qt::Key_Minus | Qt::KeypadModifier)});
            } else {
                action->setShortcut(QKeySequence(it.value(), QKeySequence::PortableText));
            }
        }
    }
}

void ViewerActions::setSlideshowInterval(int intervalSeconds)
{
    if (slideshowStopAction_ == nullptr) {
        return;
    }
    slideshowStopAction_->setChecked(intervalSeconds == 0);
    for (auto it = slideshowIntervalActions_.cbegin();
         it != slideshowIntervalActions_.cend(); ++it) {
        it.value()->setChecked(it.key() == intervalSeconds);
    }
}

void ViewerActions::showContextMenu(const QPoint &globalPosition,
                                    const ContextMenuState &state, ImageCanvas *imageCanvas)
{
    QMenu menu(window_);
    menu.setObjectName(QStringLiteral("ketupaviewContextMenu"));
    removeDarkContextMenuShadow(&menu, appearanceMode_);
    menu.setStyleSheet(ketupaview::ui::contextMenuStyleSheet(appearanceMode_));
    auto *openFile = menu.addAction(QCoreApplication::translate("MainWindow", "Open file…"));
    openFile->setObjectName(QStringLiteral("contextOpenFileAction"));
    connect(openFile, &QAction::triggered, this, [this] {
        callbacks_.dispatchCommand(ketupaview::ViewerCommand::OpenImage,
                                   QStringLiteral("context_menu"));
    });
    auto *openFolder = menu.addAction(QCoreApplication::translate("MainWindow", "Open folder…"));
    openFolder->setObjectName(QStringLiteral("contextOpenFolderAction"));
    connect(openFolder, &QAction::triggered, this, [this] {
        callbacks_.dispatchCommand(ketupaview::ViewerCommand::OpenFolder,
                                   QStringLiteral("context_menu"));
    });
    auto *openNewInstance = menu.addAction(
        QCoreApplication::translate("MainWindow", "Open as new instance"));
    openNewInstance->setObjectName(QStringLiteral("contextOpenNewInstanceAction"));
    openNewInstance->setEnabled(state.hasImage && !state.currentPath.isEmpty());
    openNewInstance->setShortcut(openNewInstanceAction_->shortcut());
    openNewInstance->setShortcutContext(Qt::WidgetShortcut);
    connect(openNewInstance, &QAction::triggered, this, [this] {
        callbacks_.dispatchCommand(ketupaview::ViewerCommand::OpenAsNewInstance,
                                   QStringLiteral("context_menu"));
    });
    auto *closeCurrentSource =
        menu.addAction(QCoreApplication::translate("MainWindow", "Close"));
    closeCurrentSource->setObjectName(QStringLiteral("contextCloseCurrentSourceAction"));
    closeCurrentSource->setEnabled(state.hasImage || state.hasCurrentImage);
    closeCurrentSource->setShortcut(closeCurrentSourceAction_->shortcut());
    closeCurrentSource->setShortcutContext(Qt::WidgetShortcut);
    connect(closeCurrentSource, &QAction::triggered, this, [this] {
        callbacks_.dispatchCommand(ketupaview::ViewerCommand::CloseCurrentSource,
                                   QStringLiteral("context_menu"));
    });

    menu.addSeparator();
    auto *firstImage = menu.addAction(QCoreApplication::translate("MainWindow", "First image"));
    firstImage->setObjectName(QStringLiteral("contextFirstImageAction"));
    firstImage->setEnabled(state.hasCurrentImage && state.currentIndex > 0);
    connect(firstImage, &QAction::triggered, this,
            [this] { callbacks_.navigateToBoundary(false); });
    auto *lastImage = menu.addAction(QCoreApplication::translate("MainWindow", "Last image"));
    lastImage->setObjectName(QStringLiteral("contextLastImageAction"));
    lastImage->setEnabled(state.hasCurrentImage && state.currentIndex + 1 < state.imageCount);
    connect(lastImage, &QAction::triggered, this,
            [this] { callbacks_.navigateToBoundary(true); });
    auto *previousCollection = menu.addAction(
        QCoreApplication::translate("MainWindow", "Previous folder/archive"));
    previousCollection->setObjectName(QStringLiteral("contextPreviousCollectionAction"));
    previousCollection->setEnabled(state.collectionCount > 1);
    connect(previousCollection, &QAction::triggered, this,
            [this] { callbacks_.navigateCollection(false); });
    auto *nextCollection = menu.addAction(QCoreApplication::translate("MainWindow", "Next folder/archive"));
    nextCollection->setObjectName(QStringLiteral("contextNextCollectionAction"));
    nextCollection->setEnabled(state.collectionCount > 1);
    connect(nextCollection, &QAction::triggered, this,
            [this] { callbacks_.navigateCollection(true); });

    auto *zoomMenu = new PersistentActionMenu(&menu);
    zoomMenu->setObjectName(QStringLiteral("contextZoomMenu"));
    zoomMenu->setTitle(QCoreApplication::translate("MainWindow", "Zoom"));
    menu.addMenu(zoomMenu);
    removeDarkContextMenuShadow(zoomMenu, appearanceMode_);
    zoomMenu->setStyleSheet(ketupaview::ui::contextMenuStyleSheet(appearanceMode_));
    const auto addZoomAction = [this, zoomMenu](const QString &name, const QString &text,
                                                ketupaview::ViewerCommand command,
                                                bool keepOpen) {
        QAction *action = zoomMenu->addAction(text);
        action->setObjectName(name);
        if (keepOpen) {
            zoomMenu->keepOpenOnTrigger(action);
        }
        connect(action, &QAction::triggered, this,
                [this, command] {
                    callbacks_.dispatchCommand(command, QStringLiteral("context_menu"));
                });
        return action;
    };
    addZoomAction(QStringLiteral("contextZoomInAction"), QCoreApplication::translate("MainWindow", "Zoom in"),
                  ketupaview::ViewerCommand::ZoomIn, true);
    addZoomAction(QStringLiteral("contextZoomOutAction"),
                  QCoreApplication::translate("MainWindow", "Zoom out"),
                  ketupaview::ViewerCommand::ZoomOut, true);
    addZoomAction(QStringLiteral("contextResetZoomAction"),
                  QCoreApplication::translate("MainWindow", "Reset zoom"),
                  ketupaview::ViewerCommand::FitToWindow, false);
    zoomMenu->addSeparator();
    addZoomAction(QStringLiteral("contextFitToWindowAction"),
                  QCoreApplication::translate("MainWindow", "Fit to window"),
                  ketupaview::ViewerCommand::FitToWindow, false);
    addZoomAction(QStringLiteral("contextFitToWidthAction"),
                  QCoreApplication::translate("MainWindow", "Fit to width"),
                  ketupaview::ViewerCommand::FitToWidth, false);
    addZoomAction(QStringLiteral("contextActualSizeAction"),
                  QCoreApplication::translate("MainWindow", "Actual size"),
                  ketupaview::ViewerCommand::ActualSize, false);

    QMenu *rotateMenu = menu.addMenu(QCoreApplication::translate("MainWindow", "Rotate"));
    removeDarkContextMenuShadow(rotateMenu, appearanceMode_);
    rotateMenu->setStyleSheet(ketupaview::ui::contextMenuStyleSheet(appearanceMode_));
    const auto addRotateAction = [this, rotateMenu](const QString &text,
                                                    ketupaview::ViewerCommand command) {
        QAction *action = rotateMenu->addAction(text);
        connect(action, &QAction::triggered, this,
                [this, command] {
                    callbacks_.dispatchCommand(command, QStringLiteral("unknown"));
                });
    };
    addRotateAction(QCoreApplication::translate("MainWindow", "Rotate clockwise"),
                    ketupaview::ViewerCommand::RotateClockwise);
    addRotateAction(QCoreApplication::translate("MainWindow", "Rotate counter-clockwise"),
                    ketupaview::ViewerCommand::RotateCounterClockwise);
    rotateMenu->addSeparator();
    addRotateAction(QCoreApplication::translate("MainWindow", "Flip horizontally"),
                    ketupaview::ViewerCommand::FlipHorizontal);
    addRotateAction(QCoreApplication::translate("MainWindow", "Flip vertically"),
                    ketupaview::ViewerCommand::FlipVertical);

    menu.addSeparator();
    auto *containingFolder = menu.addAction(
        QCoreApplication::translate("MainWindow", "Open containing folder"));
    containingFolder->setObjectName(QStringLiteral("contextContainingFolderAction"));
    containingFolder->setEnabled(!state.currentPath.isEmpty());
    connect(containingFolder, &QAction::triggered, this, [state] {
        if (!state.currentPath.isEmpty()) {
            QDesktopServices::openUrl(
                QUrl::fromLocalFile(QFileInfo(state.currentPath).absolutePath()));
        }
    });
    auto *showInFolder = menu.addAction(QCoreApplication::translate("MainWindow", "Show in folder"));
    showInFolder->setObjectName(QStringLiteral("contextShowInFolderAction"));
    showInFolder->setEnabled(!state.currentPath.isEmpty());
    showInFolder->setToolTip(
        QCoreApplication::translate(
            "MainWindow", "Open the containing folder and select the current file or archive."));
    connect(showInFolder, &QAction::triggered, this, [this, state] {
        ketupaview::platform::showInFolder(state.currentPath, this);
    });
    menu.addSeparator();
    auto *deleteCurrentFile = menu.addAction(
        QCoreApplication::translate("MainWindow", "Delete current file…"));
    deleteCurrentFile->setObjectName(QStringLiteral("contextDeleteCurrentFileAction"));
    deleteCurrentFile->setEnabled(state.hasImage && !state.currentPath.isEmpty());
    connect(deleteCurrentFile, &QAction::triggered, this, [this] {
        callbacks_.dispatchCommand(ketupaview::ViewerCommand::DeleteCurrentFile,
                                   QStringLiteral("context_menu"));
    });
    menu.addSeparator();
    auto *copyImage = menu.addAction(
        QCoreApplication::translate("MainWindow", "Copy image to clipboard"));
    copyImage->setObjectName(QStringLiteral("contextCopyImageAction"));
    copyImage->setEnabled(state.hasImage);
    connect(copyImage, &QAction::triggered, this, [imageCanvas, state] {
        if (state.hasImage && imageCanvas != nullptr) {
            QApplication::clipboard()->setImage(imageCanvas->currentImage());
        }
    });
    menu.addSeparator();
    auto *exitAction = menu.addAction(QCoreApplication::translate("MainWindow", "Exit"));
    exitAction->setObjectName(QStringLiteral("contextExitAction"));
    connect(exitAction, &QAction::triggered, window_, &QWidget::close);
    menu.exec(globalPosition);
}
