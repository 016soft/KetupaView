#include "image_loading_controller.h"

#include "background_task.h"
#include "image_load_generation.h"
#include "image_source_catalog.h"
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
namespace {

void reportGuiThreadFileOperation(const char *operation)
{
    qFatal("KetupaView file operation '%s' ran on the GUI thread", operation);
}

std::atomic<WorkerThreadViolationHandler> workerThreadViolationHandler{
    reportGuiThreadFileOperation};

#ifdef KETUPAVIEW_CHECK_WORKER_THREAD_IO
template <typename Function>
void addWorkerThreadCheck(Function &function, const char *name)
{
    if (!function) {
        return;
    }
    function = [inner = std::move(function), name](auto &&...arguments) {
        const QCoreApplication *application = QCoreApplication::instance();
        if (application != nullptr && QThread::currentThread() == application->thread()) {
            workerThreadViolationHandler.load()(name);
        }
        return inner(std::forward<decltype(arguments)>(arguments)...);
    };
}
#endif

// Fills in the production file operations; tests inject their own.
ImageLoadingFileOperations withDefaultOperations(ImageLoadingFileOperations operations)
{
    if (!operations.listFolder) {
        operations.listFolder = folderImages;
    }
    if (!operations.listArchive) {
        operations.listArchive = ketupaview::archive::listImages;
    }
    if (!operations.getRevision) {
        operations.getRevision = collectionRevision;
    }
    if (!operations.decode) {
        operations.decode = decodeImage;
    }
    if (!operations.loadVideo) {
        operations.loadVideo = [](const ImageReference &source, std::int64_t maxBytes) {
            return loadVideoPage(source, maxBytes);
        };
    }
    if (!operations.inspectOpenTarget) {
        operations.inspectOpenTarget = inspectOpenTarget;
    }
    return withWorkerThreadChecks(std::move(operations));
}

// Image sources and archives have revisions that do not depend on the page
// suffixes; the prefetcher and image requests only ask for those.
std::function<CollectionRevision(const QString &, CollectionKind)> sourceRevisionReader(
    std::function<CollectionRevision(const QString &, CollectionKind, const QStringList &)>
        getRevision)
{
    return [getRevision = std::move(getRevision)](const QString &path, CollectionKind kind) {
        return getRevision(path, kind, {});
    };
}

} // namespace

bool workerThreadChecksEnabled() noexcept
{
#ifdef KETUPAVIEW_CHECK_WORKER_THREAD_IO
    return true;
#else
    return false;
#endif
}

WorkerThreadViolationHandler setWorkerThreadViolationHandler(
    WorkerThreadViolationHandler handler) noexcept
{
    return workerThreadViolationHandler.exchange(handler != nullptr
                                                     ? handler
                                                     : reportGuiThreadFileOperation);
}

ImageLoadingFileOperations withWorkerThreadChecks(ImageLoadingFileOperations operations)
{
#ifdef KETUPAVIEW_CHECK_WORKER_THREAD_IO
    addWorkerThreadCheck(operations.collectionDiscovery.enumerateDirectory,
                         "enumerateDirectory");
    addWorkerThreadCheck(operations.listFolder, "listFolder");
    addWorkerThreadCheck(operations.listArchive, "listArchive");
    addWorkerThreadCheck(operations.getRevision, "getRevision");
    addWorkerThreadCheck(operations.decode, "decode");
    addWorkerThreadCheck(operations.loadVideo, "loadVideo");
    addWorkerThreadCheck(operations.inspectOpenTarget, "inspectOpenTarget");
#endif
    return operations;
}

ImageLoadingController::ImageLoadingController(QObject *parent,
                                               ImageLoadingFileOperations operations)
    : QObject(parent)
    , operations_(withDefaultOperations(std::move(operations)))
    , pageFormats_(pageFormatsFor(videoPlaybackAvailable()))
    , prefetcher_(cache_, sourceRevisionReader(operations_.getRevision), operations_.decode)
{
    pageFormats_.revision = 1;
    threadPool_.setMaxThreadCount(3);
    imageThreadPool_.setMaxThreadCount(2);
    archiveThreadPool_.setMaxThreadCount(ListingWorkerCount);
    folderThreadPool_.setMaxThreadCount(ListingWorkerCount);
    prefetcher_.setAdoptedHandler([this](const QString &cacheKey, ImageDecodeResult result) {
        deliverAdoptedPrefetch(cacheKey, std::move(result));
    });
}

ImageLoadingController::~ImageLoadingController()
{
    cancellation_->store(true, std::memory_order_release);
    for (QThreadPool *pool : {&imageThreadPool_, &archiveThreadPool_, &folderThreadPool_,
                              &threadPool_}) {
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
    for (QThreadPool *pool : {&imageThreadPool_, &archiveThreadPool_, &folderThreadPool_,
                              &threadPool_}) {
        pool->clear();
    }
    for (QThreadPool *pool : {&imageThreadPool_, &archiveThreadPool_, &folderThreadPool_,
                              &threadPool_}) {
        stopped = pool->waitForDone(deadline) && stopped;
    }
    return stopped;
}

template <typename Result, typename Worker, typename Completion>
void ImageLoadingController::runAsync(QThreadPool &pool, Worker worker, Completion completion)
{
    ++pendingLoads_;
    startBackgroundTask<Result>(this, pool,
                                [cancellation = cancellation_,
                                 worker = std::move(worker)]() mutable {
                                    const ketupaview::CancellationScope scope(cancellation);
                                    return worker();
                                },
                                [this, completion = std::move(completion)](Result result) mutable {
                                    --pendingLoads_;
                                    completion(std::move(result));
                                });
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
    prefetcher_.cancel();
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
                                             maxArchiveImageEntryBytes_};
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

    PendingImageRequest request{imageSource, resetSequence, autoOrientation,
                                std::move(callback), operationId, generation, cacheKey,
                                {}, pageFormats_.isVideo(imageSource),
                                maxArchiveImageEntryBytes_};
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
    const auto getRevision = sourceRevisionReader(operations_.getRevision);
    const auto decode = operations_.decode;
    const auto loadVideo = operations_.loadVideo;
    const bool workerVideo = request.video;
    const ImageReference workerSource = request.source;
    const quint64 workerGeneration = request.generation;
    const bool workerAutoOrientation = request.autoOrientation;
    const std::int64_t workerArchiveLimit = request.maxArchiveImageEntryBytes;
    const NavigationOperationId workerOperationId = request.operationId;
    PendingImageRequest completionRequest = std::move(request);
    const bool trace = NavigationPerformance::enabled();
    const qint64 queuedAt = trace ? NavigationPerformance::nowNs() : 0;
    QPointer<ImageLoadingController> guard(this);
    runAsync<ImageDecodeResult>(imageThreadPool_,
        [source = workerSource, generation = workerGeneration, generationToken,
         autoOrientation = workerAutoOrientation,
         maxArchiveImageEntryBytes = workerArchiveLimit,
         operationId = workerOperationId, queuedAt, trace = NavigationPerformance::enabled(),
         getRevision, decode, loadVideo, video = workerVideo, requestCancellation] {
            const ketupaview::CancellationScope requestScope(requestCancellation);
            NavigationPerformance::OperationScope operationScope(
                operationId, NavigationPerfThread::ImageWorker);
            if (trace) {
                NavigationPerformance::record(operationId, NavigationPerfStage::WorkerQueueWait,
                                              queuedAt);
            }
            ImageDecodeResult result;
            // The revision the pixels belong to, taken before reading them;
            // the decoder also checks archive members against it.
            const qint64 revisionStarted = trace ? NavigationPerformance::nowNs() : 0;
            const CollectionRevision revision = imageSourceRevision(source, getRevision);
            if (trace) {
                NavigationPerformance::record(operationId,
                                              NavigationPerfStage::WorkerSourceRevision,
                                              revisionStarted, revision.valid ? 1 : 0,
                                              revision.valid);
            }
            const ImageReference revisedSource = withSourceRevision(source, revision);
            const qint64 decodeStarted = trace ? NavigationPerformance::nowNs() : 0;
            detail::runIfGenerationCurrent(
                generationToken, generation,
                [&] {
                    result = video
                        ? loadVideo(revisedSource, maxArchiveImageEntryBytes)
                        : decode(revisedSource, autoOrientation, maxArchiveImageEntryBytes);
                });
            if (trace) {
                NavigationPerformance::record(operationId, NavigationPerfStage::ImageDecode,
                                              decodeStarted, result.image.sizeInBytes(),
                                              !result.image.isNull());
            }
            if (!result.image.isNull() && revision.valid) {
                const qint64 verificationStarted = trace
                    ? NavigationPerformance::nowNs()
                    : 0;
                const CollectionRevision after = imageSourceRevision(source, getRevision);
                if (trace) {
                    NavigationPerformance::record(
                        operationId, NavigationPerfStage::WorkerSourceRevision,
                        verificationStarted, after.valid ? 1 : 0, after.valid);
                }
                if (after != revision) {
                    result.image = {};
                    result.animationData.clear();
                    result.videoData.clear();
                    result.videoFile.reset();
                    result.error = QCoreApplication::translate(
                        "ImageLoadingController", "Image source changed while loading");
                    if (trace) {
                        NavigationPerformance::instant(operationId,
                                                       NavigationPerfStage::ImageCacheStale);
                    }
                }
            }
            result.sourceRevision = revision;
            if (trace) {
                result.workerCompletedAtNs = NavigationPerformance::nowNs();
            }
            return result;
        },
        [guard, request = std::move(completionRequest)](
            ImageDecodeResult result) mutable {
            if (!guard) {
                return;
            }
            std::erase_if(guard->runningDecodeCancellations_, [&request](const auto &running) {
                return running.first == request.generation;
            });
            const bool current = request.generation == guard->imageGeneration_;
            NavigationPerformance::OperationScope operationScope(request.operationId);
            if (current && result.sourceRevision.valid && !result.image.isNull() &&
                !result.animated && !mayBeAnimatedSource(request.source)) {
                guard->cache_.insert(request.cacheKey, result.image, result.sourceRevision);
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
    const bool trace = NavigationPerformance::enabled();
    PendingArchiveListing request{path, pageFormats_.extensions, {}, operationId,
                                  expectedRevision,
                                  trace ? NavigationPerformance::nowNs() : 0, trace};
    request.callbacks.push_back(std::move(callback));
    auto ready = archiveListings_.submit(
        std::move(request),
        [](const PendingArchiveListing &queued, const PendingArchiveListing &incoming) {
            return queued.path == incoming.path && queued.extensions == incoming.extensions &&
                   queued.expectedRevision == incoming.expectedRevision;
        },
        [](PendingArchiveListing &dropped) {
            ketupaview::archive::ListingResult result;
            result.backendAvailable = true;
            result.error = QCoreApplication::translate(
                "ImageLoading", "Too many listing requests are queued");
            for (ArchiveReadyCallback &droppedCallback : dropped.callbacks) {
                droppedCallback(result);
            }
        });
    if (ready) {
        startArchiveListing(std::move(*ready));
    }
}

void ImageLoadingController::startArchiveListing(PendingArchiveListing request)
{
    const auto listArchive = operations_.listArchive;
    const auto getRevision = operations_.getRevision;
    runAsync<ketupaview::archive::ListingResult>(archiveThreadPool_,
        [path = request.path, extensions = request.extensions, listArchive, getRevision,
         operationId = request.operationId, queuedAt = request.queuedAt,
         trace = request.tracing, expectedRevision = request.expectedRevision] {
            NavigationPerformance::OperationScope operationScope(
                operationId, NavigationPerfThread::ArchiveWorker);
            if (trace) {
                NavigationPerformance::record(operationId,
                                              NavigationPerfStage::WorkerQueueWait, queuedAt);
            }
            const qint64 listingStarted = trace ? NavigationPerformance::nowNs() : 0;
            const CollectionRevision before = expectedRevision.valid
                ? expectedRevision
                : getRevision(path, CollectionKind::Archive, extensions);
            auto result = listArchive(path, extensions);
            const CollectionRevision after =
                getRevision(path, CollectionKind::Archive, extensions);
            if (before != after && (before.valid || after.valid)) {
                result.images.clear();
                result.error = QCoreApplication::translate("ArchiveErrors", "Archive changed while its contents were being listed");
            }
            result.archiveSizeBytes = before.sizeBytes;
            result.archiveModifiedTimeMs = before.modifiedTimeMs;
            if (trace) {
                NavigationPerformance::record(
                    operationId, NavigationPerfStage::CandidateArchiveListing, listingStarted,
                    static_cast<qint64>(result.images.size()), result.error.isEmpty());
            }
            return result;
        },
        [this, operationId = request.operationId, callbacks = std::move(request.callbacks)](
            ketupaview::archive::ListingResult result) mutable {
            NavigationPerformance::OperationScope operationScope(operationId);
            ListingRequestQueue<PendingArchiveListing>::deliver(callbacks, std::move(result));
            if (auto next = archiveListings_.finishOne()) {
                startArchiveListing(std::move(*next));
            }
        });
}

void ImageLoadingController::requestFolderListing(const QString &path,
                                                  FolderReadyCallback callback,
                                                  NavigationOperationId operationId,
                                                  CollectionRevision expectedRevision)
{
    const bool trace = NavigationPerformance::enabled();
    PendingFolderListing request{path, pageFormats_.extensions, {}, operationId,
                                 expectedRevision,
                                 trace ? NavigationPerformance::nowNs() : 0, trace};
    request.callbacks.push_back(std::move(callback));
    auto ready = folderListings_.submit(
        std::move(request),
        [](const PendingFolderListing &queued, const PendingFolderListing &incoming) {
            return queued.path == incoming.path && queued.extensions == incoming.extensions &&
                   queued.expectedRevision == incoming.expectedRevision;
        },
        [](PendingFolderListing &dropped) {
            for (FolderReadyCallback &droppedCallback : dropped.callbacks) {
                droppedCallback(FolderListingResult{{}, {}, false});
            }
        });
    if (ready) {
        startFolderListing(std::move(*ready));
    }
}

void ImageLoadingController::startFolderListing(PendingFolderListing request)
{
    const auto listFolder = operations_.listFolder;
    const auto getRevision = operations_.getRevision;
    runAsync<FolderListingResult>(folderThreadPool_,
        [path = request.path, extensions = request.extensions, listFolder, getRevision,
         operationId = request.operationId, queuedAt = request.queuedAt,
         trace = request.tracing, expectedRevision = request.expectedRevision] {
            NavigationPerformance::OperationScope operationScope(
                operationId, NavigationPerfThread::FolderWorker);
            if (trace) {
                NavigationPerformance::record(operationId, NavigationPerfStage::WorkerQueueWait,
                                              queuedAt);
            }
            const qint64 listingStarted = trace ? NavigationPerformance::nowNs() : 0;
            const CollectionRevision before = expectedRevision.valid
                ? expectedRevision
                : getRevision(path, CollectionKind::Directory, extensions);
            auto pages = listFolder(path, extensions);
            const CollectionRevision after =
                getRevision(path, CollectionKind::Directory, extensions);
            const bool stable = before == after || (!before.valid && !after.valid);
            if (!stable) {
                pages.clear();
            }
            if (trace) {
                NavigationPerformance::record(operationId,
                                              NavigationPerfStage::CandidateFolderListing,
                                              listingStarted,
                                              static_cast<qint64>(pages.size()));
            }
            return FolderListingResult{std::move(pages), before.valid ? before : after, stable};
        },
        [this, operationId = request.operationId, callbacks = std::move(request.callbacks)](
            FolderListingResult result) mutable {
            NavigationPerformance::OperationScope operationScope(operationId);
            ListingRequestQueue<PendingFolderListing>::deliver(callbacks, std::move(result));
            if (auto next = folderListings_.finishOne()) {
                startFolderListing(std::move(*next));
            }
        });
}

void ImageLoadingController::requestCollectionRevision(const QString &path, CollectionKind kind,
                                                       RevisionReadyCallback callback,
                                                       NavigationOperationId operationId)
{
    const auto getRevision = operations_.getRevision;
    const QStringList extensions = pageFormats_.extensions;
    const bool trace = NavigationPerformance::enabled();
    const qint64 queuedAt = trace ? NavigationPerformance::nowNs() : 0;
    runAsync<CollectionRevision>(threadPool_,
        [path, kind, extensions, getRevision, operationId, queuedAt, trace] {
            NavigationPerformance::OperationScope operationScope(
                operationId, kind == CollectionKind::Archive
                                 ? NavigationPerfThread::ArchiveWorker
                                 : NavigationPerfThread::FolderWorker);
            if (trace) {
                NavigationPerformance::record(operationId, NavigationPerfStage::WorkerQueueWait,
                                              queuedAt);
            }
            const qint64 started = trace ? NavigationPerformance::nowNs() : 0;
            const CollectionRevision revision = getRevision(path, kind, extensions);
            if (trace) {
                NavigationPerformance::record(operationId,
                NavigationPerfStage::CollectionFingerprint,
                                              started, revision.valid ? 1 : 0,
                                              revision.valid);
            }
            return revision;
        },
        [operationId, callback = std::move(callback)](CollectionRevision revision) mutable {
            NavigationPerformance::OperationScope operationScope(operationId);
            callback(revision);
        });
}

void ImageLoadingController::requestCollections(const ImageReference &source,
                                                CollectionsReadyCallback callback,
                                                NavigationOperationId operationId)
{
    const quint64 generation = ++collectionGeneration_;
    const CollectionDiscoveryOperations operations = operations_.collectionDiscovery;
    const bool trace = NavigationPerformance::enabled();
    const qint64 queuedAt = trace ? NavigationPerformance::nowNs() : 0;
    runAsync<CollectionDiscoveryResult>(threadPool_,
        [source, operations, operationId, queuedAt, trace] {
            NavigationPerformance::OperationScope operationScope(
                operationId, NavigationPerfThread::FolderWorker);
            if (trace) {
                NavigationPerformance::record(operationId, NavigationPerfStage::WorkerQueueWait,
                                              queuedAt);
            }
            return collectionsForSource(source, operations);
        },
        [this, generation, operationId, callback = std::move(callback)](
            CollectionDiscoveryResult result) mutable {
            if (generation == collectionGeneration_) {
                NavigationPerformance::OperationScope operationScope(operationId);
                callback(std::move(result));
            } else {
                NavigationTraceSession::completeOperation(
                    operationId, TraceOutcome::CancelledStale);
            }
        });
}

void ImageLoadingController::requestOpenTarget(const QString &path,
                                               OpenTargetCallback callback)
{
    runAsync<OpenTarget>(threadPool_,
        [path, inspect = operations_.inspectOpenTarget] { return inspect(path); },
        [callback = std::move(callback)](OpenTarget target) mutable {
            callback(std::move(target));
        });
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
    prefetcher_.prefetchNeighbors(sequence, autoOrientation, maxArchiveImageEntryBytes_);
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
    runAsync<CollectionRevision>(threadPool_,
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
            request.video = pageFormats_.isVideo(request.source);
            submitImageRequest(std::move(request));
        });
}

LoadingActivity &ImageLoadingController::loadingActivity() noexcept
{
    return loadingActivity_;
}

int ImageLoadingController::pendingLoadCount() const noexcept
{
    return pendingLoads_ + prefetcher_.pendingCount();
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

void ImageLoadingController::setPageFormats(PageFormats formats)
{
    if (formats.sameSuffixes(pageFormats_)) {
        return;
    }
    formats.revision = pageFormats_.revision + 1;
    pageFormats_ = std::move(formats);
}

const PageFormats &ImageLoadingController::pageFormats() const noexcept
{
    return pageFormats_;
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

void ImageLoadingController::cancelQueuedArchiveListings() noexcept
{
    archiveListings_.cancelQueued();
}

void ImageLoadingController::cancelQueuedFolderListings() noexcept
{
    folderListings_.cancelQueued();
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

} // namespace ketupaview::ui
