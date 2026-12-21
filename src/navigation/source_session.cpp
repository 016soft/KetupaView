#include "source_session.h"

#include "window/minimized_memory_release.h"
#include "page_step_scheduler.h"
#include "commands/viewer_command_trace.h"
#include "dialogs/viewer_dialogs.h"
#include "window/viewer_text.h"
#include "image/image_canvas.h"
#include "image/image_decoder.h"
#include "image/image_loading_controller.h"
#include "image/image_source_catalog.h"
#include "image_navigation_controller.h"
#include "slideshow_controller.h"
#include "performance/navigation_performance.h"
#include "performance/image_trace.h"
#include "performance/navigation_trace_session.h"
#include "video/video_playback_controller.h"

#include "archive/archive_format.h"
#include "archive/archive_password_session.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QPointer>
#include <QTemporaryFile>

#include <utility>

namespace ketupaview::ui {

SourceSession::SourceSession(ImageLoadingController &loader,
                             ImageNavigationController &navigation, ImageCanvas &canvas,
                             VideoPlaybackController &video, SlideshowController &slideshow,
                             const ketupaview::ViewerPreferences &preferences,
                             SourceSessionCallbacks callbacks, QObject *parent)
    : QObject(parent)
    , loader_(loader)
    , navigation_(navigation)
    , canvas_(canvas)
    , video_(video)
    , slideshow_(slideshow)
    , preferences_(preferences)
    , callbacks_(std::move(callbacks))
{
    canvas_.setSharperImageHandler(
        [this](QSize requiredSize) { requestSharperImage(requiredSize); });
    PageStepScheduler::Callbacks steps;
    steps.start = [this](const ImageReference &page, NavigationOperationId operationId) {
        startImageRequest(page, false, operationId);
    };
    steps.pageDecoded = [this](const ImageReference &page) {
        return loader_.pageDecoded(page, preferences_.autoOrientation);
    };
    steps.stopLoading = [this] {
        loader_.cancelCurrentImageRequest();
        loader_.cancelPrefetch();
    };
    pageSteps_ = new PageStepScheduler(std::move(steps), this);
    // The canvas is already inside the main window, whose minimizing counts.
    MinimizedMemoryRelease::Callbacks memory;
    memory.enabled = [this] { return preferences_.releaseMemoryWhenMinimized; };
    memory.release = [this] { releaseCachedImages(); };
    memory.restored = [this] {
        if (currentSource_.has_value()) {
            prefetchNeighbors();
        }
    };
    new MinimizedMemoryRelease(*canvas_.window(), std::move(memory), this);
}

void SourceSession::releaseCachedImages()
{
    loader_.releaseDecodedPages(navigation_.sequence(), preferences_.autoOrientation);
    // A zero budget empties the scaled cache; the image on screen stays drawn.
    canvas_.setScaledImageCacheMaximumCostKiB(0);
    canvas_.setScaledImageCacheMaximumCostKiB(
        ketupaview::splitCacheBudget(preferences_).scaledImagesKiB);
}

void SourceSession::updateDisplayDecodeTarget()
{
    // Before the window is shown its size is not the one images appear at.
    const QSize view = canvas_.isVisible()
        ? (QSizeF(canvas_.size()) * canvas_.devicePixelRatioF()).toSize()
        : QSize();
    loader_.setDisplayDecodeTarget({view, preferences_.reducedDecoding});
}

void SourceSession::requestSharperImage(QSize requiredSize)
{
    if (!currentSource_) {
        return;
    }
    const ImageReference source = *currentSource_;
    QPointer<SourceSession> guard(this);
    loader_.requestSharperImage(
        source, preferences_.autoOrientation, requiredSize,
        [guard, source](ImageDecodeResult result) {
            if (!guard || result.image.isNull() || !guard->currentSource_ ||
                !(*guard->currentSource_ == source)) {
                return;
            }
            guard->canvas_.setSharperImage(std::move(result.image));
        });
}

void SourceSession::showStatus(const QString &message, int timeoutMilliseconds) const
{
    callbacks_.showStatus(message, timeoutMilliseconds);
}

void SourceSession::notifyWhenCollectionOpens(quint64 operationId)
{
    collectionNavigationNotificationOperation_ = operationId;
}

void SourceSession::openImage(const QString &path, quint64 operationId, const QString &input,
                              std::optional<std::size_t> archiveIndex,
                              const QString &archiveEntryPath)
{
    collectionNavigationNotificationOperation_.reset();
    slideshow_.stop();
    if (operationId == 0) {
        operationId = NavigationTraceSession::beginCommand(
            QStringLiteral("open_source"), input);
        if (operationId == 0) {
            operationId = NavigationPerformance::beginOperation();
        }
    }
    const quint64 selectionGeneration = ++sourceSelectionGeneration_;
    NavigationPerformance::instant(
        operationId, NavigationPerfStage::SourceOpen);
    navigation_.sourceSelectionStarted(operationId);
    // Whether the path is a folder needs file system access, which can block
    // on a slow share; the loading indicator shows the source selection.
    QPointer<SourceSession> guard(this);
    loader_.requestOpenTarget(
        path, [guard, selectionGeneration, operationId, archiveIndex,
               archiveEntryPath](OpenTarget target) {
            if (guard && selectionGeneration == guard->sourceSelectionGeneration_) {
                guard->openResolvedTarget(target, selectionGeneration, operationId,
                                          archiveIndex, archiveEntryPath);
            }
        });
}

void SourceSession::openResolvedTarget(const OpenTarget &target,
                                    quint64 selectionGeneration, quint64 operationId,
                                    std::optional<std::size_t> archiveIndex,
                                    const QString &archiveEntryPath)
{
    using OpenTarget = OpenTarget;
    const QString &absolutePath = target.absolutePath;
    attemptedArchivePasswordPaths_.remove(absolutePath);
    NavigationPerformance::instant(
        operationId, NavigationPerfStage::CollectionFormat,
        sourceFormatTraceCode(absolutePath,
                                              target.kind == OpenTarget::Kind::Directory,
                                              loader_.pageFormats().extensions));
    if (target.kind == OpenTarget::Kind::Directory) {
        if (!target.readable) {
            showStatus(QCoreApplication::translate("MainWindow", "Cannot read folder: %1").arg(absolutePath), 8000);
            navigation_.sourceSelectionFailed();
            return;
        }
        showStatus(
            QCoreApplication::translate("MainWindow", "Finding images in %1…").arg(QFileInfo(absolutePath).fileName()), 0);
        QPointer<SourceSession> guard(this);
        const quint64 formatsRevision = loader_.pageFormats().revision;
        loader_.requestFolderListing(
            absolutePath,
            [guard, absolutePath, selectionGeneration, operationId, formatsRevision](
                FolderListingResult listing) mutable {
                if (!guard || selectionGeneration != guard->sourceSelectionGeneration_) {
                    return;
                }
                if (listing.pages.empty()) {
                    guard->showStatus(
                        QCoreApplication::translate(
                            "MainWindow", "No supported images in folder: %1")
                            .arg(absolutePath),
                        8000);
                    guard->navigation_.sourceSelectionFailed();
                    return;
                }
                const auto pages = guard->navigation_.cacheFolderListing(
                    absolutePath, listing.revision, formatsRevision,
                    std::move(listing.pages));
                if (pages && !pages->empty()) {
                    const ImageReference preferred =
                        guard->navigation_.preferredPage(
                            *pages, absolutePath,
                            guard->preferences_.rememberCollectionPosition);
                    guard->requestImage(preferred, true, operationId);
                } else {
                    guard->navigation_.sourceSelectionFailed();
                }
            }, operationId);
        return;
    }

    if (target.kind == OpenTarget::Kind::Archive) {
        navigation_.clearArchivePages(absolutePath);
        navigation_.setRememberCollectionPosition(
            preferences_.rememberCollectionPosition);
        navigation_.openArchive(absolutePath,
                                            preferences_.rememberCollectionPosition,
                                            operationId, archiveIndex, archiveEntryPath);
        return;
    }

    requestImage({toUtf8Path(absolutePath), {}}, true, operationId);
}

void SourceSession::deleteCurrentFile(quint64 operationId)
{
    const auto completeOperation = [operationId](TraceOutcome result) {
        NavigationTraceSession::completeOperation(operationId, result);
    };
    if (!canvas_.hasImage() || currentPath_.isEmpty() ||
        navigation_.navigationBusy()) {
        completeOperation(TraceOutcome::Unavailable);
        return;
    }

    const QString targetPath = QFileInfo(currentPath_).absoluteFilePath();
    const QFileInfo targetInfo(targetPath);
    if (!targetInfo.exists() || !targetInfo.isFile()) {
        showStatus(QCoreApplication::translate("MainWindow", "The current file no longer exists: %1").arg(targetPath),
                                 5000);
        completeOperation(TraceOutcome::Unavailable);
        return;
    }

    const bool deletingArchive = !currentEntryPath_.isEmpty();
    if (!callbacks_.confirmDeletion(targetPath, deletingArchive)) {
        completeOperation(TraceOutcome::Cancelled);
        return;
    }

    const QString nextPath = pathAfterDeletion(
        deletingArchive, navigation_.sequence(),
        navigation_.adjacentCollectionLocation(true),
        navigation_.adjacentCollectionLocation(false));

    // Animated formats and the video player may still hold the source open,
    // preventing deletion on Windows.
    canvas_.stopAnimation();
    video_.stop();
    QFile file(targetPath);
    if (!file.remove()) {
        callbacks_.deletionFailed(targetPath, file.errorString());
        completeOperation(TraceOutcome::Error);
        return;
    }

    if (deletingArchive) {
        navigation_.clearArchivePages(targetPath);
    }
    lastDirectory_ = targetInfo.absolutePath();
    clearCurrentImage();
    completeOperation(TraceOutcome::Success);
    if (!nextPath.isEmpty()) {
        openImage(nextPath, 0, QStringLiteral("delete_current_file"), std::nullopt, {});
    } else {
        showStatus(QCoreApplication::translate("MainWindow", "Deleted file: %1").arg(targetPath), 4000);
    }
}

void SourceSession::clearCurrentImage()
{
    ++sourceSelectionGeneration_;
    collectionNavigationNotificationOperation_.reset();
    pageSteps_->cancel();
    currentSource_.reset();
    currentPath_.clear();
    currentEntryPath_.clear();
    currentImageFormat_.clear();
    currentImageError_.clear();
    currentImageErrorIsSizeLimit_ = false;
    navigation_.clearCurrentSource();
    video_.stop();
    canvas_.setImage({});
    canvas_.setWarningOverlayMessage({});
    canvas_.setPlaceholderMessage(QCoreApplication::translate("MainWindow", "Open an image to begin"));
    callbacks_.sourceChanged();
}

void SourceSession::closeCurrentSource()
{
    slideshow_.stop();
    canvas_.stopAnimation();
    clearCurrentImage();
    showStatus(QCoreApplication::translate("MainWindow", "Open an image to begin"));
}

void SourceSession::retranslate()
{
    if (!currentImageError_.isEmpty()) {
        callbacks_.imageErrorChanged();
        showStatus(QCoreApplication::translate("MainWindow", "Could not open image: %1")
                       .arg(currentImageError_));
    } else if (!canvas_.hasImage()) {
        const QString message = loader_.currentImageRequestPending()
            ? QCoreApplication::translate("MainWindow", "Loading…")
            : QCoreApplication::translate("MainWindow", "Open an image to begin");
        canvas_.setPlaceholderMessage(message);
        showStatus(message);
    }
}

SourceSession::Loading SourceSession::loading() const
{
    LoadingActivityKind kind = loader_.loadingActivity().kind();
    // A page load in progress wins; otherwise a starting video keeps it busy.
    if (kind == LoadingActivityKind::None && videoStarting_) {
        kind = LoadingActivityKind::Video;
    }
    switch (kind) {
    case LoadingActivityKind::Image:
    case LoadingActivityKind::VideoExtraction: return {kind, loadingImageName_};
    case LoadingActivityKind::Video: return {kind, startingVideoName_};
    default: return {kind, {}};
    }
}

void SourceSession::requestImage(const ImageReference &source, bool resetSequence,
                                 quint64 operationId)
{
    if (!resetSequence) {
        pageSteps_->setSettleMilliseconds(preferences_.pageTurnSettleMilliseconds);
        pageSteps_->request(source, operationId);
        return;
    }
    pageSteps_->cancel();
    startImageRequest(source, resetSequence, operationId);
}

void SourceSession::startImageRequest(const ImageReference &source, bool resetSequence,
                                      quint64 operationId)
{
    if (operationId == 0) {
        operationId = NavigationTraceSession::beginCommand(
            QStringLiteral("open_image"), QStringLiteral("programmatic"));
        if (operationId == 0) {
            operationId = NavigationPerformance::beginOperation();
        }
    }
    callbacks_.beforeImageRequest();
    NavigationPerformance::OperationScope operationScope(operationId);
    NavigationPerformance::instant(
        operationId, NavigationPerfStage::ImageRequestStart,
        resetSequence ? 1 : 0);
    canvas_.setWarningOverlayMessage({});
    currentImageError_.clear();
    currentImageErrorIsSizeLimit_ = false;
    if (!canvas_.hasImage()) {
        canvas_.setPlaceholderMessage(QCoreApplication::translate("MainWindow", "Loading…"));
    }
    showStatus(QCoreApplication::translate("MainWindow", "Loading %1…").arg(imageSourceDisplayName(source)));
    loadingImageName_ = imageSourceDisplayName(source);
    updateDisplayDecodeTarget();
    loader_.requestImage(
        source, resetSequence, preferences_.autoOrientation,
        [this, operationId](const ImageReference &loadedSource,
               ImageDecodeResult result, bool resetCurrentSequence,
               bool currentRequest) {
            NavigationPerformance::OperationScope operationScope(operationId);
            if (!currentRequest) {
                NavigationTraceSession::completeOperation(
                    operationId, TraceOutcome::CancelledStale);
                return;
            }
            if (result.image.isNull() && result.archivePasswordRequired &&
                loadedSource.isArchiveEntry()) {
                const QString archivePath = fromUtf8Path(loadedSource.containerPath);
                if (callbacks_.promptForArchivePassword(
                        archivePath, attemptedArchivePasswordPaths_.contains(archivePath))) {
                    attemptedArchivePasswordPaths_.insert(archivePath);
                    startImageRequest(loadedSource, resetCurrentSequence, operationId);
                    return;
                }
                attemptedArchivePasswordPaths_.remove(archivePath);
                result.error = QCoreApplication::translate("MainWindow", "Archive password entry cancelled");
            }
            if (result.image.isNull()) {
                // Keep the last committed frame/path visible. Page navigation has
                // already advanced its sequence cursor, while collection targets
                // remain uncommitted until a successful display.
                if (resetCurrentSequence) {
                    const bool collectionRetry =
                        navigation_.imageLoadFailed(loadedSource, operationId);
                    if (collectionRetry) {
                        return;
                    }
                }
                canvas_.setPlaceholderMessage({});
                callbacks_.pageStateChanged();
                currentImageError_ = result.error;
                currentImageErrorIsSizeLimit_ = result.archiveSizeLimitExceeded;
                callbacks_.imageErrorChanged();
                showStatus(
                    QCoreApplication::translate("MainWindow", "Could not open image: %1").arg(result.error), 8000);
                if (!resetCurrentSequence) {
                    NavigationTraceSession::completeOperation(
                        operationId, TraceOutcome::Error);
                }
                return;
            }
            displayImage(loadedSource, std::move(result.image),
                          result.video ? std::move(result.videoData)
                                       : std::move(result.animationData),
                          result.animated,
                          resetCurrentSequence, std::move(result.format), operationId,
                          result.video, std::move(result.videoFile),
                          result.reducedForDisplay ? result.sourceSize : QSize());
        }, operationId);
    // The loader reports busy-state changes itself; this refreshes the name
    // when one image request replaces another while the wait continues.
    callbacks_.loadingChanged();
}

void SourceSession::setVideoStarting(bool starting)
{
    if (videoStarting_ == starting) {
        return;
    }
    videoStarting_ = starting;
    callbacks_.loadingChanged();
}

void SourceSession::displayImage(const ImageReference &source, QImage image,
                              QByteArray mediaData, bool animated, bool resetSequence,
                              QString imageFormat, quint64 operationId, bool video,
                              std::shared_ptr<QTemporaryFile> videoFile, QSize fullSize)
{
    const QString archivePath = source.isArchiveEntry()
        ? fromUtf8Path(source.containerPath) : QString();
    attemptedArchivePasswordPaths_.remove(archivePath);
    ketupaview::archive::forgetUnrememberedArchivePasswordsExcept(archivePath);
    if (NavigationPerformance::enabled()) {
        NavigationPerformance::instant(
            operationId, NavigationPerfStage::DisplayedImageFormat,
            imageFormatTraceCode(
                imageFormat.isEmpty() ? imageFormatFromSource(source) : imageFormat, video));
        NavigationPerformance::instant(
            operationId, NavigationPerfStage::DisplayedContainerFormat,
            source.isArchiveEntry()
                ? ketupaview::archive::collectionFormatTraceCode(
                      ketupaview::archive::archiveFormatForPath(archivePath))
                : 0);
    }
    // The image's own size, also when it is shown reduced.
    const QSize pixelSize = fullSize.isValid() ? fullSize : image.size();
    NavigationPerformance::instant(
        operationId, NavigationPerfStage::ImagePixelWidth, pixelSize.width());
    NavigationPerformance::instant(
        operationId, NavigationPerfStage::ImagePixelHeight, pixelSize.height());
    canvas_.setWarningOverlayMessage({});
    currentImageError_.clear();
    currentImageErrorIsSizeLimit_ = false;
    canvas_.setPlaceholderMessage(QCoreApplication::translate("MainWindow", "Open an image to begin"));
    currentPath_ = fromUtf8Path(source.containerPath);
    currentEntryPath_ = fromUtf8Path(source.entryPath);
    lastDirectory_ = QFileInfo(currentPath_).absolutePath();
    currentImageFormat_ = imageFormatName(
        imageFormat.isEmpty() ? imageFormatFromSource(source) : std::move(imageFormat));
    currentSource_ = source;
    canvas_.setImage(
        std::move(image), operationId,
        imageDisplayCacheIdentity(source, preferences_.autoOrientation,
                                                  preferences_.archiveImageEntryLimitMiB),
        fullSize);
    if (video) {
        // Until the first frame, show the background and the loading
        // indicator instead of the page's (black, 1x1) placeholder image.
        canvas_.awaitVideoFrame();
        startingVideoName_ = imageSourceDisplayName(source);
        setVideoStarting(true);
        (void)video_.play(source, std::move(mediaData), std::move(videoFile));
    } else {
        video_.stop();
        setVideoStarting(false);
    }
    if (animated && !video) {
        const QByteArray format = isWebPSource(source)
                                      ? QByteArrayLiteral("webp")
                                      : (isAniSource(source) ? QByteArrayLiteral("ani")
                                                             : QByteArrayLiteral("gif"));
#ifdef KETUPAVIEW_HAS_WEBP
        if (isWebPSource(source)) {
            (void)canvas_.startWebPAnimation(std::move(mediaData));
        } else
#endif
        if (source.isArchiveEntry()) {
            (void)canvas_.startAnimation(std::move(mediaData), format);
        } else {
            (void)canvas_.startAnimation(currentPath_, format);
        }
    }
    if (resetSequence) {
        navigation_.setCurrentSource(source, operationId);
    }
    if (resetSequence && collectionNavigationNotificationOperation_ == operationId) {
        collectionNavigationNotificationOperation_.reset();
        callbacks_.showToast(collectionOpenedMessage(
            navigation_.currentCollectionLocation(), currentPath_,
            !currentEntryPath_.isEmpty()));
    }
    navigation_.rememberCurrentPosition(
        source, preferences_.rememberCollectionPosition);
    if (!resetSequence) {
        const ketupaview::ImageSequence &sequence = navigation_.sequence();
        (void)navigation_.persistCurrentPosition(
            source, sequence.currentIndex(), sequence.count(),
            preferences_.rememberCollectionPosition);
    }
    callbacks_.sourceChanged();
    prefetchNeighbors();
}

void SourceSession::prefetchNeighbors()
{
    updateDisplayDecodeTarget();
    loader_.prefetchNeighbors(navigation_.sequence(),
                                               preferences_.autoOrientation);
}

} // namespace ketupaview::ui
