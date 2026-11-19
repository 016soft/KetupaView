#include "image_prefetcher.h"

#include "background_task.h"
#include "../performance/image_trace.h"
#include "../performance/navigation_performance.h"

#include <algorithm>
#include <utility>
#include <vector>

namespace ketupaview::ui {

ImagePrefetcher::ImagePrefetcher(DecodedImageCache &cache, ArchiveRevision archiveRevision,
                                 Decode decode)
    : cache_(cache)
    , archiveRevision_(std::move(archiveRevision))
    , decode_(std::move(decode))
{
    pool_.setMaxThreadCount(settings_.threads);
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

void ImagePrefetcher::setSettings(const Settings &settings)
{
    settings_.pagesAhead = std::clamp(settings.pagesAhead, 0, ketupaview::MaximumPrefetchPagesAhead);
    settings_.threads = std::clamp(settings.threads, 1, ketupaview::MaximumPrefetchThreads);
    settings_.memoryPercent = std::clamp(settings.memoryPercent,
                                         ketupaview::MinimumPrefetchMemoryPercent,
                                         ketupaview::MaximumPrefetchMemoryPercent);
    settings_.keepOnlyNearbyPages = settings.keepOnlyNearbyPages;
    pool_.setMaxThreadCount(settings_.threads);
    if (settings_.pagesAhead == 0) {
        cancel();
    }
}

const ImagePrefetcher::Settings &ImagePrefetcher::settings() const noexcept
{
    return settings_;
}

void ImagePrefetcher::updateDirection(const ImageSequence &sequence) noexcept
{
    const std::size_t index = sequence.currentIndex();
    if (sequence.count() == lastCount_ && index != lastIndex_) {
        direction_ = index > lastIndex_ ? 1 : -1;
    }
    lastIndex_ = index;
    lastCount_ = sequence.count();
}

void ImagePrefetcher::prefetchAround(const ImageSequence &sequence, bool autoOrientation,
                                     std::int64_t archiveLimitBytes,
                                     const DisplayDecodeTarget &display)
{
    if (!sequence.hasCurrent()) {
        return;
    }
    // Followed with prefetching off too: releaseDistantPages() uses it.
    updateDirection(sequence);
    if (settings_.pagesAhead == 0) {
        return;
    }
    const NavigationOperationId operationId = NavigationPerformance::currentOperation();

    // Candidate pages, nearest first: the next page ahead, the page behind,
    // then the rest ahead.
    std::vector<ImageReference> candidates;
    ImageSequence ahead = sequence;
    ImageSequence behind = sequence;
    const auto step = [](ImageSequence &cursor, int direction) {
        return direction > 0 ? cursor.next() : cursor.previous();
    };
    for (int page = 0; page < settings_.pagesAhead; ++page) {
        if (!step(ahead, direction_)) {
            break;
        }
        candidates.push_back(ahead.currentPage());
        if (page == 0 && step(behind, -direction_)) {
            candidates.push_back(behind.currentPage());
        }
    }
    if (candidates.empty() && step(behind, -direction_)) {
        candidates.push_back(behind.currentPage());
    }

    const qint64 budgetBytes =
        static_cast<qint64>(cache_.maximumCostKiB()) * 1024 * settings_.memoryPercent / 100;
    qint64 plannedBytes = 0;
    QSet<QString> window;
    std::vector<std::pair<ImageReference, QString>> missing;
    for (const ImageReference &page : candidates) {
        if (averageDecodedBytes_ <= 0 && window.size() >= PagesWithoutEstimate) {
            break;
        }
        const QString cacheKey = DecodedImageCache::key(page, autoOrientation, archiveLimitBytes);
        const DecodedImageCache::Entry *cached = cache_.object(cacheKey);
        const qint64 bytes = cached != nullptr ? cached->image.sizeInBytes()
                                               : averageDecodedBytes_;
        // The nearest page is always worth trying; the rest must fit.
        if (!window.isEmpty() && plannedBytes + bytes > budgetBytes) {
            break;
        }
        plannedBytes += bytes;
        window.insert(cacheKey);
        if (cached == nullptr) {
            missing.emplace_back(page, cacheKey);
        } else {
            NavigationPerformance::instant(operationId,
                                           NavigationPerfStage::PrefetchSkippedCached);
        }
    }
    window_ = std::move(window);
    NavigationPerformance::instant(operationId, NavigationPerfStage::PrefetchWindowPages,
                                   window_.size());
    NavigationPerformance::instant(operationId, NavigationPerfStage::PrefetchWindowBytes,
                                   plannedBytes);
    cancelOutsideWindow();
    for (const auto &[page, cacheKey] : missing) {
        prefetch(page, cacheKey, autoOrientation, archiveLimitBytes, display);
    }
}

void ImagePrefetcher::cancelOutsideWindow()
{
    for (auto it = inFlight_.cbegin(); it != inFlight_.cend(); ++it) {
        const std::shared_ptr<Job> &job = it.value();
        if (job->adopted || window_.contains(it.key()) ||
            job->cancellation->load(std::memory_order_acquire)) {
            continue;
        }
        job->cancellation->store(true, std::memory_order_release);
        NavigationPerformance::instant(NavigationPerformance::currentOperation(),
                                       NavigationPerfStage::PrefetchOutsideWindowCancelled);
    }
}

void ImagePrefetcher::releaseDistantPages(const ImageSequence &sequence, bool autoOrientation,
                                          std::int64_t archiveLimitBytes)
{
    if (!settings_.keepOnlyNearbyPages || !sequence.hasCurrent()) {
        return;
    }
    QSet<QString> kept{
        DecodedImageCache::key(sequence.currentPage(), autoOrientation, archiveLimitBytes)};
    const auto keep = [&](int direction, int pages) {
        ImageSequence cursor = sequence;
        for (int page = 0; page < pages; ++page) {
            if (!(direction > 0 ? cursor.next() : cursor.previous())) {
                break;
            }
            kept.insert(
                DecodedImageCache::key(cursor.currentPage(), autoOrientation, archiveLimitBytes));
        }
    };
    keep(direction_, std::max(settings_.pagesAhead, 1));
    keep(-direction_, PagesKeptBehind);
    cache_.retainOnly(kept);
}

void ImagePrefetcher::releaseAllButCurrent(const ImageSequence &sequence, bool autoOrientation,
                                           std::int64_t archiveLimitBytes)
{
    cancel();
    QSet<QString> kept;
    if (sequence.hasCurrent()) {
        kept.insert(
            DecodedImageCache::key(sequence.currentPage(), autoOrientation, archiveLimitBytes));
    }
    cache_.retainOnly(kept);
}

void ImagePrefetcher::setAdoptedHandler(AdoptedHandler handler)
{
    adoptedHandler_ = std::move(handler);
}

void ImagePrefetcher::cancel() noexcept
{
    window_.clear();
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
    if (!job->started->load(std::memory_order_acquire)) {
        job->cancellation->store(true, std::memory_order_release);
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

void ImagePrefetcher::noteDecodedBytes(qint64 bytes) noexcept
{
    if (bytes <= 0) {
        return;
    }
    // Weighted towards recent pages: the sizes within a collection are
    // usually similar, and a new collection should take over quickly.
    averageDecodedBytes_ = averageDecodedBytes_ <= 0 ? bytes
                                                     : (averageDecodedBytes_ * 3 + bytes) / 4;
}

int ImagePrefetcher::pendingCount() const noexcept
{
    return pending_;
}

void ImagePrefetcher::prefetch(const ImageReference &source, const QString &cacheKey,
                               bool autoOrientation, std::int64_t archiveLimitBytes,
                               const DisplayDecodeTarget &display)
{
    const NavigationOperationId operationId = NavigationPerformance::currentOperation();
    const bool trace = NavigationPerformance::enabled();
    // The source revision is taken by the job, off the GUI thread. A page
    // already cached is not prefetched again; showing it verifies it.
    if (source.containerPath.empty()) {
        return;
    }
    if (mayBeAnimatedSource(source)) {
        NavigationPerformance::instant(operationId,
                                       NavigationPerfStage::PrefetchSkippedAnimated);
        return;
    }
    if (const std::shared_ptr<Job> running = inFlight_.value(cacheKey);
        running && !running->cancellation->load(std::memory_order_acquire)) {
        NavigationPerformance::instant(operationId, NavigationPerfStage::PrefetchSkippedLimit,
                                       inFlight_.size());
        return;
    }

    // A cancelled job for the same page may still be finishing; its
    // completion sees it was replaced and leaves the new one alone.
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
        [source, autoOrientation, archiveLimitBytes, display, operationId, trace, queuedAt,
         archiveRevision, decode, jobCancellation, jobStarted = job->started,
         cancellation = cancellation_] {
            const ketupaview::CancellationScope cancellationScope(cancellation);
            const ketupaview::CancellationScope jobScope(jobCancellation);
            NavigationPerformance::OperationScope operationScope(
                operationId, NavigationPerfThread::PrefetchWorker);
            if (trace) {
                NavigationPerformance::record(operationId, NavigationPerfStage::WorkerQueueWait,
                                              queuedAt);
            }
            ImageDecodeResult result;
            // Skip a job cancelled while it waited for a worker.
            if (ketupaview::cancellationRequested()) {
                if (trace) {
                    NavigationPerformance::instant(operationId,
                                                   NavigationPerfStage::PrefetchCancelled);
                }
                return result;
            }
            jobStarted->store(true, std::memory_order_release);
            const qint64 started = trace ? NavigationPerformance::nowNs() : 0;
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
            if (!ketupaview::cancellationRequested()) {
                result = decode(revisedSource, autoOrientation, archiveLimitBytes, display);
            }
            if (trace) {
                traceDecodedImage(operationId, decodedImageFacts(result, source));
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
                noteDecodedBytes(result.image.sizeInBytes());
                cache_.insert(cacheKey, result.image, result.sourceRevision,
                              result.reducedForDisplay ? result.sourceSize : QSize());
            }
            if (job->adopted && adoptedHandler_) {
                adoptedHandler_(cacheKey, std::move(result));
            }
        });
}

} // namespace ketupaview::ui
