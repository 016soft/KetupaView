#pragma once

#include "image_decoder.h"
#include "image_source_catalog.h"
#include "../performance/navigation_performance.h"

#include <ketupaview/archive/archive_backend.h>
#include <ketupaview/core/collection_navigator.h>
#include <ketupaview/core/image_cache_budget.h>
#include <ketupaview/core/image_sequence.h>

#include <QObject>
#include <QCache>
#include <QSet>
#include <QStringList>
#include <QThreadPool>

#include <atomic>
#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace ketupaview::ui {

struct ImageLoadingFileOperations final {
    CollectionDiscoveryOperations collectionDiscovery;
    std::function<std::vector<ImageReference>(const QString &)> listFolder;
    std::function<ketupaview::archive::ListingResult(const QString &, const QStringList &)>
        listArchive;
    std::function<CollectionRevision(const QString &, CollectionKind)> getRevision;
    std::function<ImageDecodeResult(const ImageReference &, bool, std::int64_t)> decode;
};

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

    explicit ImageLoadingController(QObject *parent = nullptr,
                                    ImageLoadingFileOperations operations = {});

    void requestImage(const ImageReference &source, bool resetSequence, bool autoOrientation,
                      ImageReadyCallback callback, NavigationOperationId operationId = 0);
    void requestArchiveListing(const QString &path, const QStringList &extensions,
                               ArchiveReadyCallback callback,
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
    void cancelCurrentImageRequest() noexcept;
    void cancelQueuedArchiveListings() noexcept;
    void cancelQueuedFolderListings() noexcept;
    void prefetchNeighbors(const ImageSequence &sequence, bool autoOrientation);
    void setCollectionNavigationBusy(bool busy) noexcept;

    [[nodiscard]] QImage *cachedImage(const ImageReference &source,
                                      bool autoOrientation = false);
    void cacheImage(const ImageReference &source, const QImage &image,
                    bool autoOrientation = false);
    [[nodiscard]] int pendingLoadCount() const noexcept;
    [[nodiscard]] bool currentImageRequestPending() const noexcept;
    [[nodiscard]] bool waitForPendingLoads(int timeoutMilliseconds);

    void setCacheMaximumCostKiB(int costKiB);
    void setMaxArchiveImageEntryBytes(std::int64_t maxBytes) noexcept;
    [[nodiscard]] int cacheMaximumCostKiB() const noexcept;
    [[nodiscard]] int cacheCostKiB() const noexcept;

private:
    // Queued listings come from independent owners (page sequence, candidate
    // probing, folder open). Identical requests share one worker run, and
    // every callback is invoked exactly once unless the queue is cancelled.
    static constexpr std::size_t MaxQueuedListings = 8;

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
        CollectionRevision revision;
        std::int64_t maxArchiveImageEntryBytes = ketupaview::archive::MaxImageEntryBytes;
    };

    template <typename Result, typename Worker, typename Completion>
    void runAsync(QThreadPool &pool, Worker worker, Completion completion);

    void startArchiveListing(PendingArchiveListing request);
    void startFolderListing(PendingFolderListing request);
    void startImageRequest(PendingImageRequest request);
    [[nodiscard]] quint64 beginImageLoad();
    [[nodiscard]] CollectionRevision sourceRevision(const ImageReference &source) const;
    [[nodiscard]] QString decodedImageCacheKey(const ImageReference &source,
                                               bool autoOrientation,
                                               std::int64_t archiveLimitBytes,
                                               const CollectionRevision &revision) const;
    void cacheImageByKey(const QString &cacheKey, const QImage &image);
    void cancelPrefetch() noexcept;
    void prefetchImage(const ImageReference &source, bool autoOrientation);

    QCache<QString, QImage> imageCache_{ketupaview::DefaultDecodedImageCacheBudgetKiB};
    QSet<QString> prefetchingImages_;
    quint64 imageGeneration_ = 0;
    quint64 collectionGeneration_ = 0;
    quint64 prefetchGeneration_ = 0;
    int pendingLoads_ = 0;
    bool collectionNavigationBusy_ = false;
    int activeArchiveListingCount_ = 0;
    std::deque<PendingArchiveListing> queuedArchiveListings_;
    int activeFolderListingCount_ = 0;
    std::deque<PendingFolderListing> queuedFolderListings_;
    std::int64_t maxArchiveImageEntryBytes_ = ketupaview::archive::MaxImageEntryBytes;
    int activeImageRequestCount_ = 0;
    std::optional<PendingImageRequest> pendingImageRequest_;
    ImageLoadingFileOperations operations_;
    std::shared_ptr<std::atomic<quint64>> imageGenerationToken_{
        std::make_shared<std::atomic<quint64>>(0)};
    std::shared_ptr<std::atomic<quint64>> prefetchGenerationToken_{
        std::make_shared<std::atomic<quint64>>(0)};
    QThreadPool threadPool_;
    QThreadPool imageThreadPool_;
    QThreadPool archiveThreadPool_;
    QThreadPool folderThreadPool_;
    QThreadPool prefetchThreadPool_;
};

} // namespace ketupaview::ui
