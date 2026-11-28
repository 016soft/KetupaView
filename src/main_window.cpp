#include "main_window.h"

#include <ketupaview/core/application_log.h>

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
#include "navigation/slideshow_controller.h"
#include "video/video_playback_controller.h"
#include "video/video_formats.h"
#include "thumbnails/thumbnail_overview.h"
#include "ui/application_theme.h"
#include "platform/new_instance_launcher.h"
#include "window/open_source_dialogs.h"
#include "window/viewer_actions.h"
#include "update/update_controller.h"
#include "window/viewer_command_trace.h"
#include "window/viewer_dialogs.h"
#include "window/viewer_text.h"
#include "window/media_control_panel.h"
#include "theme/theme_file.h"
#include "theme/theme_store.h"
#include "window/loading_indicator.h"
#include "window/toast_notification.h"
#include "window/window_chrome.h"
#include "window/window_status_display.h"
#include "window/source_session.h"
#if defined(Q_OS_WIN)
#include "window/windows_snap_controller.h"
#endif

#include <ketupaview/archive/archive_backend.h>
#include <ketupaview/archive/archive_password_session.h>
#include <ketupaview/archive/archive_format.h>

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
            requestImage(source, resetSequence, operationId);
        },
        [this](const QString &message, int timeout) { statusBar()->showMessage(message, timeout); },
        this);
    navigationController_->setBoundaryReachedCallback([this](bool lastImage) {
        toastNotification_->showToast(lastImage ? tr("Last image") : tr("First image"));
    });
    statusDisplay_ = new WindowStatusDisplay(this, canvas_, windowChrome_->menuBar());
    compactImageCounter_ = statusDisplay_->compactCounter();
    MediaControlPanel::Callbacks mediaCallbacks;
    mediaCallbacks.openImage = [this] {
        dispatchCommand(ketupaview::ViewerCommand::OpenImage, std::nullopt,
                        QStringLiteral("media_controls"));
    };
    mediaCallbacks.openFolder = [this] {
        dispatchCommand(ketupaview::ViewerCommand::OpenFolder, std::nullopt,
                        QStringLiteral("media_controls"));
    };
    mediaCallbacks.navigatePage = [this](bool forward) {
        dispatchCommand(forward ? ketupaview::ViewerCommand::NextPage
                                : ketupaview::ViewerCommand::PreviousPage,
                        std::nullopt, QStringLiteral("media_controls"));
    };
    mediaCallbacks.rotate = [this](bool clockwise) {
        dispatchCommand(clockwise ? ketupaview::ViewerCommand::RotateClockwise
                                  : ketupaview::ViewerCommand::RotateCounterClockwise,
                        std::nullopt, QStringLiteral("media_controls"));
    };
    mediaCallbacks.zoom = [this](bool zoomIn) {
        dispatchCommand(zoomIn ? ketupaview::ViewerCommand::ZoomIn
                               : ketupaview::ViewerCommand::ZoomOut,
                        std::nullopt, QStringLiteral("media_controls"));
    };
    mediaCallbacks.seek = [this](std::size_t index) {
        const quint64 operationId = ketupaview::ui::NavigationTraceSession::beginCommand(
            QStringLiteral("seek_page"), QStringLiteral("media_controls"));
        (void)navigationController_->navigateToIndex(index, operationId);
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
    actionCallbacks.dispatchCommand =
        [this](ketupaview::ViewerCommand command, const QString &input) {
            dispatchCommand(command, std::nullopt, input);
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
        navigateToBoundary(lastImage, 0, QStringLiteral("context_menu"));
    };
    actionCallbacks.navigateCollection = [this](bool forward) {
        navigateCollection(forward, 0, QStringLiteral("context_menu"));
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
    slideshowCallbacks.navigateToIndex =
        [this](std::size_t index) { navigateSlideshowToIndex(index); };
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
    windowChrome_->connectMenuAutoHideSignals();
    canvas_->setCommandDispatcher(
        [this](ketupaview::ViewerCommand command, std::optional<QPointF> position) {
            dispatchCommand(command, position, QStringLiteral("mouse"));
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
        if (sourceSession_->currentImageError().isEmpty()) {
            if (!canvas_->hasImage()) {
                const bool loading = imageLoadingController_->currentImageRequestPending();
                canvas_->setPlaceholderMessage(loading ? tr("Loading…")
                                                       : tr("Open an image to begin"));
                statusBar()->showMessage(loading ? tr("Loading…")
                                                 : tr("Open an image to begin"));
            }
        } else {
            updateImageErrorMessage();
            statusBar()->showMessage(tr("Could not open image: %1").arg(sourceSession_->currentImageError()));
        }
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

void MainWindow::navigateToBoundary(bool lastImage, quint64 operationId,
                                    const QString &input)
{
    if (operationId == 0) {
        operationId = ketupaview::ui::NavigationTraceSession::beginCommand(
            lastImage ? QStringLiteral("last_page") : QStringLiteral("first_page"), input);
    }
    const bool hasNavigationTarget = navigationController_->sequence().hasCurrent() ||
                                     navigationController_->pageListingPending();
    const ketupaview::NavigationBoundary boundary = sourceSession_->currentEntryPath().isEmpty()
                                                       ? preferences_.folderPageBoundary
                                                       : preferences_.archivePageBoundary;
    navigationController_->navigateToBoundary(lastImage, operationId);
    if (hasNavigationTarget && !navigationController_->navigationBusy() &&
        boundary == ketupaview::NavigationBoundary::Stop) {
        toastNotification_->showToast(lastImage ? tr("Last image") : tr("First image"));
    }
}

void MainWindow::navigate(bool forward, quint64 operationId)
{
    const ketupaview::NavigationBoundary boundary = sourceSession_->currentEntryPath().isEmpty()
                                                       ? preferences_.folderPageBoundary
                                                       : preferences_.archivePageBoundary;
    navigationController_->navigatePage(forward, boundary, operationId);
}

void MainWindow::deleteCurrentFile(quint64 operationId)
{
    sourceSession_->deleteCurrentFile(operationId);
}

void MainWindow::closeCurrentSource()
{
    sourceSession_->closeCurrentSource();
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

void MainWindow::navigateCollection(bool forward, quint64 operationId, const QString &input)
{
    if (slideshowController_ != nullptr) {
        slideshowController_->stop();
    }
    if (operationId == 0) {
        operationId = ketupaview::ui::NavigationTraceSession::beginCommand(
            forward ? QStringLiteral("next_collection")
                    : QStringLiteral("previous_collection"), input);
    }
    if (operationId == 0) {
        operationId = ketupaview::ui::NavigationPerformance::beginOperation();
    }
    if (!navigationController_->navigationBusy()) {
        sourceSession_->notifyWhenCollectionOpens(operationId);
    }
    navigationController_->setRememberCollectionPosition(
        preferences_.rememberCollectionPosition);
    navigationController_->navigateCollection(
        forward, preferences_.rememberCollectionPosition, operationId);
}

void MainWindow::navigateSlideshowToIndex(std::size_t index)
{
    const quint64 operationId = ketupaview::ui::NavigationTraceSession::beginCommand(
        QStringLiteral("slideshow_next"), QStringLiteral("slideshow"));
    (void)navigationController_->navigateToIndex(index, operationId);
}

void MainWindow::dispatchCommand(ketupaview::ViewerCommand command,
                                 std::optional<QPointF> pointerPosition,
                                 const QString &input)
{
    const bool openDialog = ketupaview::ui::viewerCommandTracesAfterDialog(command);
    const auto operationId = openDialog
                                 ? 0
                                 : ketupaview::ui::NavigationTraceSession::beginCommand(
                                       ketupaview::ui::viewerCommandTraceName(command), input);
    // View commands need no video special case: the canvas draws video frames.
    switch (command) {
    case ketupaview::ViewerCommand::OpenImage:
    case ketupaview::ViewerCommand::OpenFolder: {
        const QString startDirectory =
            ketupaview::ui::openDialogStartDirectory(sourceSession_->currentPath(), sourceSession_->lastDirectory());
        const QString path = command == ketupaview::ViewerCommand::OpenImage
            ? ketupaview::ui::askForImageFile(this, startDirectory, supportedNameFilters(), preferences_.filePicker)
            : ketupaview::ui::askForImageFolder(this, startDirectory, preferences_.filePicker);
        const auto openOperation = ketupaview::ui::NavigationTraceSession::beginCommand(
            ketupaview::ui::viewerCommandTraceName(command), input);
        if (!path.isEmpty()) {
            openImage(path, openOperation, input);
        } else {
            ketupaview::ui::NavigationTraceSession::completeOperation(
                openOperation, ketupaview::ui::TraceOutcome::Cancelled);
        }
        break;
    }
    case ketupaview::ViewerCommand::OpenAsNewInstance:
        openAsNewInstance();
        break;
    case ketupaview::ViewerCommand::CloseCurrentSource:
        closeCurrentSource();
        break;
    case ketupaview::ViewerCommand::OpenPreferences: {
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
        break;
    }
    case ketupaview::ViewerCommand::DeleteCurrentFile:
        deleteCurrentFile(operationId);
        break;
    case ketupaview::ViewerCommand::PreviousPage: navigate(false, operationId); break;
    case ketupaview::ViewerCommand::NextPage: navigate(true, operationId); break;
    case ketupaview::ViewerCommand::PreviousCollection:
        navigateCollection(false, operationId, input);
        break;
    case ketupaview::ViewerCommand::NextCollection:
        navigateCollection(true, operationId, input);
        break;
    case ketupaview::ViewerCommand::ShowThumbnails: thumbnails_->show(); break;
    case ketupaview::ViewerCommand::FitToWindow: canvas_->fitToWindow(); updateStatus(); break;
    case ketupaview::ViewerCommand::FitToWidth: canvas_->fitToWidth(); updateStatus(); break;
    case ketupaview::ViewerCommand::ActualSize: canvas_->showActualSize(); updateStatus(); break;
    case ketupaview::ViewerCommand::ZoomIn:
        if (pointerPosition) {
            canvas_->zoomAt(*pointerPosition, 1.2);
        } else {
            canvas_->zoomIn();
        }
        updateStatus();
        break;
    case ketupaview::ViewerCommand::ZoomOut:
        if (pointerPosition) {
            canvas_->zoomAt(*pointerPosition, 1.0 / 1.2);
        } else {
            canvas_->zoomOut();
        }
        updateStatus();
        break;
    case ketupaview::ViewerCommand::RotateClockwise: canvas_->rotateBy(90); updateStatus(); break;
    case ketupaview::ViewerCommand::RotateCounterClockwise: canvas_->rotateBy(-90); updateStatus(); break;
    case ketupaview::ViewerCommand::FlipHorizontal: canvas_->flipHorizontal(); break;
    case ketupaview::ViewerCommand::FlipVertical: canvas_->flipVertical(); break;
    case ketupaview::ViewerCommand::ToggleFullscreen:
        isFullScreen() ? showNormal() : showFullScreen();
        windowChrome_->handleWindowStateChange();
        break;
    case ketupaview::ViewerCommand::ExitFullscreen:
        if (preferences_.escapeBehavior == ketupaview::EscapeBehavior::CloseWindow) {
            close();
        } else if (preferences_.escapeBehavior == ketupaview::EscapeBehavior::ExitFullscreen &&
            isFullScreen()) {
            showNormal();
            windowChrome_->handleWindowStateChange();
        }
        break;
    }
    if (!ketupaview::ui::viewerCommandCompletesOwnTrace(command)) {
        ketupaview::ui::NavigationTraceSession::completeOperation(
            operationId, ketupaview::ui::TraceOutcome::Success);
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
        ketupaview::ui::themeColors(preferences_.appearanceMode);
#if defined(Q_OS_WIN)
    QGuiApplication::styleHints()->setColorScheme(
        preferences_.appearanceMode == ketupaview::AppearanceMode::Light
            ? Qt::ColorScheme::Light
            : Qt::ColorScheme::Dark);
#endif
    qApp->setPalette(colors.applicationPalette());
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

void MainWindow::requestImage(const ketupaview::ImageReference &source, bool resetSequence,
                              quint64 operationId)
{
    sourceSession_->requestImage(source, resetSequence, operationId);
}

void MainWindow::updateLoadingIndicator()
{
    ketupaview::ui::LoadingActivityKind kind =
        imageLoadingController_->loadingActivity().kind();
    // A page load in progress wins; otherwise a starting video keeps it busy.
    if (kind == ketupaview::ui::LoadingActivityKind::None && sourceSession_->videoStarting()) {
        kind = ketupaview::ui::LoadingActivityKind::Video;
    }
    if (kind == ketupaview::ui::LoadingActivityKind::None) {
        loadingIndicator_->setIdle();
        return;
    }
    const QString detail = kind == ketupaview::ui::LoadingActivityKind::Image ||
                                   kind == ketupaview::ui::LoadingActivityKind::VideoExtraction
                               ? sourceSession_->loadingImageName()
                               : (kind == ketupaview::ui::LoadingActivityKind::Video
                                      ? sourceSession_->startingVideoName()
                                      : QString());
    loadingIndicator_->setBusy(ketupaview::ui::loadingActivityTitle(kind), detail);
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
