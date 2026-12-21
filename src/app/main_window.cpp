#include "main_window.h"

#include "core/application_log.h"

#include "image/image_canvas.h"
#include "i18n/application_language_manager.h"
#include "image/image_decoder.h"
#include "image/image_drop_controller.h"
#include "image/image_loading_controller.h"
#include "performance/navigation_performance.h"
#include "performance/navigation_trace_session.h"
#include "performance/performance_diagnostics.h"
#include "image/image_source_catalog.h"
#include "navigation/image_navigation_controller.h"
#include "navigation/navigation_commands.h"
#include "navigation/slideshow_controller.h"
#include "video/video_playback_controller.h"
#include "video/video_formats.h"
#include "thumbnails/thumbnail_overview.h"
#include "theme/application_theme.h"
#include "platform/new_instance_launcher.h"
#include "dialogs/open_source_dialogs.h"
#include "commands/viewer_actions.h"
#include "update/update_controller.h"
#include "commands/viewer_command_dispatcher.h"
#include "dialogs/viewer_dialogs.h"
#include "window/viewer_text.h"
#include "media_controls/media_control_panel.h"
#include "theme/theme_file.h"
#include "theme/theme_store.h"
#include "overlays/loading_indicator.h"
#include "overlays/toast_notification.h"
#include "window/window_chrome.h"
#include "window/window_status_display.h"
#include "navigation/source_session.h"
#if defined(Q_OS_WIN)
#include "window/windows_snap_controller.h"
#endif

#include "archive/archive_backend.h"
#include "archive/archive_password_session.h"
#include "archive/archive_format.h"

#include <QApplication>
#include <QColor>
#include <QCloseEvent>
#include <QContextMenuEvent>
#include <QCursor>
#include <QDeadlineTimer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QImage>
#include <QMouseEvent>
#include <QMessageBox>
#include <QPointer>
#include <QResizeEvent>
#include <QShowEvent>
#include <QStatusBar>
#include <QStyleHints>
#include <QWidget>

#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

using ketupaview::ui::folderImages;
using ketupaview::ui::imageFormatFromSource;
using ketupaview::ui::imageFormatName;
using ketupaview::ui::imageSourceDisplayName;
using ketupaview::ui::isAniSource;
using ketupaview::ui::isWebPSource;
using ketupaview::ui::toUtf8Path;
using ketupaview::ui::fromUtf8Path;

MainWindow::MainWindow(QWidget *parent, QString settingsFilePath,
                       ketupaview::i18n::ApplicationLanguageManager *languageManager)
    : QMainWindow(parent)
    , canvas_(new ImageCanvas(this))
    , settingsStore_(std::move(settingsFilePath))
    , languageManager_(languageManager)
{
    // Keep the native window handle stable while auto-hide chrome changes.
    setWindowFlag(Qt::FramelessWindowHint, true);
    setWindowTitle(tr("KetupaView"));
    setWindowIcon(QIcon(QStringLiteral(":/icons/ketupaview.png")));
    resize(1000, 700);
    setMouseTracking(true);
    canvas_->setMouseTracking(true);
    canvas_->installEventFilter(this);
    // Runs whenever the window bars change visibility or placement.
    windowChrome_ = new WindowChrome(this, canvas_, statusBar(), [this] {
        updateCompactImageCounter();
        updateMediaControlInsets();
    });
    toastNotification_ = new ToastNotification(canvas_);
    loadingIndicator_ = new LoadingIndicator(canvas_, toastNotification_);
#if defined(Q_OS_WIN)
    windowsSnapController_ = new WindowsSnapController(this, this);
#endif
    imageDropController_ = new ketupaview::ui::ImageDropController(
        this, canvas_, windowChrome_->centralContainer(),
        [this](const QString &path) { openImage(path, 0, QStringLiteral("mouse")); }, this);
    imageLoadingController_ = new ketupaview::ui::ImageLoadingController(this);
    imageLoadingController_->loadingActivity().setChangedCallback(
        [this, indicator = QPointer<LoadingIndicator>(loadingIndicator_)](
            ketupaview::ui::LoadingActivityKind) {
            // The canvas, and the indicator with it, is destroyed first.
            if (indicator) {
                updateLoadingIndicator();
            }
        });
    navigationController_ = new ketupaview::ui::ImageNavigationController(
        imageLoadingController_,
        [this](const ketupaview::ImageReference &source, bool resetSequence,
               ketupaview::ui::NavigationOperationId operationId) {
            sourceSession_->requestImage(source, resetSequence, operationId);
        },
        [this](const QString &message, int timeout) { statusBar()->showMessage(message, timeout); },
        this);
    statusDisplay_ = new WindowStatusDisplay(this, canvas_, windowChrome_->menuBar());
    compactImageCounter_ = statusDisplay_->compactCounter();
    using ketupaview::ViewerCommand;
    const auto mediaCommand = [this](ViewerCommand command) {
        commands_->dispatch(command, std::nullopt, QStringLiteral("media_controls"));
    };
    MediaControlPanel::Callbacks mediaCallbacks;
    mediaCallbacks.openImage = [mediaCommand] { mediaCommand(ViewerCommand::OpenImage); };
    mediaCallbacks.openFolder = [mediaCommand] { mediaCommand(ViewerCommand::OpenFolder); };
    mediaCallbacks.navigatePage = [mediaCommand](bool forward) {
        mediaCommand(forward ? ViewerCommand::NextPage : ViewerCommand::PreviousPage);
    };
    mediaCallbacks.rotate = [mediaCommand](bool clockwise) {
        mediaCommand(clockwise ? ViewerCommand::RotateClockwise
                               : ViewerCommand::RotateCounterClockwise);
    };
    mediaCallbacks.zoom = [mediaCommand](bool zoomIn) {
        mediaCommand(zoomIn ? ViewerCommand::ZoomIn : ViewerCommand::ZoomOut);
    };
    mediaCallbacks.seek = [this](std::size_t index) {
        navigationCommands_->navigateToIndex(index, QStringLiteral("seek_page"),
                                             QStringLiteral("media_controls"));
    };
    mediaCallbacks.video.togglePause = [this] { videoPlayback_->togglePause(); };
    mediaCallbacks.video.seek = [this](double seconds, bool exact) {
        videoPlayback_->seek(seconds, exact);
    };
    mediaCallbacks.video.setVolume = [this](int percent) { videoPlayback_->setVolume(percent); };
    mediaCallbacks.video.toggleMute = [this] { videoPlayback_->toggleMute(); };
    mediaControlPanel_ = new MediaControlPanel(canvas_, std::move(mediaCallbacks));
    themes_ = new ThemeStore(ketupaview::ui::themes::themeFilePath(settingsStore_.filePath()), this);
    // Saving theme.ini restyles the window right away.
    connect(themes_, &ThemeStore::changed, this, &MainWindow::applyTheme);
    ketupaview::ui::VideoPlaybackController::Callbacks videoCallbacks;
    videoCallbacks.reportError = [this](const QString &message) {
        statusBar()->showMessage(tr("Could not play video: %1").arg(message), 8000);
        toastNotification_->showToast(tr("Could not play video"));
        // The status bar may be hidden and the toast is brief: keep the full
        // explanation (for example which system library to install) in the
        // view until the user moves to another page.
        canvas_->setWarningOverlayMessage(tr("This video cannot be played.\n\n%1").arg(message));
        sourceSession_->setVideoStarting(false);
    };
    videoCallbacks.playingChanged = [this](bool playing) {
        mediaControlPanel_->setVideoMode(playing);
        // A video page without a frame (still starting, or it failed) has no
        // size to show; never report its 1x1 placeholder image.
        statusDisplay_->setVideoSize(
            playing ? std::optional(videoPlayback_->videoSize())
                    : (canvas_->awaitingVideoFrame() ? std::optional(QSize()) : std::nullopt));
        mediaControlPanel_->applyPreferences(preferences_);
        updateStatus();
    };
    videoCallbacks.videoSizeChanged = [this](const QSize &size) {
        if (videoPlayback_->isPlaying()) {
            statusDisplay_->setVideoSize(size);
            updateStatus();
            updateExifInformationOverlay();
        }
    };
    videoCallbacks.playbackStateChanged = [this](const ketupaview::ui::VideoPlaybackState &state) {
        mediaControlPanel_->updateVideoState(state);
    };
    videoCallbacks.presentVideoFrame = [this](const QImage &frame) {
        canvas_->setVideoFrame(frame);
        sourceSession_->setVideoStarting(false);
    };
    videoCallbacks.videoFramesEnded = [this] {
        canvas_->stopVideoFrames();
        sourceSession_->setVideoStarting(false);
    };
    videoPlayback_ = new ketupaview::ui::VideoPlaybackController(
        this, std::move(videoCallbacks), this);
    // A click on a playing video toggles pause (see ImageCanvas::setVideoClickHandler).
    canvas_->setVideoClickHandler([this] { videoPlayback_->togglePause(); });
    navigationController_->setSequenceChangedCallback([this] { updateStatus(); });
    statusBar()->setSizeGripEnabled(false);
    statusBar()->setMouseTracking(true);
    for (QWidget *child : statusBar()->findChildren<QWidget *>()) {
        child->setMouseTracking(true);
    }
    qApp->installEventFilter(this);
    auto startup = settingsStore_.loadStartupState();
    if (!startup.geometry.isEmpty()) {
        restoreGeometry(startup.geometry);
    }
    thumbnails_ = new ketupaview::ui::ThumbnailOverview(this, *navigationController_);
    thumbnails_->setCacheLocation(settingsStore_.filePath(), startup.positionStoreKey);
    navigationController_->setPositionStoreDirectory(std::move(startup.positionStoreDirectory),
                                                     std::move(startup.positionStoreKey));
    preferences_ = std::move(startup.preferences);
    QString startupLastDirectory = std::move(startup.lastDirectory);
    ViewerActions::Callbacks actionCallbacks;
    actionCallbacks.dispatchCommand = [this](ViewerCommand command, const QString &input) {
        commands_->dispatch(command, std::nullopt, input);
    };
    actionCallbacks.alwaysShowMenuBarChanged = [this](bool alwaysShow) {
        preferences_.alwaysShowMenuBar = alwaysShow;
        savePreferences();
        windowChrome_->applyPreferences(preferences_);
    };
    actionCallbacks.showExifInformationChanged = [this](bool enabled) {
        preferences_.showExifInformation = enabled;
        savePreferences();
        updateExifInformationOverlay();
    };
    actionCallbacks.navigateToBoundary = [this](bool lastImage) {
        navigationCommands_->navigateToBoundary(lastImage, 0, QStringLiteral("context_menu"));
    };
    actionCallbacks.navigateCollection = [this](bool forward) {
        navigationCommands_->navigateCollection(forward, 0, QStringLiteral("context_menu"));
    };
    actionCallbacks.slideshowIntervalSelected = [this](int seconds) {
        if (seconds == 0) {
            slideshowController_->stop();
            return;
        }
        if (!slideshowController_->start(seconds)) {
            viewerActions_->setSlideshowInterval(0);
            statusBar()->showMessage(tr("Open an image to start a slideshow."), 4000);
        }
    };
    actionCallbacks.slideshowRepeatChanged = [this](bool repeat) {
        preferences_.slideshowRepeat = repeat;
        slideshowController_->setRepeat(repeat);
        savePreferences();
    };
    actionCallbacks.slideshowRandomChanged = [this](bool random) {
        preferences_.slideshowRandom = random;
        slideshowController_->setRandom(random);
        savePreferences();
    };
    updateController_ = new ketupaview::update::UpdateController(
        this, settingsStore_.filePath(), ketupaview::update::detectInstalledPackage(),
        {[this](const QString &message) { toastNotification_->showToast(message); },
         [this] { close(); QCoreApplication::quit(); }}, this);
    actionCallbacks.checkForUpdates = [this] { updateController_->checkInteractively(); };
    viewerActions_ = new ViewerActions(this, windowChrome_->menuBar(),
                                       std::move(actionCallbacks));
    viewerActions_->create(preferences_);
    ketupaview::ui::SlideshowController::Callbacks slideshowCallbacks;
    slideshowCallbacks.sequenceState = [this] {
        const ketupaview::ImageSequence &sequence = navigationController_->sequence();
        return ketupaview::ui::SlideshowController::SequenceState{
            sequence.hasCurrent(), sequence.count(), sequence.currentIndex()};
    };
    slideshowCallbacks.canAdvance = [this] {
        return !navigationController_->pageListingPending() &&
               !navigationController_->navigationBusy() &&
               !imageLoadingController_->currentImageRequestPending();
    };
    slideshowCallbacks.navigateToIndex = [this](std::size_t index) {
        navigationCommands_->navigateToIndex(index, QStringLiteral("slideshow_next"),
                                             QStringLiteral("slideshow"));
    };
    slideshowCallbacks.finished = [this] {
        statusBar()->showMessage(tr("Slideshow finished."), 3000);
    };
    slideshowCallbacks.intervalChanged =
        [this](int seconds) { viewerActions_->setSlideshowInterval(seconds); };
    slideshowController_ = new ketupaview::ui::SlideshowController(
        std::move(slideshowCallbacks), this);
    slideshowController_->setRepeat(preferences_.slideshowRepeat);
    slideshowController_->setRandom(preferences_.slideshowRandom);
    ketupaview::ui::SourceSessionCallbacks sessionCallbacks;
    sessionCallbacks.showStatus = [this](const QString &message, int timeout) {
        statusBar()->showMessage(message, timeout);
    };
    sessionCallbacks.showToast = [this](const QString &message) {
        toastNotification_->showToast(message);
    };
    sessionCallbacks.sourceChanged = [this] {
        updateWindowTitle();
        updateStatus();
    };
    sessionCallbacks.imageErrorChanged = [this] { updateImageErrorMessage(); };
    sessionCallbacks.pageStateChanged = [this] { updateCompactImageCounter(); };
    sessionCallbacks.loadingChanged = [this] { updateLoadingIndicator(); };
    sessionCallbacks.beforeImageRequest = [this] {
#if defined(Q_OS_WIN)
        if (isVisible()) {
            windowsSnapController_->applyWindowStyle();
        }
#endif
    };
    sessionCallbacks.promptForArchivePassword = [this](const QString &archivePath, bool retry) {
        return ketupaview::ui::promptForArchivePassword(this, archivePath, retry);
    };
    sessionCallbacks.confirmDeletion = [this](const QString &path, bool wholeArchive) {
        return ketupaview::ui::confirmCurrentFileDeletion(this, path, wholeArchive);
    };
    sessionCallbacks.deletionFailed = [this](const QString &path, const QString &error) {
        QMessageBox::warning(this, tr("Could not delete file"),
                             tr("Could not delete the file:\n\n%1\n\n%2").arg(path, error));
    };
    sourceSession_ = new ketupaview::ui::SourceSession(
        *imageLoadingController_, *navigationController_, *canvas_, *videoPlayback_,
        *slideshowController_, preferences_, std::move(sessionCallbacks), this);
    sourceSession_->setLastDirectory(std::move(startupLastDirectory));
    ketupaview::ui::NavigationCommands::Callbacks navigationCallbacks;
    navigationCallbacks.showingArchive = [this] {
        return !sourceSession_->currentEntryPath().isEmpty();
    };
    navigationCallbacks.showToast = [this](const QString &message) {
        toastNotification_->showToast(message);
    };
    navigationCallbacks.stopSlideshow = [this] { slideshowController_->stop(); };
    navigationCallbacks.collectionOpening = [this](quint64 operationId) {
        sourceSession_->notifyWhenCollectionOpens(operationId);
    };
    navigationCommands_ = new ketupaview::ui::NavigationCommands(
        *navigationController_, preferences_, std::move(navigationCallbacks), this);
    ketupaview::ui::ViewerCommandDispatcher::Actions commandActions;
    commandActions.askForSource = [this](ViewerCommand command) {
        const QString startDirectory = ketupaview::ui::openDialogStartDirectory(
            sourceSession_->currentPath(), sourceSession_->lastDirectory());
        return command == ViewerCommand::OpenImage
                   ? ketupaview::ui::askForImageFile(this, startDirectory,
                                                     supportedNameFilters(),
                                                     preferences_.filePicker)
                   : ketupaview::ui::askForImageFolder(this, startDirectory,
                                                       preferences_.filePicker);
    };
    commandActions.openSource = [this](const QString &path, quint64 operationId,
                                       const QString &input) {
        openImage(path, operationId, input);
    };
    commandActions.openAsNewInstance = [this] { openAsNewInstance(); };
    commandActions.closeCurrentSource = [this] { sourceSession_->closeCurrentSource(); };
    commandActions.editPreferences = [this] { editPreferences(); };
    commandActions.deleteCurrentFile = [this](quint64 operationId) {
        sourceSession_->deleteCurrentFile(operationId);
    };
    commandActions.showThumbnails = [this] { thumbnails_->show(); };
    commandActions.viewChanged = [this] { updateStatus(); };
    commandActions.windowStateChanged = [this] { windowChrome_->handleWindowStateChange(); };
    commands_ = new ketupaview::ui::ViewerCommandDispatcher(
        *this, *canvas_, *navigationCommands_, preferences_, std::move(commandActions), this);
    windowChrome_->connectMenuAutoHideSignals();
    canvas_->setCommandDispatcher([this](ViewerCommand command, std::optional<QPointF> position) {
        commands_->dispatch(command, position, QStringLiteral("mouse"));
    });
    // Before applyPreferences() may start sampling; ~MainWindow() removes it.
    ketupaview::ui::PerformanceDiagnostics::setCacheUseProvider([this] {
        return ketupaview::ui::PerformanceDiagnostics::CacheUse{
            imageLoadingController_->cacheCostKiB(), canvas_->scaledImageCacheCostKiB()};
    });
    applyPreferences();
    updateTraceRunContext();
    statusBar()->showMessage(tr("Open an image to begin"));
}

void MainWindow::startUpdateChecks() { updateController_->startAfterLaunch(); }

MainWindow::~MainWindow() { ketupaview::ui::PerformanceDiagnostics::setCacheUseProvider({}); }

void MainWindow::updateCompactImageCounter()
{
    statusDisplay_->updateCompactCounter(preferences_, navigationController_->sequence());
    const ketupaview::ImageSequence &sequence = navigationController_->sequence();
    mediaControlPanel_->updateSequenceState(sequence.count(), sequence.currentIndex(),
                                            sequence.hasCurrent() && canvas_->hasImage());
}

void MainWindow::updateMediaControlInsets()
{
    if (mediaControlPanel_ != nullptr && windowChrome_ != nullptr) {
        mediaControlPanel_->setWindowBarInsets(windowChrome_->imageInformationTopInset(),
                                               windowChrome_->statusBarOverlayInset());
    }
}

void MainWindow::updateExifInformationOverlay()
{
    statusDisplay_->updateImageInformation(
        preferences_, navigationController_->sequence(), sourceSession_->currentPath(), sourceSession_->currentEntryPath(),
        sourceSession_->currentImageFormat(), windowChrome_->imageInformationTopInset());
}

void MainWindow::positionCompactImageCounter()
{
    statusDisplay_->positionCompactCounter(preferences_.compactCounterPosition);
}

void MainWindow::openImage(const QString &path, quint64 operationId, const QString &input,
                           std::optional<std::size_t> archiveIndex,
                           const QString &archiveEntryPath)
{
    sourceSession_->openImage(path, operationId, input, archiveIndex, archiveEntryPath);
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    settingsStore_.saveOnClose(saveGeometry(), sourceSession_->lastDirectory(),
                               preferences_.rememberLastDirectory);
    // Reading positions are written in the background; finish them now.
    (void)navigationController_->flushPositions(PositionFlushTimeoutMilliseconds);
    QMainWindow::closeEvent(event);
}

void MainWindow::showEvent(QShowEvent *event)
{
    QMainWindow::showEvent(event);
#if defined(Q_OS_WIN)
    windowsSnapController_->applyWindowStyle();
#endif
    windowChrome_->handleShow();
}

void MainWindow::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event);
    positionCompactImageCounter();
}

void MainWindow::changeEvent(QEvent *event)
{
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) {
        viewerActions_->retranslate();
        windowChrome_->retranslate();
        mediaControlPanel_->retranslate();
        toastNotification_->hide();
        updateLoadingIndicator();
        updateCanvasToolTip();
        statusBar()->clearMessage();
        sourceSession_->retranslate();
        updateWindowTitle();
        updateStatus();
    } else if (event->type() == QEvent::WindowStateChange) {
        windowChrome_->handleWindowStateChange();
    } else if (event->type() == QEvent::PaletteChange ||
               event->type() == QEvent::ApplicationPaletteChange ||
               event->type() == QEvent::StyleChange) {
        windowChrome_->handlePaletteChange();
    }
    if (event->type() == QEvent::ActivationChange ||
        event->type() == QEvent::WindowActivate ||
        event->type() == QEvent::WindowDeactivate) {
        windowChrome_->handleActivationChange();
    }
}

bool MainWindow::event(QEvent *event)
{
    const bool handled = QMainWindow::event(event);
    if (event->type() == QEvent::WindowActivate ||
        event->type() == QEvent::WindowDeactivate ||
        event->type() == QEvent::ActivationChange) {
        windowChrome_->handleWindowActivationEvent();
    }
    return handled;
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == canvas_ && event->type() == QEvent::Resize) {
        positionCompactImageCounter();
    }

    auto *widget = qobject_cast<QWidget *>(watched);
    if (mediaControlPanel_ != nullptr && widget != nullptr && widget->window() == this) {
        if (event->type() == QEvent::MouseMove) {
            const auto *mouseEvent = static_cast<QMouseEvent *>(event);
            mediaControlPanel_->updatePointerPosition(
                canvas_->mapFromGlobal(mouseEvent->globalPosition().toPoint()));
        } else if (event->type() == QEvent::Leave) {
            mediaControlPanel_->updatePointerPosition(
                canvas_->mapFromGlobal(QCursor::pos()));
        }
    }
    if (widget != nullptr && widget->window() == this &&
        event->type() == QEvent::ContextMenu) {
        auto *contextEvent = static_cast<QContextMenuEvent *>(event);
        const ViewerActions::ContextMenuState state{
            navigationController_->sequence().hasCurrent(),
            navigationController_->sequence().currentIndex(),
            navigationController_->sequence().count(),
            navigationController_->collectionCount(), sourceSession_->currentPath(), canvas_->hasImage()};
        viewerActions_->showContextMenu(contextEvent->globalPos(), state, canvas_);
        contextEvent->accept();
        return true;
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::openAsNewInstance()
{
    if (!canvas_->hasImage() || sourceSession_->currentPath().isEmpty()) {
        return;
    }

    if (!ketupaview::platform::launchNewInstance(sourceSession_->currentPath(), sourceSession_->currentEntryPath())) {
        statusBar()->showMessage(tr("Could not open a new KetupaView instance."), 5000);
    }
}

void MainWindow::editPreferences()
{
    RememberedPositionsAccess positions;
    positions.count = [this](std::function<void(int)> done) {
        navigationController_->countStoredPositions(std::move(done));
    };
    positions.clear = [this](std::function<void(int)> done) {
        navigationController_->clearStoredPositions(std::move(done));
    };
    if (auto accepted =
            ketupaview::ui::editPreferences(this, preferences_, languageManager_,
                                            themes_->filePath(),
                                            ketupaview::logFilePathForSettingsFile(
                                                settingsStore_.filePath()),
                                            std::move(positions),
                                            updateController_->automaticChecksAccess(), thumbnails_->cacheAccess())) {
        preferences_ = std::move(*accepted);
        savePreferences();
        // The theme file may have been edited from the dialog.
        (void)themes_->reload();
        applyPreferences();
        updateTraceRunContext();
    }
}

void MainWindow::applyPreferences()
{
    // Logging changes apply at once; no-op when main() installed no log.
    ketupaview::ApplicationLog::configure(preferences_.logging);
    ketupaview::ui::PerformanceDiagnostics::configure(preferences_.logging.performanceDiagnostics);
    Qt::WindowFlags flags = windowFlags();
    flags.setFlag(Qt::WindowStaysOnTopHint, preferences_.alwaysOnTop);
    if (flags != windowFlags()) {
        // setWindowFlags() hides the window, so read its state first.
        const bool wasVisible = isVisible();
        const bool wasFullScreen = isFullScreen();
        setWindowFlags(flags);
        if (wasVisible) {
            wasFullScreen ? showFullScreen() : show();
        }
    }

    const ketupaview::ui::ThemeColors colors =
        ketupaview::ui::applyApplicationAppearance(preferences_.appearanceMode);
    windowChrome_->applyPreferences(preferences_);
    const ketupaview::ImageCacheBudgets cacheBudgets = ketupaview::splitCacheBudget(preferences_);
    imageLoadingController_->setMaxArchiveImageEntryBytes(
        static_cast<std::int64_t>(preferences_.archiveImageEntryLimitMiB) * 1024LL * 1024LL);
    imageLoadingController_->setCacheMaximumCostKiB(cacheBudgets.decodedImagesKiB);
    imageLoadingController_->setPrefetchSettings(
        {preferences_.prefetchPagesAhead, preferences_.prefetchThreads,
         preferences_.prefetchMemoryPercent, preferences_.keepOnlyNearbyPages});
    navigationController_->setListingCacheMaximumCostKiB(cacheBudgets.collectionListingsKiB);
    canvas_->applyPreferences(preferences_, colors.surface);
    updateCanvasToolTip();

    viewerActions_->applyPreferences(preferences_);
    videoPlayback_->applyPreferences(preferences_);
    const quint64 formatsBefore = imageLoadingController_->pageFormats().revision;
    imageLoadingController_->setPageFormats(
        ketupaview::ui::pageFormatsFor(videoPlayback_->videoPagesEnabled()));
    if (formatsBefore != imageLoadingController_->pageFormats().revision) {
        // Video files stop or start being pages: list the current collection again.
        navigationController_->supportedFormatsChanged();
    }
    thumbnails_->applyPreferences(preferences_, static_cast<std::int64_t>(preferences_.archiveImageEntryLimitMiB) * 1024 * 1024, imageLoadingController_->pageFormats());
    if (slideshowController_ != nullptr) {
        slideshowController_->setRepeat(preferences_.slideshowRepeat);
        slideshowController_->setRandom(preferences_.slideshowRandom);
        viewerActions_->setSlideshowInterval(slideshowController_->intervalSeconds());
    }
    navigationController_->setCollectionBoundary(preferences_.collectionBoundary);
    navigationController_->setRememberCollectionPosition(
        preferences_.rememberCollectionPosition);
    navigationController_->setPositionLimit(preferences_.rememberedPositionLimit);
    mediaControlPanel_->applyPreferences(preferences_);
    toastNotification_->applyPreferences(preferences_);
    loadingIndicator_->applyPreferences(preferences_);
    applyTheme();
    updateWindowTitle();
    updateStatus();
}

void MainWindow::applyTheme()
{
    const ketupaview::ui::themes::ViewerTheme theme =
        themes_->catalog().theme(preferences_.theme);
    mediaControlPanel_->setTheme(theme.controls);
    toastNotification_->setTheme(theme.notifications);
    loadingIndicator_->setTheme(theme.notifications);
    statusDisplay_->setTheme(theme);
    updateCompactImageCounter();
}

void MainWindow::updateCanvasToolTip()
{
    canvas_->setToolTip(ketupaview::ui::canvasToolTip(preferences_));
}

void MainWindow::updateImageErrorMessage()
{
    canvas_->setWarningOverlayMessage(ketupaview::ui::imageOpenFailureMessage(
        sourceSession_->currentImageError(), sourceSession_->currentImageErrorIsSizeLimit()));
}

void MainWindow::savePreferences()
{
    settingsStore_.savePreferences(preferences_);
}

void MainWindow::updateTraceRunContext()
{
    ketupaview::ui::NavigationTraceSession::setRunContext(ketupaview::ui::traceRunContext(
        preferences_, imageLoadingController_->cacheCostKiB(),
        canvas_->scaledImageCacheCostKiB()));
}

void MainWindow::updateLoadingIndicator()
{
    const auto loading = sourceSession_->loading();
    if (loading.kind == ketupaview::ui::LoadingActivityKind::None) {
        loadingIndicator_->setIdle();
    } else {
        loadingIndicator_->setBusy(ketupaview::ui::loadingActivityTitle(loading.kind),
                                   loading.detail);
    }
}

bool MainWindow::waitForPendingLoads(int timeoutMilliseconds)
{
    return imageLoadingController_->waitForPendingLoads(timeoutMilliseconds);
}

bool MainWindow::shutdownBackgroundWork(int timeoutMilliseconds)
{
    QDeadlineTimer deadline(timeoutMilliseconds);
    const bool positionsWritten =
        navigationController_->flushPositions(static_cast<int>(deadline.remainingTime()));
    const bool thumbnailsStopped = thumbnails_->shutdown(static_cast<int>(deadline.remainingTime()));
    return imageLoadingController_->shutdown(static_cast<int>(deadline.remainingTime())) &&
           positionsWritten && thumbnailsStopped;
}

void MainWindow::updateWindowTitle()
{
    setWindowTitle(ketupaview::ui::viewerWindowTitle(sourceSession_->currentPath(), sourceSession_->currentEntryPath(),
                                                     preferences_.showImageInformation));
    windowChrome_->updateWindowTitle(windowTitle());
}

void MainWindow::updateStatus()
{
    statusDisplay_->update(preferences_, navigationController_->sequence(), sourceSession_->currentPath(),
                           sourceSession_->currentEntryPath(), sourceSession_->currentImageFormat(),
                           windowChrome_->imageInformationTopInset());
    const ketupaview::ImageSequence &sequence = navigationController_->sequence();
    mediaControlPanel_->updateSequenceState(sequence.count(), sequence.currentIndex(),
                                            sequence.hasCurrent() && canvas_->hasImage());
    thumbnails_->update();
}

QStringList MainWindow::supportedNameFilters() const
{
    const ketupaview::ui::PageFormats &formats = imageLoadingController_->pageFormats();
    return ketupaview::ui::imageOpenNameFilters(formats.extensions, formats.videoExtensions,
                                                ketupaview::archive::isAvailable());
}
