#pragma once

#include "decoded_image_cache.h"
#include "image_decoder.h"
#include "image_prefetcher.h"
#include "image_source_catalog.h"
#include "listing_request_queue.h"
#include "loading_activity.h"
#include "page_formats.h"
#include "../performance/navigation_performance.h"

#include <ketupaview/archive/archive_backend.h>
#include <ketupaview/core/cancellation.h>
#include <ketupaview/core/collection_navigator.h>
#include <ketupaview/core/image_cache_budget.h>
#include <ketupaview/core/image_sequence.h>

#include <QObject>
#include <QStringList>
#include <QThreadPool>

#include <atomic>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace ketupaview::ui {

// The file system work of the loading layer, run on its worker threads.
// Tests inject their own; every operation receives the page suffixes it
// needs as an argument instead of reading a global.
struct ImageLoadingFileOperations final {
    CollectionDiscoveryOperations collectionDiscovery;
    std::function<std::vector<ImageReference>(const QString &, const QStringList &)> listFolder;
    std::function<ketupaview::archive::ListingResult(const QString &, const QStringList &)>
        listArchive;
    // The page suffixes only matter for a directory's fingerprint.
    std::function<CollectionRevision(const QString &, CollectionKind, const QStringList &)>
        getRevision;
    std::function<ImageDecodeResult(const ImageReference &, bool, std::int64_t)> decode;
    std::function<ImageDecodeResult(const ImageReference &, std::int64_t)> loadVideo;
    std::function<OpenTarget(const QString &)> inspectOpenTarget;
};

// Debug builds (KETUPAVIEW_CHECK_WORKER_THREAD_IO) check that no file
// operation of the loading layer runs on the GUI thread, so a regression of
// "nothing blocks the GUI thread" fails the tests. A violation goes to the
// handler, which by default ends the process with qFatal.
using WorkerThreadViolationHandler = void (*)(const char *operation);
[[nodiscard]] bool workerThreadChecksEnabled() noexcept;
// Returns the previous handler; nullptr restores the default.
WorkerThreadViolationHandler setWorkerThreadViolationHandler(
    WorkerThreadViolationHandler handler) noexcept;
// Wraps every set operation with the check (unchanged in other builds).
[[nodiscard]] ImageLoadingFileOperations withWorkerThreadChecks(
    ImageLoadingFileOperations operations);

struct FolderListingResult final {
    std::vector<ImageReference> pages;
    CollectionRevision revision;
    bool stable = true;
};

class ImageLoadingController final : public QObject {
public:
    using ImageReadyCallback =
        std::function<void(const ImageReference &, ImageDecodeResult, bool, bool)>;
    using ArchiveReadyCallback =
        std::function<void(ketupaview::archive::ListingResult)>;
    using CollectionsReadyCallback =
        std::function<void(CollectionDiscoveryResult)>;
    using FolderReadyCallback = std::function<void(FolderListingResult)>;
    using RevisionReadyCallback = std::function<void(CollectionRevision)>;
    using OpenTargetCallback = std::function<void(OpenTarget)>;

    explicit ImageLoadingController(QObject *parent = nullptr,
                                    ImageLoadingFileOperations operations = {});
    // Cancels running listings and reads and drops queued ones, so the member
    // thread pools, which wait for their tasks when destroyed, do not hold up
    // application exit longer than the running tasks take.
    ~ImageLoadingController() override;

    // Stops all background work for good: cancels it, drops what has not
    // started and waits for the rest until the timeout. False when a task is
    // still running, typically blocked in a read the OS does not return from;
    // destroying the controller would then wait for it.
    [[nodiscard]] bool shutdown(int timeoutMilliseconds);

    void requestImage(const ImageReference &source, bool resetSequence, bool autoOrientation,
                      ImageReadyCallback callback, NavigationOperationId operationId = 0);
    void requestArchiveListing(const QString &path, ArchiveReadyCallback callback,
                               NavigationOperationId operationId = 0,
                               CollectionRevision expectedRevision = {});
    void requestFolderListing(const QString &path, FolderReadyCallback callback,
                              NavigationOperationId operationId = 0,
                              CollectionRevision expectedRevision = {});
    void requestCollectionRevision(const QString &path, CollectionKind kind,
                                   RevisionReadyCallback callback,
                                   NavigationOperationId operationId = 0);
    void requestCollections(const ImageReference &source, CollectionsReadyCallback callback,
                            NavigationOperationId operationId = 0);
    // Finds out on a worker whether a path to open is a folder, an archive or
    // a file. The callback runs on the GUI thread; owners discard a result
    // that a newer source selection made stale.
    void requestOpenTarget(const QString &path, OpenTargetCallback callback);
    // Reports a queued request through its callback, which may throw.
    void cancelCurrentImageRequest();
    void cancelQueuedArchiveListings() noexcept;
    void cancelQueuedFolderListings() noexcept;
    void prefetchNeighbors(const ImageSequence &sequence, bool autoOrientation);
    // Reports collection navigation to loadingActivity(); may run its observer.
    void setCollectionNavigationBusy(bool busy);
    // The foreground waits the window shows a loading indicator for.
    [[nodiscard]] LoadingActivity &loadingActivity() noexcept;

    // Test and diagnostics access to the decoded cache. Neither touches the
    // file system: a cached image is returned whatever its recorded revision.
    [[nodiscard]] const QImage *cachedImage(const ImageReference &source,
                                            bool autoOrientation = false) const;
    void cacheImage(const ImageReference &source, const QImage &image,
                    bool autoOrientation = false, const CollectionRevision &revision = {});
    [[nodiscard]] int pendingLoadCount() const noexcept;
    [[nodiscard]] bool currentImageRequestPending() const noexcept;
    [[nodiscard]] bool waitForPendingLoads(int timeoutMilliseconds);

    // The page suffixes every later listing, fingerprint and decode uses.
    // A value with other suffixes than the current one gets a new revision.
    void setPageFormats(PageFormats formats);
    [[nodiscard]] const PageFormats &pageFormats() const noexcept;

    void setCacheMaximumCostKiB(int costKiB);
    void setMaxArchiveImageEntryBytes(std::int64_t maxBytes) noexcept;
    [[nodiscard]] int cacheMaximumCostKiB() const noexcept;
    [[nodiscard]] int cacheCostKiB() const noexcept;

private:
    struct PendingArchiveListing final {
        QString path;
        QStringList extensions;
        std::vector<ArchiveReadyCallback> callbacks;
        NavigationOperationId operationId = 0;
        CollectionRevision expectedRevision;
        qint64 queuedAt = 0;
        bool tracing = false;
    };

    struct PendingFolderListing final {
        QString path;
        QStringList extensions;
        std::vector<FolderReadyCallback> callbacks;
        NavigationOperationId operationId = 0;
        CollectionRevision expectedRevision;
        qint64 queuedAt = 0;
        bool tracing = false;
    };

    struct PendingImageRequest final {
        ImageReference source;
        bool resetSequence = false;
        bool autoOrientation = false;
        ImageReadyCallback callback;
        NavigationOperationId operationId = 0;
        quint64 generation = 0;
        QString cacheKey;
        // The cached revision being verified (verifyCachedImage only).
        CollectionRevision revision;
        bool video = false;
        std::int64_t maxArchiveImageEntryBytes = ketupaview::archive::MaxImageEntryBytes;
    };

    template <typename Result, typename Worker, typename Completion>
    void runAsync(QThreadPool &pool, Worker worker, Completion completion);

    void startArchiveListing(PendingArchiveListing request);
    void startFolderListing(PendingFolderListing request);
    // Queues or starts a foreground decode (the newest queued one wins).
    void submitImageRequest(PendingImageRequest request);
    void startImageRequest(PendingImageRequest request);
    // Reports the queued request as no longer current. Returns false when its
    // callback started a newer request, which makes `generation` stale too.
    [[nodiscard]] bool supersedeQueuedRequest(quint64 generation);
    void deliverAdoptedPrefetch(const QString &cacheKey, ImageDecodeResult result);
    [[nodiscard]] quint64 beginImageLoad();
    void updateImageActivity();
    // Takes the current revision of a page just shown from the cache on a
    // worker. If it differs from the cached one, the entry is dropped and,
    // unless another page was requested since, the page is loaded again.
    void verifyCachedImage(PendingImageRequest request);
    // The source with the revision fields the decoder and the display cache
    // identity use; unchanged when the revision is invalid.
    [[nodiscard]] static ImageReference withSourceRevision(ImageReference source,
                                                           const CollectionRevision &revision);

    quint64 imageGeneration_ = 0;
    quint64 collectionGeneration_ = 0;
    int pendingLoads_ = 0;
    bool collectionNavigationBusy_ = false;
    std::int64_t maxArchiveImageEntryBytes_ = ketupaview::archive::MaxImageEntryBytes;
    int activeImageRequestCount_ = 0;
    std::optional<PendingImageRequest> pendingImageRequest_;
    // Requests waiting for a running prefetch of the same page (see
    // ImagePrefetcher::adopt) instead of decoding it a second time.
    std::vector<PendingImageRequest> adoptedImageRequests_;
    // Cancellation of each running foreground decode, by request generation.
    // A newer generation cancels them all, so decodes the user has moved
    // past stop early instead of keeping the decode threads busy.
    std::vector<std::pair<quint64, ketupaview::CancellationFlag>> runningDecodeCancellations_;
    LoadingActivity loadingActivity_;
    // Generation of the newest foreground request not yet delivered (0: none).
    // A newer generation, from a newer request or a cancel, makes it stale.
    quint64 awaitedImageGeneration_ = 0;
    // The awaited request reads a video member from an archive.
    bool awaitedArchiveVideo_ = false;
    ImageLoadingFileOperations operations_;
    PageFormats pageFormats_;
    std::shared_ptr<std::atomic<quint64>> imageGenerationToken_{
        std::make_shared<std::atomic<quint64>>(0)};
    ketupaview::CancellationFlag cancellation_ = ketupaview::makeCancellationFlag();
    QThreadPool threadPool_;
    QThreadPool imageThreadPool_;
    QThreadPool archiveThreadPool_;
    QThreadPool folderThreadPool_;
    // Admission matches the archive/folder pool sizes set in the constructor.
    static constexpr int ListingWorkerCount = 2;
    ListingRequestQueue<PendingArchiveListing> archiveListings_{ListingWorkerCount};
    ListingRequestQueue<PendingFolderListing> folderListings_{ListingWorkerCount};
    // Declared after operations_ (its inputs) and the cache it fills, so it is
    // destroyed, and its worker drained, before either.
    DecodedImageCache cache_;
    ImagePrefetcher prefetcher_;
};

} // namespace ketupaview::ui
