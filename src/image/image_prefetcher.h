#pragma once

#include "decoded_image_cache.h"
#include "image_decoder.h"
#include "image_source_catalog.h"

#include <ketupaview/core/cancellation.h>
#include <ketupaview/core/image_sequence.h>

#include <QDeadlineTimer>
#include <QHash>
#include <QObject>
#include <QThreadPool>

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>

namespace ketupaview::ui {

// Speculatively decodes the previous and next page of the current sequence
// into the shared DecodedImageCache on a single low-priority worker. At most
// two prefetches are in flight; animated sources and already cached pages are
// skipped. cancel() stops in-flight work (a newer foreground request or a
// changed archive limit) through each job's cooperative cancellation flag, so
// a running decode ends early; results whose source changed while decoding
// are dropped. A foreground request for a page that is being prefetched can
// adopt() that job instead of decoding the page again: an adopted job is not
// cancelled by cancel(), and its result is also handed to the adopted handler.
// The owner must destroy this before the cache it fills.
class ImagePrefetcher final : public QObject {
    Q_OBJECT

public:
    using Decode = std::function<ImageDecodeResult(const ImageReference &, bool, std::int64_t)>;
    using ArchiveRevision = std::function<CollectionRevision(const QString &, CollectionKind)>;
    // Receives an adopted job's result (no image when it failed or was
    // cancelled) with the job's cache key.
    using AdoptedHandler = std::function<void(const QString &, ImageDecodeResult)>;

    ImagePrefetcher(DecodedImageCache &cache, ArchiveRevision archiveRevision, Decode decode);
    ~ImagePrefetcher() override;

    void prefetchNeighbors(const ImageSequence &sequence, bool autoOrientation,
                           std::int64_t archiveLimitBytes);
    void setAdoptedHandler(AdoptedHandler handler);
    // Cancels every job that has not been adopted.
    void cancel() noexcept;
    // Marks the in-flight, not cancelled job for this cache key as adopted.
    [[nodiscard]] bool adopt(const QString &cacheKey);
    // Cancels one job, adopted or not; an adopted one still reports to the
    // adopted handler.
    void cancelJob(const QString &cacheKey) noexcept;
    [[nodiscard]] int pendingCount() const noexcept;
    // Cancels every job, drops the ones not started and waits for the running
    // one until the deadline. False when it is still running (blocked in I/O).
    [[nodiscard]] bool shutdown(QDeadlineTimer deadline);

    // Maximum prefetches in flight at once.
    static constexpr int MaxInFlight = 2;

private:
    void prefetch(const ImageReference &source, bool autoOrientation,
                  std::int64_t archiveLimitBytes);

    struct Job final {
        ketupaview::CancellationFlag cancellation = ketupaview::makeCancellationFlag();
        bool adopted = false;
    };

    DecodedImageCache &cache_;
    ArchiveRevision archiveRevision_;
    Decode decode_;
    AdoptedHandler adoptedHandler_;
    QHash<QString, std::shared_ptr<Job>> inFlight_;
    // Set on destruction so the pool does not wait for a full archive read.
    ketupaview::CancellationFlag cancellation_ = ketupaview::makeCancellationFlag();
    int pending_ = 0;
    QThreadPool pool_;
};

} // namespace ketupaview::ui
