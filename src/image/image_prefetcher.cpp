#include "image_prefetcher.h"

#include "background_task.h"
#include "image_load_generation.h"
#include "../performance/navigation_performance.h"

#include <utility>

namespace ketupaview::ui {

ImagePrefetcher::ImagePrefetcher(DecodedImageCache &cache, ArchiveRevision archiveRevision,
                                 Decode decode)
    : cache_(cache)
    , archiveRevision_(std::move(archiveRevision))
    , decode_(std::move(decode))
{
    pool_.setMaxThreadCount(1);
}

ImagePrefetcher::~ImagePrefetcher()
{
    cancellation_->store(true, std::memory_order_release);
}

void ImagePrefetcher::prefetchNeighbors(const ImageSequence &sequence, bool autoOrientation,
                                        std::int64_t archiveLimitBytes)
{
    if (!sequence.hasCurrent()) {
        return;
    }
    ImageSequence previous = sequence;
    if (previous.previous()) {
        prefetch(previous.currentPage(), autoOrientation, archiveLimitBytes);
    }
    ImageSequence next = sequence;
    if (next.next()) {
        prefetch(next.currentPage(), autoOrientation, archiveLimitBytes);
    }
}

void ImagePrefetcher::cancel() noexcept
{
    const quint64 generation = ++generation_;
    generationToken_->store(generation, std::memory_order_release);
}

int ImagePrefetcher::pendingCount() const noexcept
{
    return pending_;
}

void ImagePrefetcher::prefetch(const ImageReference &source, bool autoOrientation,
                               std::int64_t archiveLimitBytes)
{
    const NavigationOperationId operationId = NavigationPerformance::currentOperation();
    const bool trace = NavigationPerformance::enabled();
    const qint64 revisionStarted = trace ? NavigationPerformance::nowNs() : 0;
    const CollectionRevision revision = imageSourceRevision(source, archiveRevision_);
    if (trace) {
        NavigationPerformance::record(operationId, NavigationPerfStage::PrefetchRevision,
                                      revisionStarted, revision.valid ? 1 : 0,
                                      revision.valid);
    }
    const QString cacheKey =
        DecodedImageCache::key(source, autoOrientation, archiveLimitBytes, revision);
    if (source.containerPath.empty()) {
        return;
    }
    if (mayBeAnimatedSource(source)) {
        NavigationPerformance::instant(operationId,
                                       NavigationPerfStage::PrefetchSkippedAnimated);
        return;
    }
    if (cache_.object(cacheKey) != nullptr) {
        NavigationPerformance::instant(operationId,
                                       NavigationPerfStage::PrefetchSkippedCached);
        return;
    }
    if (inFlight_.contains(cacheKey) || inFlight_.size() >= MaxInFlight) {
        NavigationPerformance::instant(operationId,
                                       NavigationPerfStage::PrefetchSkippedLimit,
                                       inFlight_.size());
        return;
    }

    inFlight_.insert(cacheKey);
    ++pending_;
    const auto archiveRevision = archiveRevision_;
    const auto decode = decode_;
    const quint64 generation = generation_;
    const auto generationToken = generationToken_;
    const qint64 queuedAt = trace ? NavigationPerformance::nowNs() : 0;
    if (trace) {
        NavigationPerformance::instant(operationId, NavigationPerfStage::PrefetchQueued);
    }
    startBackgroundTask<ImageDecodeResult>(this, pool_,
        [source, autoOrientation, archiveLimitBytes, operationId, trace, revision, queuedAt,
         archiveRevision, decode, generation, generationToken,
         cancellation = cancellation_] {
            const ketupaview::CancellationScope cancellationScope(cancellation);
            NavigationPerformance::OperationScope operationScope(
                operationId, NavigationPerfThread::PrefetchWorker);
            if (trace) {
                NavigationPerformance::record(operationId, NavigationPerfStage::WorkerQueueWait,
                                              queuedAt);
            }
            const qint64 started = trace ? NavigationPerformance::nowNs() : 0;
            ImageDecodeResult result;
            const qint64 decodeStarted = trace ? NavigationPerformance::nowNs() : 0;
            detail::runIfGenerationCurrent(
                generationToken, generation,
                [&] { result = decode(source, autoOrientation, archiveLimitBytes); });
            if (trace) {
                NavigationPerformance::record(operationId,
                                              NavigationPerfStage::PrefetchDecode,
                                              decodeStarted, result.image.sizeInBytes(),
                                              !result.image.isNull());
            }
            if (trace && generationToken->load(std::memory_order_acquire) != generation) {
                NavigationPerformance::instant(operationId,
                                               NavigationPerfStage::PrefetchCancelled);
            }
            if (!result.image.isNull() && revision.valid) {
                const qint64 verificationStarted = trace ? NavigationPerformance::nowNs() : 0;
                const CollectionRevision after = imageSourceRevision(source, archiveRevision);
                if (trace) {
                    NavigationPerformance::record(
                        operationId, NavigationPerfStage::PrefetchWorkerRevision,
                        verificationStarted, after.valid ? 1 : 0, after.valid);
                }
                if (after != revision) {
                    result.image = {};
                }
            }
            if (trace) {
                NavigationPerformance::record(operationId,
                                              NavigationPerfStage::PrefetchFinished, started,
                                              result.image.sizeInBytes(),
                                              !result.image.isNull());
            }
            return result;
        },
        [this, cacheKey, generation, revisionValid = revision.valid](ImageDecodeResult result) {
            --pending_;
            inFlight_.remove(cacheKey);
            if (generation == generation_ && revisionValid && !result.image.isNull()) {
                cache_.insert(cacheKey, result.image);
            }
        });
}

} // namespace ketupaview::ui
