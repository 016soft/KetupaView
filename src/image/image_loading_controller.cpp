#include "image_loading_controller.h"

#include "background_task.h"
#include "image_loading_operations.h"
#include "image_load_generation.h"
#include "image_source_catalog.h"
#include "page_decode.h"
#include "../performance/image_trace.h"
#include "../performance/navigation_trace_session.h"
#include "../video/video_formats.h"

#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QDateTime>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileInfo>
#include <QPointer>
#include <QThread>

#include <algorithm>
#include <utility>

namespace ketupaview::ui {

ImageLoadingController::ImageLoadingController(QObject *parent,
                                               ImageLoadingFileOperations operations)
    : QObject(parent)
    , operations_(withDefaultOperations(std::move(operations)))
    , prefetcher_(cache_, sourceRevisionReader(operations_.getRevision),
                  operations_.decodeForDisplay)
{
    sharperImages_.setOperations(pageDecodeOperations());
    threadPool_.setMaxThreadCount(3);
    imageThreadPool_.setMaxThreadCount(2);
    prefetcher_.setAdoptedHandler([this](const QString &cacheKey, ImageDecodeResult result) {
        deliverAdoptedPrefetch(cacheKey, std::move(result));
    });
}

ImageLoadingController::~ImageLoadingController()
{
    cancellation_->store(true, std::memory_order_release);
    // listings_ clears its own pools when it is destroyed.
    for (QThreadPool *pool : {&imageThreadPool_, &threadPool_}) {
        pool->clear();
    }
}

bool ImageLoadingController::shutdown(int timeoutMilliseconds)
{
    cancellation_->store(true, std::memory_order_release);
    for (const auto &running : runningDecodeCancellations_) {
        running.second->store(true, std::memory_order_release);
    }
    const QDeadlineTimer deadline(timeoutMilliseconds);
    bool stopped = prefetcher_.shutdown(deadline);
    for (QThreadPool *pool : {&imageThreadPool_, &threadPool_}) {
        pool->clear();
    }
    stopped = listings_.shutdown(deadline) && stopped;
    for (QThreadPool *pool : {&imageThreadPool_, &threadPool_}) {
        stopped = pool->waitForDone(deadline) && stopped;
    }
    return stopped;
}

void ImageLoadingController::requestImage(const ImageReference &source, bool resetSequence,
                                          bool autoOrientation, ImageReadyCallback callback,
                                          NavigationOperationId operationId)
{
    if (operationId == 0 && NavigationPerformance::enabled()) {
        operationId = NavigationPerformance::beginOperation();
    }
    const quint64 generation = beginImageLoad();
    const bool trace = NavigationPerformance::enabled();
    // No file system access here: the source revision is taken on a worker,
    // by the decode on a miss and by verifyCachedImage after a hit.
    const ImageReference imageSource = source;
    const QString cacheKey = DecodedImageCache::key(imageSource, autoOrientation,
                                                    maxArchiveImageEntryBytes_);
    // Adopt before cancelling, so a running prefetch of exactly this page
    // carries on and is not decoded a second time.
    const bool adoptPrefetch = !mayBeAnimatedSource(imageSource) && prefetcher_.adopt(cacheKey);
    const qint64 cacheLookupStarted = trace ? NavigationPerformance::nowNs() : 0;
    if (!mayBeAnimatedSource(imageSource)) {
        // A cache hit supersedes the queued request. Its owner must learn
        // that it is no longer current instead of waiting forever.
        if (cache_.object(cacheKey) != nullptr && !supersedeQueuedRequest(generation)) {
            updateImageActivity();
            callback(imageSource, {}, resetSequence, false);
            return;
        }
        // Looked up again: the superseded owner's callback may change the cache.
        if (const DecodedImageCache::Entry *cached = cache_.object(cacheKey)) {
            if (trace) {
                NavigationPerformance::record(operationId,
                                              NavigationPerfStage::ImageCacheLookup,
                                              cacheLookupStarted, 1, true);
                NavigationPerformance::instant(operationId,
                                               NavigationPerfStage::ImageCacheHit,
                                               cached->image.sizeInBytes());
            }
            ImageDecodeResult result;
            result.image = cached->image;
            result.format = imageFormatFromSource(imageSource);
            result.sourceRevision = cached->revision;
            result.sourceSize = cached->reducedFrom;
            result.reducedForDisplay = cached->reducedFrom.isValid();
            if (trace) {
                NavigationPerformance::instant(operationId,
                                               NavigationPerfStage::ImageReady,
                                               cached->image.sizeInBytes(), true);
            }
            if (adoptPrefetch) {
                // Already cached after all; the adopted prefetch is not needed.
                prefetcher_.cancelJob(cacheKey);
            }
            updateImageActivity();
            // Kept for verifyCachedImage, which may load the page again.
            PendingImageRequest verification{imageSource, false, autoOrientation, callback,
                                             operationId, generation, cacheKey,
                                             cached->revision, false,
                                             maxArchiveImageEntryBytes_, displayDecodeTarget_};
            QPointer<ImageLoadingController> guard(this);
            callback(withSourceRevision(imageSource, result.sourceRevision), std::move(result),
                     resetSequence, true);
            if (guard) {
                verifyCachedImage(std::move(verification));
            }
            return;
        }
    }
    if (trace) {
        NavigationPerformance::record(operationId, NavigationPerfStage::ImageCacheLookup,
                                      cacheLookupStarted, 0, false);
        NavigationPerformance::instant(operationId, NavigationPerfStage::ImageCacheMiss);
    }
    if (!adoptPrefetch) {
        // The page must be read while the user waits for it: prefetches would
        // share the storage with it (a slow network share most of all). They
        // start again around the page once it is shown.
        prefetcher_.cancel();
    }

    PendingImageRequest request{imageSource, resetSequence, autoOrientation,
                                std::move(callback), operationId, generation, cacheKey,
                                {}, listings_.pageFormats().isVideo(imageSource),
                                maxArchiveImageEntryBytes_, displayDecodeTarget_};
    if (adoptPrefetch) {
        if (!supersedeQueuedRequest(generation)) {
            updateImageActivity();
            request.callback(request.source, {}, request.resetSequence, false);
            return;
        }
        awaitedImageGeneration_ = generation;
        awaitedArchiveVideo_ = false;
        adoptedImageRequests_.push_back(std::move(request));
        updateImageActivity();
        return;
    }
    submitImageRequest(std::move(request));
}

bool ImageLoadingController::supersedeQueuedRequest(quint64 generation)
{
    if (!pendingImageRequest_) {
        return generation == imageGeneration_;
    }
    PendingImageRequest superseded = std::move(*pendingImageRequest_);
    pendingImageRequest_.reset();
    {
        NavigationPerformance::OperationScope supersededScope(superseded.operationId);
        superseded.callback(superseded.source, {}, superseded.resetSequence, false);
    }
    return generation == imageGeneration_;
}

void ImageLoadingController::deliverAdoptedPrefetch(const QString &cacheKey,
                                                    ImageDecodeResult result)
{
    const auto firstReady = std::stable_partition(
        adoptedImageRequests_.begin(), adoptedImageRequests_.end(),
        [&cacheKey](const PendingImageRequest &request) { return request.cacheKey != cacheKey; });
    std::vector<PendingImageRequest> ready(std::make_move_iterator(firstReady),
                                           std::make_move_iterator(adoptedImageRequests_.end()));
    adoptedImageRequests_.erase(firstReady, adoptedImageRequests_.end());
    QPointer<ImageLoadingController> guard(this);
    for (PendingImageRequest &request : ready) {
        if (!guard) {
            return;
        }
        const bool current = request.generation == imageGeneration_;
        if (current && result.image.isNull()) {
            // The prefetch failed, was cancelled or saw its source change:
            // decode normally, which also reports the real error.
            submitImageRequest(std::move(request));
            continue;
        }
        if (request.generation == awaitedImageGeneration_) {
            awaitedImageGeneration_ = 0;
            updateImageActivity();
        }
        NavigationPerformance::OperationScope operationScope(request.operationId);
        NavigationPerformance::instant(request.operationId, NavigationPerfStage::ImageReady,
                                       result.image.sizeInBytes(), !result.image.isNull());
        request.callback(withSourceRevision(request.source, result.sourceRevision),
                         current ? result : ImageDecodeResult{}, request.resetSequence,
                         current);
    }
}

void ImageLoadingController::submitImageRequest(PendingImageRequest request)
{
    if (activeImageRequestCount_ >= imageThreadPool_.maxThreadCount()) {
        // Keep only the newest queued foreground decode. Active work is logically
        // invalidated by its generation token and will not be displayed.
        if (pendingImageRequest_) {
            PendingImageRequest superseded = std::move(*pendingImageRequest_);
            pendingImageRequest_.reset();
            NavigationPerformance::OperationScope operationScope(superseded.operationId);
            superseded.callback(superseded.source, {}, superseded.resetSequence, false);
            if (pendingImageRequest_) {
                request.callback(request.source, {}, request.resetSequence, false);
                return;
            }
        }
        awaitedImageGeneration_ = request.generation;
        awaitedArchiveVideo_ = request.video && request.source.isArchiveEntry();
        pendingImageRequest_ = std::move(request);
        updateImageActivity();
        return;
    }
    awaitedImageGeneration_ = request.generation;
    awaitedArchiveVideo_ = request.video && request.source.isArchiveEntry();
    startImageRequest(std::move(request));
    updateImageActivity();
}

void ImageLoadingController::startImageRequest(PendingImageRequest request)
{
    ++activeImageRequestCount_;
    const ketupaview::CancellationFlag requestCancellation = ketupaview::makeCancellationFlag();
    runningDecodeCancellations_.emplace_back(request.generation, requestCancellation);
    const auto generationToken = imageGenerationToken_;
    PageDecodeRequest decode;
    decode.source = request.source;
    decode.autoOrientation = request.autoOrientation;
    decode.archiveLimitBytes = request.maxArchiveImageEntryBytes;
    // Animations play at full size, so they are never reduced.
    decode.display = mayBeAnimatedSource(request.source) ? DisplayDecodeTarget{}
                                                         : request.display;
    decode.video = request.video;
    decode.operationId = request.operationId;
    const quint64 workerGeneration = request.generation;
    PendingImageRequest completionRequest = std::move(request);
    const qint64 queuedAt = NavigationPerformance::enabled() ? NavigationPerformance::nowNs() : 0;
    QPointer<ImageLoadingController> guard(this);
    tasks_.run<ImageDecodeResult>(imageThreadPool_,
        [decode, generation = workerGeneration, generationToken, queuedAt,
         operations = pageDecodeOperations(), requestCancellation] {
            const ketupaview::CancellationScope requestScope(requestCancellation);
            NavigationPerformance::OperationScope operationScope(
                decode.operationId, NavigationPerfThread::ImageWorker);
            if (queuedAt > 0) {
                NavigationPerformance::record(decode.operationId,
                                              NavigationPerfStage::WorkerQueueWait, queuedAt);
            }
            return decodePageAtRevision(decode, operations, [&] {
                return detail::runIfGenerationCurrent(generationToken, generation, [] {});
            });
        },
        [guard, request = std::move(completionRequest), requestCancellation](
            ImageDecodeResult result) mutable {
            if (!guard) {
                return;
            }
            std::erase_if(guard->runningDecodeCancellations_,
                          [&requestCancellation](const auto &running) {
                              return running.second == requestCancellation;
                          });
            const bool current = request.generation == guard->imageGeneration_;
            NavigationPerformance::OperationScope operationScope(request.operationId);
            if (current && result.sourceRevision.valid && !result.image.isNull() &&
                !result.animated && !mayBeAnimatedSource(request.source)) {
                guard->cache_.insert(request.cacheKey, result.image, result.sourceRevision,
                                     result.reducedForDisplay ? result.sourceSize : QSize());
                if (!result.video) {
                    guard->prefetcher_.noteDecodedBytes(result.image.sizeInBytes());
                }
            }
            if (NavigationPerformance::enabled()) {
                if (result.workerCompletedAtNs > 0) {
                    NavigationPerformance::record(
                        request.operationId, NavigationPerfStage::ImageReady,
                        result.workerCompletedAtNs, result.image.sizeInBytes(),
                        !result.image.isNull());
                } else {
                    NavigationPerformance::instant(request.operationId,
                                                   NavigationPerfStage::ImageReady,
                                                   result.image.sizeInBytes(),
                                                   !result.image.isNull());
                }
            }
            if (request.generation == guard->awaitedImageGeneration_) {
                // Ended before the callback: it may block on a modal prompt
                // (archive password), which is not a loading wait. A request
                // it starts reports its own wait.
                guard->awaitedImageGeneration_ = 0;
                guard->updateImageActivity();
            }
            const CollectionRevision revision = result.sourceRevision;
            request.callback(withSourceRevision(request.source, revision), std::move(result),
                             request.resetSequence, current);
            if (!guard) {
                return;
            }
            --guard->activeImageRequestCount_;
            if (guard->pendingImageRequest_ &&
                guard->activeImageRequestCount_ < guard->imageThreadPool_.maxThreadCount()) {
                PendingImageRequest pending = std::move(*guard->pendingImageRequest_);
                guard->pendingImageRequest_.reset();
                if (pending.generation == guard->imageGeneration_) {
                    guard->startImageRequest(std::move(pending));
                }
            }
        });
}

void ImageLoadingController::requestArchiveListing(const QString &path,
                                                   ArchiveReadyCallback callback,
                                                   NavigationOperationId operationId,
                                                   CollectionRevision expectedRevision)
{
    listings_.requestArchiveListing(path, std::move(callback), operationId, expectedRevision);
}

void ImageLoadingController::requestFolderListing(const QString &path,
                                                  FolderReadyCallback callback,
                                                  NavigationOperationId operationId,
                                                  CollectionRevision expectedRevision)
{
    listings_.requestFolderListing(path, std::move(callback), operationId, expectedRevision);
}

void ImageLoadingController::requestCollectionRevision(const QString &path, CollectionKind kind,
                                                       RevisionReadyCallback callback,
                                                       NavigationOperationId operationId)
{
    listings_.requestCollectionRevision(path, kind, std::move(callback), operationId);
}

void ImageLoadingController::requestCollections(const ImageReference &source,
                                                CollectionsReadyCallback callback,
                                                NavigationOperationId operationId)
{
    listings_.requestCollections(source, std::move(callback), operationId);
}

void ImageLoadingController::requestOpenTarget(const QString &path,
                                               OpenTargetCallback callback)
{
    listings_.requestOpenTarget(path, std::move(callback));
}

void ImageLoadingController::setCollectionNavigationBusy(bool busy)
{
    if (busy && !collectionNavigationBusy_) {
        prefetcher_.cancel();
    }
    collectionNavigationBusy_ = busy;
    loadingActivity_.setCollectionNavigation(busy);
}

void ImageLoadingController::prefetchNeighbors(const ImageSequence &sequence,
                                               bool autoOrientation)
{
    if (collectionNavigationBusy_) {
        NavigationPerformance::instant(NavigationPerformance::currentOperation(),
                                       NavigationPerfStage::PrefetchSkippedBusy);
        return;
    }
    prefetcher_.prefetchAround(sequence, autoOrientation, maxArchiveImageEntryBytes_,
                               displayDecodeTarget_);
    prefetcher_.releaseDistantPages(sequence, autoOrientation, maxArchiveImageEntryBytes_);
}

bool ImageLoadingController::pageDecoded(const ImageReference &source, bool autoOrientation) const
{
    return cache_.object(DecodedImageCache::key(source, autoOrientation,
                                                maxArchiveImageEntryBytes_)) != nullptr;
}

void ImageLoadingController::requestSharperImage(
    const ImageReference &source, bool autoOrientation, QSize requiredSize,
    std::function<void(ImageDecodeResult)> callback)
{
    // Reduced as far as the required size allows, in whatever mode the
    // page was reduced; an empty size decodes the full image.
    const DisplayDecodeTarget target{requiredSize, ketupaview::ReducedDecoding::AllFormats};
    sharperImages_.request(source,
                           DecodedImageCache::key(source, autoOrientation,
                                                  maxArchiveImageEntryBytes_),
                           autoOrientation, maxArchiveImageEntryBytes_, target,
                           std::move(callback));
}

PageDecodeOperations ImageLoadingController::pageDecodeOperations() const
{
    return {sourceRevisionReader(operations_.getRevision), operations_.decodeForDisplay,
            operations_.loadVideo};
}

const QImage *ImageLoadingController::cachedImage(const ImageReference &source,
                                                  bool autoOrientation) const
{
    const DecodedImageCache::Entry *entry =
        cache_.object(DecodedImageCache::key(source, autoOrientation, maxArchiveImageEntryBytes_));
    return entry == nullptr ? nullptr : &entry->image;
}

void ImageLoadingController::cacheImage(const ImageReference &source, const QImage &image,
                                        bool autoOrientation,
                                        const CollectionRevision &revision)
{
    cache_.insert(DecodedImageCache::key(source, autoOrientation, maxArchiveImageEntryBytes_),
                  image, revision);
}

void ImageLoadingController::verifyCachedImage(PendingImageRequest request)
{
    const auto getRevision = sourceRevisionReader(operations_.getRevision);
    const ImageReference source = request.source;
    const NavigationOperationId operationId = request.operationId;
    tasks_.run<CollectionRevision>(threadPool_,
        [source, getRevision, operationId, trace = NavigationPerformance::enabled()] {
            NavigationPerformance::OperationScope operationScope(
                operationId, NavigationPerfThread::ImageWorker);
            const qint64 started = trace ? NavigationPerformance::nowNs() : 0;
            const CollectionRevision revision = imageSourceRevision(source, getRevision);
            if (trace) {
                NavigationPerformance::record(operationId,
                                              NavigationPerfStage::WorkerSourceRevision,
                                              started, revision.valid ? 1 : 0, revision.valid);
            }
            return revision;
        },
        [this, request = std::move(request)](CollectionRevision current) mutable {
            if (current == request.revision) {
                return;
            }
            // The source changed after its pixels were cached.
            NavigationPerformance::instant(request.operationId,
                                           NavigationPerfStage::ImageCacheStale);
            const DecodedImageCache::Entry *entry = cache_.object(request.cacheKey);
            if (entry != nullptr && entry->revision == request.revision) {
                cache_.remove(request.cacheKey);
            }
            if (request.generation != imageGeneration_) {
                return; // Another page was requested since; nothing shows the old one.
            }
            // Load the page again; its owner hears back a second time, with
            // the current pixels or the error.
            request.generation = beginImageLoad();
            request.revision = {};
            request.video = listings_.pageFormats().isVideo(request.source);
            submitImageRequest(std::move(request));
        });
}

LoadingActivity &ImageLoadingController::loadingActivity() noexcept
{
    return loadingActivity_;
}

int ImageLoadingController::pendingLoadCount() const noexcept
{
    return tasks_.pendingCount() + listings_.pendingCount() + prefetcher_.pendingCount() +
           sharperImages_.pendingCount();
}

bool ImageLoadingController::currentImageRequestPending() const noexcept
{
    return activeImageRequestCount_ > 0 || pendingImageRequest_.has_value() ||
           !adoptedImageRequests_.empty();
}

bool ImageLoadingController::waitForPendingLoads(int timeoutMilliseconds)
{
    QElapsedTimer timer;
    timer.start();
    while (pendingLoadCount() > 0 && timer.elapsed() < timeoutMilliseconds) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(1);
    }
    QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    return pendingLoadCount() == 0;
}

void ImageLoadingController::setCacheMaximumCostKiB(int costKiB)
{
    cache_.setMaximumCostKiB(costKiB);
}

int ImageLoadingController::cacheMaximumCostKiB() const noexcept
{
    return cache_.maximumCostKiB();
}

int ImageLoadingController::cacheCostKiB() const noexcept
{
    return cache_.costKiB();
}

void ImageLoadingController::setMaxArchiveImageEntryBytes(std::int64_t maxBytes) noexcept
{
    const std::int64_t updated = std::max<std::int64_t>(0, maxBytes);
    if (updated != maxArchiveImageEntryBytes_) {
        prefetcher_.cancel();
        maxArchiveImageEntryBytes_ = updated;
    }
}

quint64 ImageLoadingController::beginImageLoad()
{
    const quint64 generation = ++imageGeneration_;
    imageGenerationToken_->store(generation, std::memory_order_release);
    // Everything requested before is stale now: stop its running decodes and
    // adopted prefetches. Their owners still hear back, as not current.
    for (const auto &running : runningDecodeCancellations_) {
        running.second->store(true, std::memory_order_release);
    }
    runningDecodeCancellations_.clear();
    sharperImages_.cancel();
    for (const PendingImageRequest &adopted : adoptedImageRequests_) {
        prefetcher_.cancelJob(adopted.cacheKey);
    }
    return generation;
}

void ImageLoadingController::updateImageActivity()
{
    loadingActivity_.setImageLoading(awaitedImageGeneration_ != 0 &&
                                         awaitedImageGeneration_ == imageGeneration_,
                                     awaitedArchiveVideo_);
}

void ImageLoadingController::cancelCurrentImageRequest()
{
    (void)beginImageLoad();
    updateImageActivity();
    if (pendingImageRequest_) {
        PendingImageRequest cancelled = std::move(*pendingImageRequest_);
        pendingImageRequest_.reset();
        cancelled.callback(cancelled.source, {}, cancelled.resetSequence, false);
    }
}

ImageReference ImageLoadingController::withSourceRevision(ImageReference source,
                                                         const CollectionRevision &revision)
{
    if (revision.valid) {
        source.sourceSizeBytes = revision.sizeBytes;
        source.sourceModifiedTimeMs = revision.modifiedTimeMs;
    }
    return source;
}

void ImageLoadingController::setPageFormats(PageFormats formats)
{
    listings_.setPageFormats(std::move(formats));
}

const PageFormats &ImageLoadingController::pageFormats() const noexcept
{
    return listings_.pageFormats();
}

void ImageLoadingController::cancelQueuedArchiveListings() noexcept
{
    listings_.cancelQueuedArchiveListings();
}

void ImageLoadingController::cancelQueuedFolderListings() noexcept
{
    listings_.cancelQueuedFolderListings();
}

} // namespace ketupaview::ui
