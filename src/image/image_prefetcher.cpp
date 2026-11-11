#include "image_prefetcher.h"

#include "background_task.h"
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
    pool_.clear();
}

bool ImagePrefetcher::shutdown(QDeadlineTimer deadline)
{
    cancellation_->store(true, std::memory_order_release);
    pool_.clear();
    return pool_.waitForDone(deadline);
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

void ImagePrefetcher::setAdoptedHandler(AdoptedHandler handler)
{
    adoptedHandler_ = std::move(handler);
}

void ImagePrefetcher::cancel() noexcept
{
    for (const std::shared_ptr<Job> &job : std::as_const(inFlight_)) {
        if (!job->adopted) {
            job->cancellation->store(true, std::memory_order_release);
        }
    }
}

bool ImagePrefetcher::adopt(const QString &cacheKey)
{
    const std::shared_ptr<Job> job = inFlight_.value(cacheKey);
    if (!job || job->cancellation->load(std::memory_order_acquire)) {
        return false;
    }
    job->adopted = true;
    return true;
}

void ImagePrefetcher::cancelJob(const QString &cacheKey) noexcept
{
    if (const std::shared_ptr<Job> job = inFlight_.value(cacheKey)) {
        job->cancellation->store(true, std::memory_order_release);
    }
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
    // The source revision is taken by the job, off the GUI thread. A page
    // already cached is not prefetched again; showing it verifies it.
    const QString cacheKey = DecodedImageCache::key(source, autoOrientation, archiveLimitBytes);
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

    const auto job = std::make_shared<Job>();
    inFlight_.insert(cacheKey, job);
    ++pending_;
    const auto archiveRevision = archiveRevision_;
    const auto decode = decode_;
    const ketupaview::CancellationFlag jobCancellation = job->cancellation;
    const qint64 queuedAt = trace ? NavigationPerformance::nowNs() : 0;
    if (trace) {
        NavigationPerformance::instant(operationId, NavigationPerfStage::PrefetchQueued);
    }
    startBackgroundTask<ImageDecodeResult>(this, pool_,
        [source, autoOrientation, archiveLimitBytes, operationId, trace, queuedAt,
         archiveRevision, decode, jobCancellation, cancellation = cancellation_] {
            const ketupaview::CancellationScope cancellationScope(cancellation);
            const ketupaview::CancellationScope jobScope(jobCancellation);
            NavigationPerformance::OperationScope operationScope(
                operationId, NavigationPerfThread::PrefetchWorker);
            if (trace) {
                NavigationPerformance::record(operationId, NavigationPerfStage::WorkerQueueWait,
                                              queuedAt);
            }
            const qint64 started = trace ? NavigationPerformance::nowNs() : 0;
            ImageDecodeResult result;
            const qint64 revisionStarted = trace ? NavigationPerformance::nowNs() : 0;
            const CollectionRevision revision = imageSourceRevision(source, archiveRevision);
            if (trace) {
                NavigationPerformance::record(operationId, NavigationPerfStage::PrefetchRevision,
                                              revisionStarted, revision.valid ? 1 : 0,
                                              revision.valid);
            }
            ImageReference revisedSource = source;
            if (revision.valid) {
                revisedSource.sourceSizeBytes = revision.sizeBytes;
                revisedSource.sourceModifiedTimeMs = revision.modifiedTimeMs;
            }
            const qint64 decodeStarted = trace ? NavigationPerformance::nowNs() : 0;
            // Skip a job cancelled while it waited for the worker.
            if (!ketupaview::cancellationRequested()) {
                result = decode(revisedSource, autoOrientation, archiveLimitBytes);
            }
            if (trace) {
                NavigationPerformance::record(operationId,
                                              NavigationPerfStage::PrefetchDecode,
                                              decodeStarted, result.image.sizeInBytes(),
                                              !result.image.isNull());
            }
            if (trace && ketupaview::cancellationRequested()) {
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
            result.sourceRevision = revision;
            if (trace) {
                NavigationPerformance::record(operationId,
                                              NavigationPerfStage::PrefetchFinished, started,
                                              result.image.sizeInBytes(),
                                              !result.image.isNull());
            }
            return result;
        },
        [this, cacheKey, job](ImageDecodeResult result) {
            --pending_;
            if (inFlight_.value(cacheKey) == job) {
                inFlight_.remove(cacheKey);
            }
            const bool cancelled = job->cancellation->load(std::memory_order_acquire);
            if (cancelled) {
                result = {};
            } else if (result.sourceRevision.valid && !result.image.isNull()) {
                cache_.insert(cacheKey, result.image, result.sourceRevision);
            }
            if (job->adopted && adoptedHandler_) {
                adoptedHandler_(cacheKey, std::move(result));
            }
        });
}

} // namespace ketupaview::ui
