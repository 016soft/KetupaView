#pragma once

#include "thumbnail_disk_cache.h"
#include "image/page_formats.h"

#include <ketupaview/core/cancellation.h>
#include <ketupaview/core/image_sequence.h>

#include <QImage>
#include <QList>
#include <QObject>
#include <QSet>
#include <QThreadPool>

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

namespace ketupaview::ui {

// Longest edge of a stored thumbnail, in pixels. The overview shows them
// smaller; the margin keeps them sharp on high-density screens.
inline constexpr int ThumbnailEdgePixels = 256;

// Makes the thumbnails of one folder's or archive's pages on background
// threads and reports each on the GUI thread (thumbnailReady). Every
// thumbnail is looked up in the disk cache first.
//
// A missing thumbnail of a file in a folder or of a ZIP/CBZ member is made
// on its own, so the ones on screen come first (request()). A 7z or RAR
// member cannot be reached without decompressing every member stored before
// it (in a solid archive), so the first missing one starts a single pass
// over the archive that makes every missing thumbnail in archive order and
// fills the disk cache: opening the overview again is then fast.
//
// Video pages never get a thumbnail (the overview shows a placeholder).
class ThumbnailGenerator final : public QObject {
    Q_OBJECT

public:
    explicit ThumbnailGenerator(QObject *parent = nullptr);
    ~ThumbnailGenerator() override;

    // The cache and its limit apply to work started afterwards.
    void setSettings(ThumbnailDiskCache cache, qint64 cacheLimitBytes,
                     std::int64_t maxArchiveImageBytes);
    // Starts over with another page list; work for the previous one is
    // cancelled. Returns the generation its thumbnails are reported with.
    quint64 setPages(std::shared_ptr<const std::vector<ImageReference>> pages,
                     PageFormats formats);
    [[nodiscard]] quint64 generation() const noexcept { return generation_; }
    // The pages whose thumbnails are wanted now, most wanted first. Replaces
    // the earlier list; work already started finishes.
    void request(const QList<int> &indices);
    // Cancels all work and waits for it, at most the timeout.
    [[nodiscard]] bool shutdown(int timeoutMilliseconds);

    // Disk cache maintenance on a background thread, reported on the GUI
    // thread.
    void usage(std::function<void(ThumbnailDiskCache::Usage)> done);
    void clear(std::function<void(int)> done);
    // Removes every cached thumbnail now (KetupaView is closing); call after
    // shutdown().
    void clearNow() const;

    [[nodiscard]] static bool needsArchivePass(const ImageReference &page);

Q_SIGNALS:
    // A null image: the page could not be read or decoded.
    void thumbnailReady(quint64 generation, int index, const QImage &image);

private:
    struct Outcome final {
        QImage image;
        bool wrote = false;
        bool needsArchivePass = false;
        QString error;
    };

    void startNext();
    void startArchivePass();
    void deliver(quint64 generation, int index, const QImage &image, bool wrote);
    void wroteThumbnail();
    void pruneLater();

    ThumbnailDiskCache cache_;
    qint64 cacheLimitBytes_ = 0;
    std::int64_t maxArchiveImageBytes_ = 0;
    std::shared_ptr<const std::vector<ImageReference>> pages_;
    PageFormats formats_;
    quint64 generation_ = 0;
    ketupaview::CancellationFlag cancellation_;
    QList<int> wanted_;
    QSet<int> running_;
    // Pages waiting for the archive pass, and its state for this generation.
    QSet<int> waitingForArchivePass_;
    bool archivePassStarted_ = false;
    bool archivePassFinished_ = false;
    int writesSincePrune_ = 0;
    bool pruneQueued_ = false;
    QThreadPool pagePool_;
    QThreadPool archivePool_;
    QThreadPool maintenancePool_;
};

} // namespace ketupaview::ui
