#include "listing_service.h"

#include "image_decoder.h"
#include "../performance/navigation_trace_session.h"
#include "../video/video_formats.h"

#include <QCoreApplication>

#include <utility>

namespace ketupaview::ui {

ListingService::ListingService(const ImageLoadingFileOperations &operations,
                               QThreadPool &generalPool,
                               ketupaview::CancellationFlag cancellation, QObject *parent)
    : QObject(parent)
    , operations_(operations)
    , generalPool_(generalPool)
    , tasks_(this, std::move(cancellation))
    , pageFormats_(pageFormatsFor(videoPlaybackAvailable()))
{
    pageFormats_.revision = 1;
    archiveThreadPool_.setMaxThreadCount(ListingWorkerCount);
    folderThreadPool_.setMaxThreadCount(ListingWorkerCount);
}

ListingService::~ListingService()
{
    // The owner has set the shared cancellation flag; queued listings never start.
    archiveThreadPool_.clear();
    folderThreadPool_.clear();
}

bool ListingService::shutdown(QDeadlineTimer deadline)
{
    archiveThreadPool_.clear();
    folderThreadPool_.clear();
    const bool archivesStopped = archiveThreadPool_.waitForDone(deadline);
    return folderThreadPool_.waitForDone(deadline) && archivesStopped;
}

int ListingService::pendingCount() const noexcept
{
    return tasks_.pendingCount();
}

void ListingService::requestArchiveListing(const QString &path,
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

void ListingService::startArchiveListing(PendingArchiveListing request)
{
    const auto listArchive = operations_.listArchive;
    const auto getRevision = operations_.getRevision;
    tasks_.run<ketupaview::archive::ListingResult>(archiveThreadPool_,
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

void ListingService::requestFolderListing(const QString &path,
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

void ListingService::startFolderListing(PendingFolderListing request)
{
    const auto listFolder = operations_.listFolder;
    const auto getRevision = operations_.getRevision;
    tasks_.run<FolderListingResult>(folderThreadPool_,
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

void ListingService::requestCollectionRevision(const QString &path, CollectionKind kind,
                                                       RevisionReadyCallback callback,
                                                       NavigationOperationId operationId)
{
    const auto getRevision = operations_.getRevision;
    const QStringList extensions = pageFormats_.extensions;
    const bool trace = NavigationPerformance::enabled();
    const qint64 queuedAt = trace ? NavigationPerformance::nowNs() : 0;
    tasks_.run<CollectionRevision>(generalPool_,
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

void ListingService::requestCollections(const ImageReference &source,
                                                CollectionsReadyCallback callback,
                                                NavigationOperationId operationId)
{
    const quint64 generation = ++collectionGeneration_;
    const CollectionDiscoveryOperations operations = operations_.collectionDiscovery;
    const bool trace = NavigationPerformance::enabled();
    const qint64 queuedAt = trace ? NavigationPerformance::nowNs() : 0;
    tasks_.run<CollectionDiscoveryResult>(generalPool_,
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

void ListingService::requestOpenTarget(const QString &path,
                                               OpenTargetCallback callback)
{
    tasks_.run<OpenTarget>(generalPool_,
        [path, inspect = operations_.inspectOpenTarget] { return inspect(path); },
        [callback = std::move(callback)](OpenTarget target) mutable {
            callback(std::move(target));
        });
}

void ListingService::cancelQueuedArchiveListings() noexcept
{
    archiveListings_.cancelQueued();
}

void ListingService::cancelQueuedFolderListings() noexcept
{
    folderListings_.cancelQueued();
}

void ListingService::setPageFormats(PageFormats formats)
{
    if (formats.sameSuffixes(pageFormats_)) {
        return;
    }
    formats.revision = pageFormats_.revision + 1;
    pageFormats_ = std::move(formats);
}

const PageFormats &ListingService::pageFormats() const noexcept
{
    return pageFormats_;
}

} // namespace ketupaview::ui
