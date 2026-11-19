#pragma once

#include "decoded_image_cache.h"
#include "image_decoder.h"
#include "image_source_catalog.h"

#include <ketupaview/core/cancellation.h>
#include <ketupaview/core/image_sequence.h>
#include <ketupaview/core/viewer_preferences.h>

#include <QDeadlineTimer>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QThreadPool>

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>

namespace ketupaview::ui {

// Speculatively decodes the pages around the current one into the shared
// DecodedImageCache on low-priority workers.
//
// The window: up to `pagesAhead` pages in the reading direction (learned
// from how the current page moved) and one page the other way, nearest
// first, for as long as their decoded size fits `memoryPercent` of the cache.
// Sizes not decoded yet are estimated from recent decodes, so many small
// pages are prefetched but only a few large ones; until a size is known only
// the two neighbors are. Pages already cached count against the share too.
//
// Moving the window cancels jobs that left it; jobs still in it continue.
// cancel() stops every job (a different collection, a changed archive limit,
// or a page the user waits for that must be read: it gets the storage to
// itself) through each job's cooperative cancellation flag, so a running
// decode ends early; results whose source changed while decoding are
// dropped. A foreground request for a page whose prefetch is running can
// adopt() that job instead of decoding the page again: an adopted job is not
// cancelled by cancel() or by the window, and its result is also handed to
// the adopted handler.
//
// With keepOnlyNearbyPages, releaseDistantPages() also drops the decoded pages
// away from the current one, so the cache holds about one window of pages
// instead of every page seen until its budget is full. Pages already seen
// are decoded again when revisited. The owner must destroy this before the
// cache it fills.
class ImagePrefetcher final : public QObject {
    Q_OBJECT

public:
    using Decode = std::function<ImageDecodeResult(const ImageReference &, bool, std::int64_t,
                                                   const DisplayDecodeTarget &)>;
    using ArchiveRevision = std::function<CollectionRevision(const QString &, CollectionKind)>;
    // Receives an adopted job's result (no image when it failed or was
    // cancelled) with the job's cache key.
    using AdoptedHandler = std::function<void(const QString &, ImageDecodeResult)>;

    struct Settings final {
        // 0 turns prefetching off.
        int pagesAhead = ketupaview::DefaultPrefetchPagesAhead;
        int threads = ketupaview::DefaultPrefetchThreads;
        int memoryPercent = ketupaview::DefaultPrefetchMemoryPercent;
        bool keepOnlyNearbyPages = ketupaview::DefaultKeepOnlyNearbyPages;
    };

    ImagePrefetcher(DecodedImageCache &cache, ArchiveRevision archiveRevision, Decode decode);
    ~ImagePrefetcher() override;

    void setSettings(const Settings &settings);
    [[nodiscard]] const Settings &settings() const noexcept;

    // Plans the window around the sequence's current page and starts the
    // decodes it is missing.
    void prefetchAround(const ImageSequence &sequence, bool autoOrientation,
                        std::int64_t archiveLimitBytes, const DisplayDecodeTarget &display);
    // While keepOnlyNearbyPages is on, drops the decoded pages other than the
    // current page, `pagesAhead` pages (at least one) in the reading direction
    // and PagesKeptBehind pages the other way.
    void releaseDistantPages(const ImageSequence &sequence, bool autoOrientation,
                             std::int64_t archiveLimitBytes);
    // Cancels every job that has not been adopted and drops every decoded
    // page but the current one, whatever keepOnlyNearbyPages is.
    void releaseAllButCurrent(const ImageSequence &sequence, bool autoOrientation,
                              std::int64_t archiveLimitBytes);
    void setAdoptedHandler(AdoptedHandler handler);
    // Cancels every job that has not been adopted and forgets the window.
    void cancel() noexcept;
    // Marks the running, not cancelled job for this cache key as adopted. A
    // job still waiting for a worker is not adopted (it would wait behind
    // other prefetches); it is cancelled instead and false is returned.
    [[nodiscard]] bool adopt(const QString &cacheKey);
    // Cancels one job, adopted or not; an adopted one still reports to the
    // adopted handler.
    void cancelJob(const QString &cacheKey) noexcept;
    // A decoded page's size, which improves the estimate for pages not
    // decoded yet.
    void noteDecodedBytes(qint64 bytes) noexcept;
    [[nodiscard]] int pendingCount() const noexcept;
    // Cancels every job, drops the ones not started and waits for the running
    // ones until the deadline. False when one is still running (blocked in I/O).
    [[nodiscard]] bool shutdown(QDeadlineTimer deadline);

    // Pages planned while no decoded size is known yet.
    static constexpr int PagesWithoutEstimate = 2;
    // Pages behind the current one that releaseDistantPages() keeps, so
    // stepping back a page or two stays instant.
    static constexpr int PagesKeptBehind = 2;

private:
    struct Job final {
        ketupaview::CancellationFlag cancellation = ketupaview::makeCancellationFlag();
        std::shared_ptr<std::atomic<bool>> started = std::make_shared<std::atomic<bool>>(false);
        bool adopted = false;
    };

    // +1 forward, -1 backward, from the move of the current page.
    void updateDirection(const ImageSequence &sequence) noexcept;
    void cancelOutsideWindow();
    void prefetch(const ImageReference &source, const QString &cacheKey, bool autoOrientation,
                  std::int64_t archiveLimitBytes, const DisplayDecodeTarget &display);

    DecodedImageCache &cache_;
    ArchiveRevision archiveRevision_;
    Decode decode_;
    AdoptedHandler adoptedHandler_;
    Settings settings_;
    QHash<QString, std::shared_ptr<Job>> inFlight_;
    QSet<QString> window_;
    int direction_ = 1;
    std::size_t lastIndex_ = 0;
    std::size_t lastCount_ = 0;
    // Running average of decoded page sizes; 0 until one is known.
    qint64 averageDecodedBytes_ = 0;
    // Set on destruction so the pool does not wait for a full archive read.
    ketupaview::CancellationFlag cancellation_ = ketupaview::makeCancellationFlag();
    int pending_ = 0;
    QThreadPool pool_;
};

} // namespace ketupaview::ui
