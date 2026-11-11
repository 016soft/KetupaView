#include "main_window.h"

#include <ketupaview/core/application_log.h>

#include "image/image_canvas.h"
#include "i18n/application_language_manager.h"
#include "image/image_decoder.h"
#include "image/image_drop_controller.h"
#include "image/image_loading_controller.h"
#include "performance/navigation_performance.h"
#include "performance/navigation_trace_session.h"
#include "image/image_source_catalog.h"
#include "navigation/image_navigation_controller.h"
#include "navigation/slideshow_controller.h"
#include "video/video_playback_controller.h"
#include "video/video_formats.h"
#include "ui/application_theme.h"
#include "platform/new_instance_launcher.h"
#include "window/open_source_dialogs.h"
#include "window/viewer_actions.h"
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
        setVideoStarting(false);
    };
    videoCallbacks.playingChanged = [this](bool playing) {
        mediaControlPanel_->setVideoMode(playing);
        // A video page without a frame (still starting, or it failed) has no
        // size to show; never report its 1x1 placeholder image.
        statusDisplay_->setVideoSize(
            playing ? std::optional(videoPlayback_->videoSize())
                    : (canvas_->awaitingVideoFrame() ? std::optional(QSize()) : std::nullopt));
        applyMediaControlPreferences();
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
        setVideoStarting(false);
    };
    videoCallbacks.videoFramesEnded = [this] {
        canvas_->stopVideoFrames();
        setVideoStarting(false);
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
    navigationController_->setPositionStoreDirectory(std::move(startup.positionStoreDirectory));
    preferences_ = std::move(startup.preferences);
    lastDirectory_ = std::move(startup.lastDirectory);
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
    windowChrome_->connectMenuAutoHideSignals();
    canvas_->setCommandDispatcher(
        [this](ketupaview::ViewerCommand command, std::optional<QPointF> position) {
            dispatchCommand(command, position, QStringLiteral("mouse"));
        });
    applyPreferences();
    updateTraceRunContext();
    statusBar()->showMessage(tr("Open an image to begin"));
}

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
        preferences_, navigationController_->sequence(), currentPath_, currentEntryPath_,
        currentImageFormat_, windowChrome_->imageInformationTopInset());
}

void MainWindow::positionCompactImageCounter()
{
    statusDisplay_->positionCompactCounter(preferences_.compactCounterPosition);
}

void MainWindow::openImage(const QString &path, quint64 operationId, const QString &input,
                           std::optional<std::size_t> archiveIndex,
                           const QString &archiveEntryPath)
{
    collectionNavigationNotificationOperation_.reset();
    if (slideshowController_ != nullptr) {
        slideshowController_->stop();
    }
    if (operationId == 0) {
        operationId = ketupaview::ui::NavigationTraceSession::beginCommand(
            QStringLiteral("open_source"), input);
        if (operationId == 0) {
            operationId = ketupaview::ui::NavigationPerformance::beginOperation();
        }
    }
    const quint64 selectionGeneration = ++sourceSelectionGeneration_;
    ketupaview::ui::NavigationPerformance::instant(
        operationId, ketupaview::ui::NavigationPerfStage::SourceOpen);
    navigationController_->sourceSelectionStarted(operationId);
    // Whether the path is a folder needs file system access, which can block
    // on a slow share; the loading indicator shows the source selection.
    QPointer<MainWindow> guard(this);
    imageLoadingController_->requestOpenTarget(
        path, [guard, selectionGeneration, operationId, archiveIndex,
               archiveEntryPath](ketupaview::ui::OpenTarget target) {
            if (guard && selectionGeneration == guard->sourceSelectionGeneration_) {
                guard->openResolvedTarget(target, selectionGeneration, operationId,
                                          archiveIndex, archiveEntryPath);
            }
        });
}

void MainWindow::openResolvedTarget(const ketupaview::ui::OpenTarget &target,
                                    quint64 selectionGeneration, quint64 operationId,
                                    std::optional<std::size_t> archiveIndex,
                                    const QString &archiveEntryPath)
{
    using OpenTarget = ketupaview::ui::OpenTarget;
    const QString &absolutePath = target.absolutePath;
    attemptedArchivePasswordPaths_.remove(absolutePath);
    ketupaview::ui::NavigationPerformance::instant(
        operationId, ketupaview::ui::NavigationPerfStage::CollectionFormat,
        ketupaview::ui::sourceFormatTraceCode(absolutePath,
                                              target.kind == OpenTarget::Kind::Directory,
                                              imageLoadingController_->pageFormats().extensions));
    if (target.kind == OpenTarget::Kind::Directory) {
        if (!target.readable) {
            statusBar()->showMessage(tr("Cannot read folder: %1").arg(absolutePath), 8000);
            navigationController_->sourceSelectionFailed();
            return;
        }
        statusBar()->showMessage(
            tr("Finding images in %1…").arg(QFileInfo(absolutePath).fileName()), 0);
        QPointer<MainWindow> guard(this);
        const quint64 formatsRevision = imageLoadingController_->pageFormats().revision;
        imageLoadingController_->requestFolderListing(
            absolutePath,
            [guard, absolutePath, selectionGeneration, operationId, formatsRevision](
                ketupaview::ui::FolderListingResult listing) mutable {
                if (!guard || selectionGeneration != guard->sourceSelectionGeneration_) {
                    return;
                }
                if (listing.pages.empty()) {
                    guard->statusBar()->showMessage(
                        QCoreApplication::translate(
                            "MainWindow", "No supported images in folder: %1")
                            .arg(absolutePath),
                        8000);
                    guard->navigationController_->sourceSelectionFailed();
                    return;
                }
                const auto pages = guard->navigationController_->cacheFolderListing(
                    absolutePath, listing.revision, formatsRevision,
                    std::move(listing.pages));
                if (pages && !pages->empty()) {
                    const ketupaview::ImageReference preferred =
                        guard->navigationController_->preferredPage(
                            *pages, absolutePath,
                            guard->preferences_.rememberCollectionPosition);
                    guard->requestImage(preferred, true, operationId);
                } else {
                    guard->navigationController_->sourceSelectionFailed();
                }
            }, operationId);
        return;
    }

    if (target.kind == OpenTarget::Kind::Archive) {
        navigationController_->clearArchivePages(absolutePath);
        navigationController_->setRememberCollectionPosition(
            preferences_.rememberCollectionPosition);
        navigationController_->openArchive(absolutePath,
                                            preferences_.rememberCollectionPosition,
                                            operationId, archiveIndex, archiveEntryPath);
        return;
    }

    requestImage({toUtf8Path(absolutePath), {}}, true, operationId);
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    settingsStore_.saveOnClose(saveGeometry(), lastDirectory_,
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
        if (currentImageError_.isEmpty()) {
            if (!canvas_->hasImage()) {
                const bool loading = imageLoadingController_->currentImageRequestPending();
                canvas_->setPlaceholderMessage(loading ? tr("Loading…")
                                                       : tr("Open an image to begin"));
                statusBar()->showMessage(loading ? tr("Loading…")
                                                 : tr("Open an image to begin"));
            }
        } else {
            updateImageErrorMessage();
            statusBar()->showMessage(tr("Could not open image: %1").arg(currentImageError_));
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
            navigationController_->collectionCount(), currentPath_, canvas_->hasImage()};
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
    const ketupaview::NavigationBoundary boundary = currentEntryPath_.isEmpty()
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
    const ketupaview::NavigationBoundary boundary = currentEntryPath_.isEmpty()
                                                       ? preferences_.folderPageBoundary
                                                       : preferences_.archivePageBoundary;
    navigationController_->navigatePage(forward, boundary, operationId);
}

void MainWindow::deleteCurrentFile(quint64 operationId)
{
    const auto completeOperation = [operationId](ketupaview::ui::TraceOutcome result) {
        ketupaview::ui::NavigationTraceSession::completeOperation(operationId, result);
    };
    if (!canvas_->hasImage() || currentPath_.isEmpty() ||
        navigationController_->navigationBusy()) {
        completeOperation(ketupaview::ui::TraceOutcome::Unavailable);
        return;
    }

    const QString targetPath = QFileInfo(currentPath_).absoluteFilePath();
    const QFileInfo targetInfo(targetPath);
    if (!targetInfo.exists() || !targetInfo.isFile()) {
        statusBar()->showMessage(tr("The current file no longer exists: %1").arg(targetPath),
                                 5000);
        completeOperation(ketupaview::ui::TraceOutcome::Unavailable);
        return;
    }

    const bool deletingArchive = !currentEntryPath_.isEmpty();
    if (!ketupaview::ui::confirmCurrentFileDeletion(this, targetPath, deletingArchive)) {
        completeOperation(ketupaview::ui::TraceOutcome::Cancelled);
        return;
    }

    const QString nextPath = ketupaview::ui::pathAfterDeletion(
        deletingArchive, navigationController_->sequence(),
        navigationController_->adjacentCollectionLocation(true),
        navigationController_->adjacentCollectionLocation(false));

    // Animated formats and the video player may still hold the source open,
    // preventing deletion on Windows.
    canvas_->stopAnimation();
    videoPlayback_->stop();
    QFile file(targetPath);
    if (!file.remove()) {
        QMessageBox::warning(this, tr("Could not delete file"),
                             tr("Could not delete the file:\n\n%1\n\n%2")
                                 .arg(targetPath, file.errorString()));
        completeOperation(ketupaview::ui::TraceOutcome::Error);
        return;
    }

    if (deletingArchive) {
        navigationController_->clearArchivePages(targetPath);
    }
    lastDirectory_ = targetInfo.absolutePath();
    clearCurrentImage();
    completeOperation(ketupaview::ui::TraceOutcome::Success);
    if (!nextPath.isEmpty()) {
        openImage(nextPath, 0, QStringLiteral("delete_current_file"));
    } else {
        statusBar()->showMessage(tr("Deleted file: %1").arg(targetPath), 4000);
    }
}

void MainWindow::clearCurrentImage()
{
    ++sourceSelectionGeneration_;
    collectionNavigationNotificationOperation_.reset();
    currentPath_.clear();
    currentEntryPath_.clear();
    currentImageFormat_.clear();
    currentImageError_.clear();
    currentImageErrorIsSizeLimit_ = false;
    navigationController_->clearCurrentSource();
    videoPlayback_->stop();
    canvas_->setImage({});
    canvas_->setWarningOverlayMessage({});
    canvas_->setPlaceholderMessage(tr("Open an image to begin"));
    updateWindowTitle();
    updateStatus();
}

void MainWindow::closeCurrentSource()
{
    if (slideshowController_ != nullptr) {
        slideshowController_->stop();
    }
    canvas_->stopAnimation();
    clearCurrentImage();
    statusBar()->showMessage(tr("Open an image to begin"));
}

void MainWindow::openAsNewInstance()
{
    if (!canvas_->hasImage() || currentPath_.isEmpty()) {
        return;
    }

    if (!ketupaview::platform::launchNewInstance(currentPath_, currentEntryPath_)) {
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
        collectionNavigationNotificationOperation_ = operationId;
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
            ketupaview::ui::openDialogStartDirectory(currentPath_, lastDirectory_);
        const QString path = command == ketupaview::ViewerCommand::OpenImage
            ? ketupaview::ui::askForImageFile(this, startDirectory, supportedNameFilters())
            : ketupaview::ui::askForImageFolder(this, startDirectory);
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
                                                std::move(positions))) {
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
    Qt::WindowFlags flags = windowFlags();
    flags.setFlag(Qt::WindowStaysOnTopHint, preferences_.alwaysOnTop);
    if (flags != windowFlags()) {
        setWindowFlags(flags);
        if (isVisible()) {
            isFullScreen() ? showFullScreen() : show();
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
    canvas_->setAppearanceMode(preferences_.appearanceMode);
    const std::int64_t archiveImageLimitBytes =
        static_cast<std::int64_t>(preferences_.archiveImageEntryLimitMiB) * 1024LL * 1024LL;
    imageLoadingController_->setMaxArchiveImageEntryBytes(archiveImageLimitBytes);
    const ketupaview::ImageCacheBudgets cacheBudgets = preferences_.advancedCacheSizeControls
        ? ketupaview::imageCacheBudgetsForIndividualMiB(
              preferences_.decodedImageCacheMiB, preferences_.scaledImageCacheMiB,
              preferences_.collectionListingCacheMiB)
        : ketupaview::imageCacheBudgetsForMiB(preferences_.overallCacheBudgetMiB);
    imageLoadingController_->setCacheMaximumCostKiB(cacheBudgets.decodedImagesKiB);
    canvas_->setScaledImageCacheMaximumCostKiB(cacheBudgets.scaledImagesKiB);
    navigationController_->setListingCacheMaximumCostKiB(cacheBudgets.collectionListingsKiB);
    canvas_->setMouseActions(preferences_.mouseActions);
    canvas_->setMoveWindowByDraggingImage(preferences_.moveWindowByDraggingImage);
    canvas_->setPauseVideoOnClick(preferences_.pauseVideoOnClick);
    canvas_->setEnableImagePanningAfterZoom(preferences_.enableImagePanningAfterZoom);
    canvas_->setScalingMode(preferences_.imageScalingMode);
    const QColor customCanvasColor(preferences_.backgroundColor);
    const QColor canvasColor =
        preferences_.useCustomCanvasBackgroundColor && customCanvasColor.isValid()
            ? customCanvasColor
            : colors.surface;
    canvas_->setBackgroundColor(canvasColor);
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
    if (slideshowController_ != nullptr) {
        slideshowController_->setRepeat(preferences_.slideshowRepeat);
        slideshowController_->setRandom(preferences_.slideshowRandom);
        viewerActions_->setSlideshowInterval(slideshowController_->intervalSeconds());
    }
    navigationController_->setCollectionBoundary(preferences_.collectionBoundary);
    navigationController_->setRememberCollectionPosition(
        preferences_.rememberCollectionPosition);
    navigationController_->setPositionExpiryDays(preferences_.rememberedPositionExpiryDays);
    applyMediaControlPreferences();
    toastNotification_->setPreferences(preferences_.enableNotifications,
                                       preferences_.notificationOpacityPercent);
    // A status display rather than a notification, so it ignores the
    // notifications switch but matches the toast's opacity.
    loadingIndicator_->setOpacityPercent(preferences_.notificationOpacityPercent);
    applyTheme();
    updateWindowTitle();
    updateStatus();
}

void MainWindow::applyMediaControlPreferences()
{
    mediaControlPanel_->setControlPreferences(
        preferences_.showNavigationControls,
        preferences_.navigationControlHideDelaySeconds,
        preferences_.mediaControlOpacityPercent);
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
        currentImageError_, currentImageErrorIsSizeLimit_));
}

void MainWindow::savePreferences()
{
    settingsStore_.savePreferences(preferences_);
}

void MainWindow::updateTraceRunContext()
{
    const std::int64_t archiveLimit =
        static_cast<std::int64_t>(preferences_.archiveImageEntryLimitMiB) * 1024LL * 1024LL;
    ketupaview::ui::NavigationTraceSession::setRunContext(
        preferences_.autoOrientation, static_cast<int>(preferences_.imageScalingMode),
        archiveLimit, imageLoadingController_->cacheCostKiB(),
        canvas_->scaledImageCacheCostKiB());
}

void MainWindow::requestImage(const ketupaview::ImageReference &source, bool resetSequence,
                              quint64 operationId)
{
    if (operationId == 0) {
        operationId = ketupaview::ui::NavigationTraceSession::beginCommand(
            QStringLiteral("open_image"), QStringLiteral("programmatic"));
        if (operationId == 0) {
            operationId = ketupaview::ui::NavigationPerformance::beginOperation();
        }
    }
#if defined(Q_OS_WIN)
    if (isVisible()) {
        windowsSnapController_->applyWindowStyle();
    }
#endif
    ketupaview::ui::NavigationPerformance::OperationScope operationScope(operationId);
    ketupaview::ui::NavigationPerformance::instant(
        operationId, ketupaview::ui::NavigationPerfStage::ImageRequestStart,
        resetSequence ? 1 : 0);
    canvas_->setWarningOverlayMessage({});
    currentImageError_.clear();
    currentImageErrorIsSizeLimit_ = false;
    if (!canvas_->hasImage()) {
        canvas_->setPlaceholderMessage(tr("Loading…"));
    }
    statusBar()->showMessage(tr("Loading %1…").arg(imageSourceDisplayName(source)));
    loadingImageName_ = imageSourceDisplayName(source);
    imageLoadingController_->requestImage(
        source, resetSequence, preferences_.autoOrientation,
        [this, operationId](const ketupaview::ImageReference &loadedSource,
               ketupaview::ui::ImageDecodeResult result, bool resetCurrentSequence,
               bool currentRequest) {
            ketupaview::ui::NavigationPerformance::OperationScope operationScope(operationId);
            if (!currentRequest) {
                ketupaview::ui::NavigationTraceSession::completeOperation(
                    operationId, ketupaview::ui::TraceOutcome::CancelledStale);
                return;
            }
            if (result.image.isNull() && result.archivePasswordRequired &&
                loadedSource.isArchiveEntry()) {
                const QString archivePath = fromUtf8Path(loadedSource.containerPath);
                if (ketupaview::ui::promptForArchivePassword(
                        this, archivePath, attemptedArchivePasswordPaths_.contains(archivePath))) {
                    attemptedArchivePasswordPaths_.insert(archivePath);
                    requestImage(loadedSource, resetCurrentSequence, operationId);
                    return;
                }
                attemptedArchivePasswordPaths_.remove(archivePath);
                result.error = tr("Archive password entry cancelled");
            }
            if (result.image.isNull()) {
                // Keep the last committed frame/path visible. Page navigation has
                // already advanced its sequence cursor, while collection targets
                // remain uncommitted until a successful display.
                if (resetCurrentSequence) {
                    const bool collectionRetry =
                        navigationController_->imageLoadFailed(loadedSource, operationId);
                    if (collectionRetry) {
                        return;
                    }
                }
                canvas_->setPlaceholderMessage({});
                updateCompactImageCounter();
                currentImageError_ = result.error;
                currentImageErrorIsSizeLimit_ = result.archiveSizeLimitExceeded;
                updateImageErrorMessage();
                statusBar()->showMessage(
                    tr("Could not open image: %1").arg(result.error), 8000);
                if (!resetCurrentSequence) {
                    ketupaview::ui::NavigationTraceSession::completeOperation(
                        operationId, ketupaview::ui::TraceOutcome::Error);
                }
                return;
            }
            displayImage(loadedSource, std::move(result.image),
                          result.video ? std::move(result.videoData)
                                       : std::move(result.animationData),
                          result.animated,
                          resetCurrentSequence, std::move(result.format), operationId,
                          result.video, std::move(result.videoFile));
        }, operationId);
    // The loader reports busy-state changes itself; this refreshes the name
    // when one image request replaces another while the wait continues.
    updateLoadingIndicator();
}

void MainWindow::setVideoStarting(bool starting)
{
    if (videoStarting_ == starting) {
        return;
    }
    videoStarting_ = starting;
    updateLoadingIndicator();
}

void MainWindow::updateLoadingIndicator()
{
    ketupaview::ui::LoadingActivityKind kind =
        imageLoadingController_->loadingActivity().kind();
    // A page load in progress wins; otherwise a starting video keeps it busy.
    if (kind == ketupaview::ui::LoadingActivityKind::None && videoStarting_) {
        kind = ketupaview::ui::LoadingActivityKind::Video;
    }
    if (kind == ketupaview::ui::LoadingActivityKind::None) {
        loadingIndicator_->setIdle();
        return;
    }
    const QString detail = kind == ketupaview::ui::LoadingActivityKind::Image ||
                                   kind == ketupaview::ui::LoadingActivityKind::VideoExtraction
                               ? loadingImageName_
                               : (kind == ketupaview::ui::LoadingActivityKind::Video
                                      ? startingVideoName_
                                      : QString());
    loadingIndicator_->setBusy(ketupaview::ui::loadingActivityTitle(kind), detail);
}

void MainWindow::displayImage(const ketupaview::ImageReference &source, QImage image,
                              QByteArray mediaData, bool animated, bool resetSequence,
                              QString imageFormat, quint64 operationId, bool video,
                              std::shared_ptr<QTemporaryFile> videoFile)
{
    const QString archivePath = source.isArchiveEntry()
        ? fromUtf8Path(source.containerPath) : QString();
    attemptedArchivePasswordPaths_.remove(archivePath);
    ketupaview::archive::forgetUnrememberedArchivePasswordsExcept(archivePath);
    ketupaview::ui::NavigationPerformance::instant(
        operationId, ketupaview::ui::NavigationPerfStage::ImagePixelWidth, image.width());
    ketupaview::ui::NavigationPerformance::instant(
        operationId, ketupaview::ui::NavigationPerfStage::ImagePixelHeight, image.height());
    canvas_->setWarningOverlayMessage({});
    currentImageError_.clear();
    currentImageErrorIsSizeLimit_ = false;
    canvas_->setPlaceholderMessage(tr("Open an image to begin"));
    currentPath_ = fromUtf8Path(source.containerPath);
    currentEntryPath_ = fromUtf8Path(source.entryPath);
    lastDirectory_ = QFileInfo(currentPath_).absolutePath();
    currentImageFormat_ = imageFormatName(
        imageFormat.isEmpty() ? imageFormatFromSource(source) : std::move(imageFormat));
    canvas_->setImage(
        std::move(image), operationId,
        ketupaview::ui::imageDisplayCacheIdentity(source, preferences_.autoOrientation,
                                                  preferences_.archiveImageEntryLimitMiB));
    if (video) {
        // Until the first frame, show the background and the loading
        // indicator instead of the page's (black, 1x1) placeholder image.
        canvas_->awaitVideoFrame();
        startingVideoName_ = imageSourceDisplayName(source);
        setVideoStarting(true);
        (void)videoPlayback_->play(source, std::move(mediaData), std::move(videoFile));
    } else {
        videoPlayback_->stop();
        setVideoStarting(false);
    }
    if (animated && !video) {
        const QByteArray format = isWebPSource(source)
                                      ? QByteArrayLiteral("webp")
                                      : (isAniSource(source) ? QByteArrayLiteral("ani")
                                                             : QByteArrayLiteral("gif"));
#ifdef KETUPAVIEW_HAS_WEBP
        if (isWebPSource(source)) {
            (void)canvas_->startWebPAnimation(std::move(mediaData));
        } else
#endif
        if (source.isArchiveEntry()) {
            (void)canvas_->startAnimation(std::move(mediaData), format);
        } else {
            (void)canvas_->startAnimation(currentPath_, format);
        }
    }
    if (resetSequence) {
        navigationController_->setCurrentSource(source, operationId);
    }
    if (resetSequence && collectionNavigationNotificationOperation_ == operationId) {
        collectionNavigationNotificationOperation_.reset();
        toastNotification_->showToast(ketupaview::ui::collectionOpenedMessage(
            navigationController_->currentCollectionLocation(), currentPath_,
            !currentEntryPath_.isEmpty()));
    }
    navigationController_->rememberCurrentPosition(
        source, preferences_.rememberCollectionPosition);
    if (!resetSequence) {
        const ketupaview::ImageSequence &sequence = navigationController_->sequence();
        (void)navigationController_->persistCurrentPosition(
            source, sequence.currentIndex(), sequence.count(),
            preferences_.rememberCollectionPosition);
    }
    updateWindowTitle();
    updateStatus();
    prefetchNeighbors();
}

void MainWindow::prefetchNeighbors()
{
    imageLoadingController_->prefetchNeighbors(navigationController_->sequence(),
                                               preferences_.autoOrientation);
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
    return imageLoadingController_->shutdown(static_cast<int>(deadline.remainingTime())) &&
           positionsWritten;
}

void MainWindow::updateWindowTitle()
{
    setWindowTitle(ketupaview::ui::viewerWindowTitle(currentPath_, currentEntryPath_,
                                                     preferences_.showImageInformation));
    windowChrome_->updateWindowTitle(windowTitle());
}

void MainWindow::updateStatus()
{
    statusDisplay_->update(preferences_, navigationController_->sequence(), currentPath_,
                           currentEntryPath_, currentImageFormat_,
                           windowChrome_->imageInformationTopInset());
    const ketupaview::ImageSequence &sequence = navigationController_->sequence();
    mediaControlPanel_->updateSequenceState(sequence.count(), sequence.currentIndex(),
                                            sequence.hasCurrent() && canvas_->hasImage());
}

QStringList MainWindow::supportedNameFilters() const
{
    const ketupaview::ui::PageFormats &formats = imageLoadingController_->pageFormats();
    return ketupaview::ui::imageOpenNameFilters(formats.extensions, formats.videoExtensions,
                                                ketupaview::archive::isAvailable());
}
