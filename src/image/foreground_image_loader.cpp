#include "foreground_image_loader.h"

#include "image_load_generation.h"
#include "image_source_catalog.h"
#include "../performance/image_trace.h"
#include "../performance/navigation_trace_session.h"

#include <QPointer>

#include <algorithm>
#include <iterator>
#include <utility>

namespace ketupaview::ui {

ForegroundImageLoader::ForegroundImageLoader(DecodedImageCache &cache,
                                             ImagePrefetcher &prefetcher,
                                             SharperImageLoader &sharperImages,
                                             LoadingActivity &activity, QThreadPool &decodePool,
                                             QThreadPool &revisionPool,
                                             ketupaview::CancellationFlag shutdown,
                                             PageDecodeOperations operations,
                                             IsVideoPage isVideoPage)
    : cache_(cache)
    , prefetcher_(prefetcher)
    , sharperImages_(sharperImages)
    , activity_(activity)
    , decodePool_(decodePool)
    , revisionPool_(revisionPool)
    , operations_(std::move(operations))
    , isVideoPage_(std::move(isVideoPage))
    , tasks_(this, std::move(shutdown))
{
}

void ForegroundImageLoader::request(const ImageReference &source, bool resetSequence,
                                    bool autoOrientation, Callback callback,
                                    NavigationOperationId operationId,
                                    std::int64_t archiveLimitBytes,
                                    const DisplayDecodeTarget &display)
{
    if (operationId == 0 && NavigationPerformance::enabled()) {
        operationId = NavigationPerformance::beginOperation();
    }
    const quint64 generation = beginImageLoad();
    // No file system access here: the source revision is taken on a worker,
    // by the decode on a miss and by verifyCachedImage after a hit.
    PendingRequest request{source, resetSequence, autoOrientation, std::move(callback),
                           operationId, generation,
                           DecodedImageCache::key(source, autoOrientation, archiveLimitBytes),
                           {}, false, archiveLimitBytes, display};
    // Adopt before cancelling, so a running prefetch of exactly this page
    // carries on and is not decoded a second time.
    const bool adoptPrefetch = !mayBeAnimatedSource(source) && prefetcher_.adopt(request.cacheKey);
    const bool trace = NavigationPerformance::enabled();
    const qint64 cacheLookupStarted = trace ? NavigationPerformance::nowNs() : 0;
    if (!mayBeAnimatedSource(source) && deliverCached(request, adoptPrefetch, cacheLookupStarted)) {
        return;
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

    request.video = isVideoPage_(request.source);
    if (adoptPrefetch) {
        if (!supersedeQueuedRequest(generation)) {
            updateImageActivity();
            request.callback(request.source, {}, request.resetSequence, false);
            return;
        }
        awaitedImageGeneration_ = generation;
        awaitedArchiveVideo_ = false;
        adoptedRequests_.push_back(std::move(request));
        updateImageActivity();
        return;
    }
    submit(std::move(request));
}

bool ForegroundImageLoader::deliverCached(PendingRequest &request, bool adoptPrefetch,
                                          qint64 cacheLookupStarted)
{
    const bool trace = NavigationPerformance::enabled();
    // A cache hit supersedes the queued request. Its owner must learn that it
    // is no longer current instead of waiting forever.
    if (cache_.object(request.cacheKey) != nullptr &&
        !supersedeQueuedRequest(request.generation)) {
        updateImageActivity();
        request.callback(request.source, {}, request.resetSequence, false);
        return true;
    }
    // Looked up again: the superseded owner's callback may change the cache.
    const DecodedImageCache::Entry *cached = cache_.object(request.cacheKey);
    if (cached == nullptr) {
        return false;
    }
    if (trace) {
        NavigationPerformance::record(request.operationId, NavigationPerfStage::ImageCacheLookup,
                                      cacheLookupStarted, 1, true);
        NavigationPerformance::instant(request.operationId, NavigationPerfStage::ImageCacheHit,
                                       cached->image.sizeInBytes());
    }
    ImageDecodeResult result;
    result.image = cached->image;
    result.format = imageFormatFromSource(request.source);
    result.sourceRevision = cached->revision;
    result.sourceSize = cached->reducedFrom;
    result.reducedForDisplay = cached->reducedFrom.isValid();
    if (trace) {
        NavigationPerformance::instant(request.operationId, NavigationPerfStage::ImageReady,
                                       cached->image.sizeInBytes(), true);
    }
    if (adoptPrefetch) {
        // Already cached after all; the adopted prefetch is not needed.
        prefetcher_.cancelJob(request.cacheKey);
    }
    updateImageActivity();
    // Kept for verifyCachedImage, which may load the page again.
    PendingRequest verification = request;
    verification.resetSequence = false;
    verification.revision = cached->revision;
    QPointer<ForegroundImageLoader> guard(this);
    request.callback(withSourceRevision(request.source, result.sourceRevision),
                     std::move(result), request.resetSequence, true);
    if (guard) {
        verifyCachedImage(std::move(verification));
    }
    return true;
}

bool ForegroundImageLoader::supersedeQueuedRequest(quint64 generation)
{
    if (!pendingRequest_) {
        return generation == imageGeneration_;
    }
    PendingRequest superseded = std::move(*pendingRequest_);
    pendingRequest_.reset();
    {
        NavigationPerformance::OperationScope supersededScope(superseded.operationId);
        superseded.callback(superseded.source, {}, superseded.resetSequence, false);
    }
    return generation == imageGeneration_;
}

void ForegroundImageLoader::deliverAdoptedPrefetch(const QString &cacheKey,
                                                   ImageDecodeResult result)
{
    const auto firstReady = std::stable_partition(
        adoptedRequests_.begin(), adoptedRequests_.end(),
        [&cacheKey](const PendingRequest &request) { return request.cacheKey != cacheKey; });
    std::vector<PendingRequest> ready(std::make_move_iterator(firstReady),
                                      std::make_move_iterator(adoptedRequests_.end()));
    adoptedRequests_.erase(firstReady, adoptedRequests_.end());
    QPointer<ForegroundImageLoader> guard(this);
    for (PendingRequest &request : ready) {
        if (!guard) {
            return;
        }
        const bool current = request.generation == imageGeneration_;
        if (current && result.image.isNull()) {
            // The prefetch failed, was cancelled or saw its source change:
            // decode normally, which also reports the real error.
            submit(std::move(request));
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

void ForegroundImageLoader::submit(PendingRequest request)
{
    if (activeRequestCount_ >= decodePool_.maxThreadCount()) {
        // Keep only the newest queued foreground decode. Active work is logically
        // invalidated by its generation token and will not be displayed.
        if (pendingRequest_) {
            PendingRequest superseded = std::move(*pendingRequest_);
            pendingRequest_.reset();
            NavigationPerformance::OperationScope operationScope(superseded.operationId);
            superseded.callback(superseded.source, {}, superseded.resetSequence, false);
            if (pendingRequest_) {
                request.callback(request.source, {}, request.resetSequence, false);
                return;
            }
        }
        awaitedImageGeneration_ = request.generation;
        awaitedArchiveVideo_ = request.video && request.source.isArchiveEntry();
        pendingRequest_ = std::move(request);
        updateImageActivity();
        return;
    }
    awaitedImageGeneration_ = request.generation;
    awaitedArchiveVideo_ = request.video && request.source.isArchiveEntry();
    start(std::move(request));
    updateImageActivity();
}

void ForegroundImageLoader::start(PendingRequest request)
{
    ++activeRequestCount_;
    const ketupaview::CancellationFlag requestCancellation = ketupaview::makeCancellationFlag();
    runningDecodeCancellations_.emplace_back(request.generation, requestCancellation);
    PageDecodeRequest decode;
    decode.source = request.source;
    decode.autoOrientation = request.autoOrientation;
    decode.archiveLimitBytes = request.maxArchiveImageEntryBytes;
    // Animations play at full size, so they are never reduced.
    decode.display = mayBeAnimatedSource(request.source) ? DisplayDecodeTarget{}
                                                         : request.display;
    decode.video = request.video;
    decode.operationId = request.operationId;
    const qint64 queuedAt = NavigationPerformance::enabled() ? NavigationPerformance::nowNs() : 0;
    QPointer<ForegroundImageLoader> guard(this);
    tasks_.run<ImageDecodeResult>(decodePool_,
        [decode, generation = request.generation, generationToken = imageGenerationToken_,
         queuedAt, operations = operations_, requestCancellation] {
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
        [guard, request = std::move(request), requestCancellation](
            ImageDecodeResult result) mutable {
            if (!guard) {
                return;
            }
            std::erase_if(guard->runningDecodeCancellations_,
                          [&requestCancellation](const auto &running) {
                              return running.second == requestCancellation;
                          });
            guard->finishDecode(std::move(request), std::move(result));
        });
}

void ForegroundImageLoader::finishDecode(PendingRequest request, ImageDecodeResult result)
{
    const bool current = request.generation == imageGeneration_;
    NavigationPerformance::OperationScope operationScope(request.operationId);
    if (current && result.sourceRevision.valid && !result.image.isNull() && !result.animated &&
        !mayBeAnimatedSource(request.source)) {
        cache_.insert(request.cacheKey, result.image, result.sourceRevision,
                      result.reducedForDisplay ? result.sourceSize : QSize());
        if (!result.video) {
            prefetcher_.noteDecodedBytes(result.image.sizeInBytes());
        }
    }
    if (NavigationPerformance::enabled()) {
        if (result.workerCompletedAtNs > 0) {
            NavigationPerformance::record(request.operationId, NavigationPerfStage::ImageReady,
                                          result.workerCompletedAtNs, result.image.sizeInBytes(),
                                          !result.image.isNull());
        } else {
            NavigationPerformance::instant(request.operationId, NavigationPerfStage::ImageReady,
                                           result.image.sizeInBytes(), !result.image.isNull());
        }
    }
    if (request.generation == awaitedImageGeneration_) {
        // Ended before the callback: it may block on a modal prompt (archive
        // password), which is not a loading wait. A request it starts reports
        // its own wait.
        awaitedImageGeneration_ = 0;
        updateImageActivity();
    }
    const CollectionRevision revision = result.sourceRevision;
    QPointer<ForegroundImageLoader> guard(this);
    request.callback(withSourceRevision(request.source, revision), std::move(result),
                     request.resetSequence, current);
    if (!guard) {
        return; // The callback destroyed the loader's owner.
    }
    --activeRequestCount_;
    if (pendingRequest_ && activeRequestCount_ < decodePool_.maxThreadCount()) {
        PendingRequest pending = std::move(*pendingRequest_);
        pendingRequest_.reset();
        if (pending.generation == imageGeneration_) {
            start(std::move(pending));
        }
    }
}

void ForegroundImageLoader::verifyCachedImage(PendingRequest request)
{
    const auto getRevision = operations_.revision;
    const ImageReference source = request.source;
    const NavigationOperationId operationId = request.operationId;
    tasks_.run<CollectionRevision>(revisionPool_,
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
            request.video = isVideoPage_(request.source);
            submit(std::move(request));
        });
}

quint64 ForegroundImageLoader::beginImageLoad()
{
    const quint64 generation = ++imageGeneration_;
    imageGenerationToken_->store(generation, std::memory_order_release);
    // Everything requested before is stale now: stop its running decodes and
    // adopted prefetches. Their owners still hear back, as not current.
    stopRunningDecodes();
    runningDecodeCancellations_.clear();
    sharperImages_.cancel();
    for (const PendingRequest &adopted : adoptedRequests_) {
        prefetcher_.cancelJob(adopted.cacheKey);
    }
    return generation;
}

void ForegroundImageLoader::stopRunningDecodes() noexcept
{
    for (const auto &running : runningDecodeCancellations_) {
        running.second->store(true, std::memory_order_release);
    }
}

void ForegroundImageLoader::updateImageActivity()
{
    activity_.setImageLoading(awaitedImageGeneration_ != 0 &&
                                  awaitedImageGeneration_ == imageGeneration_,
                              awaitedArchiveVideo_);
}

void ForegroundImageLoader::cancelCurrent()
{
    (void)beginImageLoad();
    updateImageActivity();
    if (pendingRequest_) {
        PendingRequest cancelled = std::move(*pendingRequest_);
        pendingRequest_.reset();
        cancelled.callback(cancelled.source, {}, cancelled.resetSequence, false);
    }
}

bool ForegroundImageLoader::requestPending() const noexcept
{
    return activeRequestCount_ > 0 || pendingRequest_.has_value() || !adoptedRequests_.empty();
}

ImageReference ForegroundImageLoader::withSourceRevision(ImageReference source,
                                                         const CollectionRevision &revision)
{
    if (revision.valid) {
        source.sourceSizeBytes = revision.sizeBytes;
        source.sourceModifiedTimeMs = revision.modifiedTimeMs;
    }
    return source;
}

} // namespace ketupaview::ui
