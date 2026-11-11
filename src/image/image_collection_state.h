#pragma once

#include "collection_listing_cache.h"
#include "collection_position_store.h"
#include "collection_position_writer.h"

#include <ketupaview/core/image_sequence.h>

#include <QString>

#include <QHash>
#include <functional>
#include <memory>
#include <vector>

namespace ketupaview::ui {

class ImageCollectionState final {
public:
    // UI-thread-only state; worker threads return archive listings to be committed here.
    void clearArchivePages(const QString &archivePath);
    // Drops every cached listing, for when the set of page formats changes.
    void clearListings();
    void setListingCacheMaximumCostKiB(int costKiB);
    [[nodiscard]] CollectionListingCache::Lookup cachedListing(
        const QString &location, CollectionKind kind, const CollectionRevision &revision,
        quint64 pageFormatsRevision);
    [[nodiscard]] std::optional<CollectionListingCache::Snapshot> listingSnapshot(
        const QString &location, CollectionKind kind);
    [[nodiscard]] std::shared_ptr<const std::vector<ImageReference>> storeArchivePages(
        const QString &archivePath, const CollectionRevision &revision,
        quint64 pageFormatsRevision, std::vector<ImageReference> pages);
    [[nodiscard]] std::shared_ptr<const std::vector<ImageReference>> storeFolderPages(
        const QString &folderPath, const CollectionRevision &revision,
        quint64 pageFormatsRevision, std::vector<ImageReference> pages);
    [[nodiscard]] ImageReference preferredPage(
        const std::vector<ImageReference> &pages, const QString &collectionLocation,
        bool rememberCollectionPosition) const;
    void rememberPage(const ImageReference &page, bool rememberCollectionPosition);
    // Where positions are kept and the key their file names derive from;
    // starts migrating files of the older format in the background.
    void setPositionStore(QString directory, QByteArray key);
    // Queues the position for CollectionPositionWriter; false when there is
    // nothing to remember.
    bool recordPagePosition(const ImageReference &page, std::size_t lastPageIndex,
                            std::size_t totalPages, bool rememberCollectionPosition);
    // Writes queued positions now and waits for them, at most the timeout.
    [[nodiscard]] bool flushPagePositions(int timeoutMilliseconds);
    void setPositionLimit(int maximumEntries);
    // Asynchronous, reported on the GUI thread (see CollectionPositionWriter).
    void countStoredPositions(std::function<void(int)> done);
    void clearStoredPositions(std::function<void(int)> done);
    [[nodiscard]] qint64 listingCacheEstimatedBytes() const noexcept;
    [[nodiscard]] int listingCacheEntryCount() const noexcept;

private:
    CollectionListingCache listingCache_;
    QHash<QString, QString> rememberedPages_;
    CollectionPositionStore positionStore_;
    CollectionPositionWriter positionWriter_;
};

} // namespace ketupaview::ui
