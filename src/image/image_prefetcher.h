#pragma once

#include "decoded_image_cache.h"
#include "image_decoder.h"
#include "image_source_catalog.h"

#include <ketupaview/core/cancellation.h>
#include <ketupaview/core/image_sequence.h>

#include <QObject>
#include <QSet>
#include <QThreadPool>

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>

namespace ketupaview::ui {

// Speculatively decodes the previous and next page of the current sequence
// into the shared DecodedImageCache on a single low-priority worker. At most
// two prefetches are in flight; animated sources and already cached pages are
// skipped. cancel() invalidates in-flight work (a newer foreground request or
// a changed archive limit), and results whose source changed while decoding
// are dropped. The owner must destroy this before the cache it fills.
class ImagePrefetcher final : public QObject {
    Q_OBJECT

public:
    using Decode = std::function<ImageDecodeResult(const ImageReference &, bool, std::int64_t)>;
    using ArchiveRevision = std::function<CollectionRevision(const QString &, CollectionKind)>;

    ImagePrefetcher(DecodedImageCache &cache, ArchiveRevision archiveRevision, Decode decode);
    ~ImagePrefetcher() override;

    void prefetchNeighbors(const ImageSequence &sequence, bool autoOrientation,
                           std::int64_t archiveLimitBytes);
    void cancel() noexcept;
    [[nodiscard]] int pendingCount() const noexcept;

    // Maximum prefetches in flight at once.
    static constexpr int MaxInFlight = 2;

private:
    void prefetch(const ImageReference &source, bool autoOrientation,
                  std::int64_t archiveLimitBytes);

    DecodedImageCache &cache_;
    ArchiveRevision archiveRevision_;
    Decode decode_;
    QSet<QString> inFlight_;
    quint64 generation_ = 0;
    // Set on destruction so the pool does not wait for a full archive read.
    ketupaview::CancellationFlag cancellation_ = ketupaview::makeCancellationFlag();
    std::shared_ptr<std::atomic<quint64>> generationToken_{
        std::make_shared<std::atomic<quint64>>(0)};
    int pending_ = 0;
    QThreadPool pool_;
};

} // namespace ketupaview::ui
