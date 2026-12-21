#pragma once

#include "background_task.h"
#include "decoded_image_cache.h"
#include "image_prefetcher.h"
#include "loading_activity.h"
#include "page_decode.h"
#include "sharper_image_loader.h"
#include "../performance/navigation_performance.h"

#include "archive/archive_backend.h"
#include "core/cancellation.h"

#include <QObject>
#include <QString>
#include <QThreadPool>

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace ketupaview::ui {

// Loads the page the user asked for and waits on: the foreground image
// request pipeline of ImageLoadingController.
//
// Each request starts a new generation; everything requested before becomes
// stale. Stale running decodes, adopted prefetches and the sharper decode are
// cancelled, but every request's owner still hears back exactly once more
// through its callback, as not current. A cache hit is delivered at once and
// verified against its source's revision on a worker afterwards; a page
// whose prefetch is running adopts that prefetch instead of decoding again;
// a miss decodes on the decode pool, where at most one request waits for a
// worker (the newest queued one wins). The awaited request is reported to
// LoadingActivity as an image wait.
//
// Callbacks run on the GUI thread and may start new requests or destroy the
// owner of this loader; the loader checks for both before it continues.
class ForegroundImageLoader final : public QObject {
public:
    // (source with its revision, result, resetSequence, current)
    using Callback = std::function<void(const ImageReference &, ImageDecodeResult, bool, bool)>;
    using IsVideoPage = std::function<bool(const ImageReference &)>;

    // The references must outlive the loader. `revisionPool` runs the cache
    // verifications, `decodePool` the decodes; `shutdown` stops both for good.
    ForegroundImageLoader(DecodedImageCache &cache, ImagePrefetcher &prefetcher,
                          SharperImageLoader &sharperImages, LoadingActivity &activity,
                          QThreadPool &decodePool, QThreadPool &revisionPool,
                          ketupaview::CancellationFlag shutdown, PageDecodeOperations operations,
                          IsVideoPage isVideoPage);

    // `archiveLimitBytes` and `display` are the settings the page is decoded
    // (and its cache key computed) with.
    void request(const ImageReference &source, bool resetSequence, bool autoOrientation,
                 Callback callback, NavigationOperationId operationId,
                 std::int64_t archiveLimitBytes, const DisplayDecodeTarget &display);
    // Makes every request stale; reports a queued one through its callback,
    // which may throw.
    void cancelCurrent();
    // Hands a finished adopted prefetch (see ImagePrefetcher::adopt) to the
    // requests waiting for it.
    void deliverAdoptedPrefetch(const QString &cacheKey, ImageDecodeResult result);
    // Asks every running decode to stop, for shutdown; their completions
    // still run if the event loop does.
    void stopRunningDecodes() noexcept;

    [[nodiscard]] bool requestPending() const noexcept;
    // Cache verifications and decodes whose completion has not run yet.
    [[nodiscard]] int pendingTaskCount() const noexcept { return tasks_.pendingCount(); }

private:
    struct PendingRequest final {
        ImageReference source;
        bool resetSequence = false;
        bool autoOrientation = false;
        Callback callback;
        NavigationOperationId operationId = 0;
        quint64 generation = 0;
        QString cacheKey;
        // The cached revision being verified (verifyCachedImage only).
        CollectionRevision revision;
        bool video = false;
        std::int64_t maxArchiveImageEntryBytes = ketupaview::archive::MaxImageEntryBytes;
        DisplayDecodeTarget display;
    };

    // Answers the request from the cache: with the cached page, or as not
    // current when superseding the queued request started a newer one.
    // False on a miss. The callback may destroy this loader.
    [[nodiscard]] bool deliverCached(PendingRequest &request, bool adoptPrefetch,
                                     qint64 cacheLookupStarted);
    // Queues or starts a foreground decode (the newest queued one wins).
    void submit(PendingRequest request);
    void start(PendingRequest request);
    void finishDecode(PendingRequest request, ImageDecodeResult result);
    // Reports the queued request as no longer current. Returns false when its
    // callback started a newer request, which makes `generation` stale too.
    [[nodiscard]] bool supersedeQueuedRequest(quint64 generation);
    [[nodiscard]] quint64 beginImageLoad();
    void updateImageActivity();
    // Takes the current revision of a page just shown from the cache on a
    // worker. If it differs from the cached one, the entry is dropped and,
    // unless another page was requested since, the page is loaded again.
    void verifyCachedImage(PendingRequest request);
    // The source with the revision fields the decoder and the display cache
    // identity use; unchanged when the revision is invalid.
    [[nodiscard]] static ImageReference withSourceRevision(ImageReference source,
                                                           const CollectionRevision &revision);

    DecodedImageCache &cache_;
    ImagePrefetcher &prefetcher_;
    SharperImageLoader &sharperImages_;
    LoadingActivity &activity_;
    QThreadPool &decodePool_;
    QThreadPool &revisionPool_;
    PageDecodeOperations operations_;
    IsVideoPage isVideoPage_;
    CountedBackgroundTasks tasks_;

    quint64 imageGeneration_ = 0;
    // The generation a decode worker checks before it starts decoding.
    std::shared_ptr<std::atomic<quint64>> imageGenerationToken_{
        std::make_shared<std::atomic<quint64>>(0)};
    int activeRequestCount_ = 0;
    std::optional<PendingRequest> pendingRequest_;
    // Requests waiting for a running prefetch of the same page (see
    // ImagePrefetcher::adopt) instead of decoding it a second time.
    std::vector<PendingRequest> adoptedRequests_;
    // Cancellation of each running foreground decode, by request generation.
    // A newer generation cancels them all, so decodes the user has moved
    // past stop early instead of keeping the decode threads busy.
    std::vector<std::pair<quint64, ketupaview::CancellationFlag>> runningDecodeCancellations_;
    // Generation of the newest foreground request not yet delivered (0: none).
    // A newer generation, from a newer request or a cancel, makes it stale.
    quint64 awaitedImageGeneration_ = 0;
    // The awaited request reads a video member from an archive.
    bool awaitedArchiveVideo_ = false;
};

} // namespace ketupaview::ui
