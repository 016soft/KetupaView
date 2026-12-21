#include "viewer_actions.h"

#include "dialogs/about_dialog.h"

#include <QAction>
#include <QActionGroup>
#include <QCoreApplication>
#include <QKeySequence>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QSignalBlocker>

#include <utility>

ViewerActions::ViewerActions(QMainWindow *window, QMenuBar *menuBar, Callbacks callbacks)
    : QObject(window)
    , window_(window)
    , menuBar_(menuBar)
    , callbacks_(std::move(callbacks))
{
    ketupaview::ui::ViewerContextMenu::Callbacks contextMenuCallbacks;
    contextMenuCallbacks.dispatchCommand = [this](ketupaview::ViewerCommand command,
                                                  const QString &input) {
        callbacks_.dispatchCommand(command, input);
    };
    contextMenuCallbacks.navigateToBoundary =
        [this](bool lastImage) { callbacks_.navigateToBoundary(lastImage); };
    contextMenuCallbacks.navigateCollection =
        [this](bool forward) { callbacks_.navigateCollection(forward); };
    contextMenuCallbacks.openNewInstanceShortcut =
        [this] { return openNewInstanceAction_->shortcut(); };
    contextMenuCallbacks.closeCurrentSourceShortcut =
        [this] { return closeCurrentSourceAction_->shortcut(); };
    contextMenu_ = new ketupaview::ui::ViewerContextMenu(
        window_, std::move(contextMenuCallbacks), this);
}

void ViewerActions::create(const ketupaview::ViewerPreferences &preferences)
{
    contextMenu_->setAppearanceMode(preferences.appearanceMode);
    createFileMenu();
    createSlideshowMenu(preferences);
    createNavigationMenu();
    createViewMenu(preferences);
    createHelpMenu();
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
    setMenuTitle("helpMenu", "&Help");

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
    setActionText("showThumbnailsAction", "Thumbnails…");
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
    setActionText("checkForUpdatesAction", "Check for updates");
    setActionText("aboutAction", "About KetupaView");
    if (showExifInformationAction_ != nullptr) {
        showExifInformationAction_->setToolTip(QCoreApplication::translate(
            "MainWindow",
            "Show the image filename, file size, modification date, and image type."));
    }
    if (alwaysShowMenuBarAction_ != nullptr) {
        alwaysShowMenuBarAction_->setToolTip(QCoreApplication::translate(
            "MainWindow",
            "When unchecked, move the pointer over the top title/menu area to reveal the menu bar and any "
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

void ViewerActions::createFileMenu()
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
    navigationMenu->addSeparator();
    auto *thumbnailsAction =
        navigationMenu->addAction(QCoreApplication::translate("MainWindow", "Thumbnails…"));
    thumbnailsAction->setObjectName(QStringLiteral("showThumbnailsAction"));
    thumbnailsAction->setShortcut(QKeySequence(Qt::Key_T));
    bindCommand(thumbnailsAction, ketupaview::ViewerCommand::ShowThumbnails);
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
            "MainWindow", "When unchecked, move the pointer over the top title/menu area to reveal the menu bar and any "
                           "auto-hidden title or status bars."));
    connect(alwaysShowMenuBarAction_, &QAction::toggled, this, [this](bool alwaysShow) {
        callbacks_.alwaysShowMenuBarChanged(alwaysShow);
    });
}

void ViewerActions::createHelpMenu()
{
    QMenu *helpMenu = menuBar_->addMenu(QCoreApplication::translate("MainWindow", "&Help"));
    helpMenu->setObjectName(QStringLiteral("helpMenu"));

    QAction *checkForUpdatesAction =
        helpMenu->addAction(QCoreApplication::translate("MainWindow", "Check for updates"));
    checkForUpdatesAction->setObjectName(QStringLiteral("checkForUpdatesAction"));
    connect(checkForUpdatesAction, &QAction::triggered, this, [this] {
        if (callbacks_.checkForUpdates) {
            callbacks_.checkForUpdates();
        }
    });

    QAction *aboutAction =
        helpMenu->addAction(QCoreApplication::translate("MainWindow", "About KetupaView"));
    aboutAction->setObjectName(QStringLiteral("aboutAction"));
    connect(aboutAction, &QAction::triggered, this,
            [this] { ketupaview::ui::showAboutDialog(window_); });
}

void ViewerActions::applyPreferences(const ketupaview::ViewerPreferences &preferences)
{
    contextMenu_->setAppearanceMode(preferences.appearanceMode);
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
    contextMenu_->show(globalPosition, state, imageCanvas);
}
