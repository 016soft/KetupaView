#include "image_collection_state.h"

#include "image_source_catalog.h"

#include <QDir>
#include <QFileInfo>

#include <algorithm>
#include <utility>

namespace ketupaview::ui {
namespace {

QString normalizedCollectionKey(QString path)
{
    path = QDir::cleanPath(QDir::fromNativeSeparators(path));
#if defined(Q_OS_WIN)
    path = path.toCaseFolded();
#endif
    return path;
}

} // namespace

void ImageCollectionState::clearArchivePages(const QString &archivePath)
{
    listingCache_.invalidate(archivePath);
}

void ImageCollectionState::clearListings()
{
    listingCache_.clear();
}

void ImageCollectionState::setListingCacheMaximumCostKiB(int costKiB)
{
    listingCache_.setMaximumCostKiB(costKiB);
}

CollectionListingCache::Lookup ImageCollectionState::cachedListing(
    const QString &location, CollectionKind kind, const CollectionRevision &revision,
    quint64 pageFormatsRevision)
{
    return listingCache_.lookup(location, kind, revision, pageFormatsRevision);
}

std::optional<CollectionListingCache::Snapshot> ImageCollectionState::listingSnapshot(
    const QString &location, CollectionKind kind)
{
    return listingCache_.snapshot(location, kind);
}

std::shared_ptr<const std::vector<ImageReference>> ImageCollectionState::storeArchivePages(
    const QString &archivePath, const CollectionRevision &revision,
    quint64 pageFormatsRevision, std::vector<ImageReference> pages)
{
    return listingCache_.store(archivePath, CollectionKind::Archive, revision,
                               pageFormatsRevision, std::move(pages));
}

std::shared_ptr<const std::vector<ImageReference>> ImageCollectionState::storeFolderPages(
    const QString &folderPath, const CollectionRevision &revision,
    quint64 pageFormatsRevision, std::vector<ImageReference> pages)
{
    return listingCache_.store(folderPath, CollectionKind::Directory, revision,
                               pageFormatsRevision, std::move(pages));
}

ImageReference ImageCollectionState::preferredPage(
    const std::vector<ImageReference> &pages, const QString &collectionLocation,
    bool rememberCollectionPosition) const
{
    if (pages.empty()) {
        return {};
    }
    if (rememberCollectionPosition) {
        const QString remembered = rememberedPages_.value(
            normalizedCollectionKey(collectionLocation));
        if (!remembered.isNull()) {
            const auto page = std::find_if(
                pages.cbegin(), pages.cend(), [&remembered](const auto &candidate) {
                    return fromUtf8Path(candidate.cacheKey()) == remembered;
                });
            if (page != pages.cend()) {
                return *page;
            }
        }
        const auto savedIndex = positionStore_.read(collectionLocation, pages.size());
        if (savedIndex) {
            return pages[*savedIndex];
        }
    }
    return pages.front();
}

void ImageCollectionState::rememberPage(const ImageReference &page,
                                        bool rememberCollectionPosition)
{
    if (!rememberCollectionPosition || page.containerPath.empty()) {
        return;
    }
    const QString containerPath = fromUtf8Path(page.containerPath);
    const QString collectionLocation = page.isArchiveEntry()
                                           ? containerPath
                                           : QFileInfo(containerPath).absolutePath();
    rememberedPages_.insert(normalizedCollectionKey(collectionLocation),
                            fromUtf8Path(page.cacheKey()));
}

void ImageCollectionState::setPositionStore(QString directory, QByteArray key)
{
    positionStore_.setDirectory(directory);
    positionStore_.setKey(key);
    positionWriter_.setDirectory(std::move(directory));
    positionWriter_.setKey(std::move(key));
    positionWriter_.migrateLegacy();
}

bool ImageCollectionState::recordPagePosition(const ImageReference &page,
                                              std::size_t lastPageIndex,
                                              std::size_t totalPages,
                                              bool rememberCollectionPosition)
{
    if (!rememberCollectionPosition || page.containerPath.empty()) {
        return false;
    }
    const QString containerPath = fromUtf8Path(page.containerPath);
    const QString collectionLocation = page.isArchiveEntry()
                                           ? containerPath
                                           : QFileInfo(containerPath).absolutePath();
    positionWriter_.record(collectionLocation, lastPageIndex, totalPages);
    return true;
}

bool ImageCollectionState::flushPagePositions(int timeoutMilliseconds)
{
    return positionWriter_.flushAndWait(timeoutMilliseconds);
}

void ImageCollectionState::setPositionLimit(int maximumEntries)
{
    positionWriter_.setMaximumEntries(maximumEntries);
}

void ImageCollectionState::countStoredPositions(std::function<void(int)> done)
{
    positionWriter_.countStored(std::move(done));
}

void ImageCollectionState::clearStoredPositions(std::function<void(int)> done)
{
    // The positions remembered in this session go too.
    rememberedPages_.clear();
    positionWriter_.clearStored(std::move(done));
}

qint64 ImageCollectionState::listingCacheEstimatedBytes() const noexcept
{
    return listingCache_.estimatedBytes();
}

int ImageCollectionState::listingCacheEntryCount() const noexcept
{
    return listingCache_.entryCount();
}

} // namespace ketupaview::ui
