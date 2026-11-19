#pragma once

#include "decoded_image_cache.h"
#include "image_decoder.h"
#include "image_prefetcher.h"
#include "image_source_catalog.h"
#include "background_task.h"
#include "listing_service.h"
#include "image_loading_operations.h"
#include "loading_activity.h"
#include "page_formats.h"
#include "sharper_image_loader.h"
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


class ImageLoadingController final : public QObject {
public:
    using ImageReadyCallback =
        std::function<void(const ImageReference &, ImageDecodeResult, bool, bool)>;
    using ArchiveReadyCallback = ListingService::ArchiveReadyCallback;
    using CollectionsReadyCallback = ListingService::CollectionsReadyCallback;
    using FolderReadyCallback = ListingService::FolderReadyCallback;
    using RevisionReadyCallback = ListingService::RevisionReadyCallback;
    using OpenTargetCallback = ListingService::OpenTargetCallback;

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
    // Prefetches the pages around the sequence's current one and, when that
    // setting is on, drops decoded pages away from it (see ImagePrefetcher).
    // Called when a page is requested and when it is shown.
    void prefetchNeighbors(const ImageSequence &sequence, bool autoOrientation);
    void setPrefetchSettings(const ImagePrefetcher::Settings &settings)
    {
        prefetcher_.setSettings(settings);
    }
    // Stops every prefetch (see ImagePrefetcher::cancel).
    void cancelPrefetch() noexcept { prefetcher_.cancel(); }
    // Stops prefetching and drops every decoded page but the sequence's
    // current one (see ImagePrefetcher::releaseAllButCurrent).
    void releaseDecodedPages(const ImageSequence &sequence, bool autoOrientation)
    {
        prefetcher_.releaseAllButCurrent(sequence, autoOrientation, maxArchiveImageEntryBytes_);
    }
    // The page is in the decoded cache: requesting it needs no read.
    [[nodiscard]] bool pageDecoded(const ImageReference &source, bool autoOrientation) const;
    // What later decodes may reduce still images to (the view's device-pixel
    // size and the ReducedDecoding preference).
    void setDisplayDecodeTarget(const DisplayDecodeTarget &target) noexcept
    {
        displayDecodeTarget_ = target;
    }
    [[nodiscard]] const DisplayDecodeTarget &displayDecodeTarget() const noexcept
    {
        return displayDecodeTarget_;
    }
    // Decodes the page on screen again for a view needing `requiredSize`
    // device pixels (an empty size: the full image); see SharperImageLoader.
    // The callback runs on the GUI thread, with no image when it failed or a
    // newer page request cancelled it.
    void requestSharperImage(const ImageReference &source, bool autoOrientation,
                             QSize requiredSize,
                             std::function<void(ImageDecodeResult)> callback);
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
        DisplayDecodeTarget display;
    };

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

    [[nodiscard]] PageDecodeOperations pageDecodeOperations() const;

    quint64 imageGeneration_ = 0;
    DisplayDecodeTarget displayDecodeTarget_;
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
    std::shared_ptr<std::atomic<quint64>> imageGenerationToken_{
        std::make_shared<std::atomic<quint64>>(0)};
    ketupaview::CancellationFlag cancellation_ = ketupaview::makeCancellationFlag();
    CountedBackgroundTasks tasks_{this, cancellation_};
    // The general pool: cache verification here, revisions, discovery and
    // open targets in listings_.
    QThreadPool threadPool_;
    QThreadPool imageThreadPool_;
    ListingService listings_{operations_, threadPool_, cancellation_};
    // Declared after operations_ (its inputs) and the cache it fills, so it is
    // destroyed, and its worker drained, before either.
    DecodedImageCache cache_;
    ImagePrefetcher prefetcher_;
    SharperImageLoader sharperImages_{this, imageThreadPool_, cache_, cancellation_};
};

} // namespace ketupaview::ui
