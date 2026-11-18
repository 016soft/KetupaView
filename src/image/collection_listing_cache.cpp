#include "collection_listing_cache.h"

#include <ketupaview/core/collection_path.h>

#include <QDir>

#include <algorithm>
#include <limits>
#include <utility>

namespace ketupaview::ui {

CollectionListingCache::CollectionListingCache() = default;

CollectionListingCache::Lookup CollectionListingCache::lookup(
    const QString &location, CollectionKind kind, const CollectionRevision &revision,
    quint64 pageFormatsRevision)
{
    const QString key = keyFor(location, kind);
    Entry *entry = entries_.object(key);
    if (entry == nullptr) {
        return {revision.valid ? LookupStatus::Miss : LookupStatus::Unverifiable, {}};
    }
    if (!revision.valid) {
        entries_.remove(key);
        leastToMostRecent_.removeAll(key);
        return {LookupStatus::Unverifiable, {}};
    }
    if (entry->kind != kind || entry->revision != revision ||
        entry->pageFormatsRevision != pageFormatsRevision) {
        entries_.remove(key);
        leastToMostRecent_.removeAll(key);
        return {LookupStatus::Stale, {}};
    }
    touch(key);
    return {LookupStatus::Hit, entry->pages};
}

std::optional<CollectionListingCache::Snapshot> CollectionListingCache::snapshot(
    const QString &location, CollectionKind kind)
{
    const QString key = keyFor(location, kind);
    Entry *entry = entries_.object(key);
    if (entry == nullptr) {
        return std::nullopt;
    }
    touch(key);
    return Snapshot{entry->revision, entry->pages};
}

std::shared_ptr<const std::vector<ImageReference>> CollectionListingCache::store(
    const QString &location, CollectionKind kind, const CollectionRevision &revision,
    quint64 pageFormatsRevision, std::vector<ImageReference> pages)
{
    auto sharedPages = std::make_shared<const std::vector<ImageReference>>(std::move(pages));
    const QString key = keyFor(location, kind);
    entries_.remove(key);
    leastToMostRecent_.removeAll(key);
    if (!revision.valid || sharedPages->empty()) {
        pruneQueue();
        return sharedPages;
    }

    const qint64 bytes = estimateBytes(*sharedPages);
    if (bytes > static_cast<qint64>(maximumCostKiB_) * 1024) {
        pruneQueue();
        return sharedPages;
    }
    const qint64 costKiB = std::max<qint64>(1, (bytes + 1023) / 1024);
    if (costKiB > maximumCostKiB_) {
        pruneQueue();
        return sharedPages;
    }

    auto *entry = new Entry{kind, revision, pageFormatsRevision, sharedPages, bytes};
    entries_.insert(key, entry, static_cast<int>(costKiB));
    touch(key);
    pruneQueue();
    while (entries_.size() > MaxEntries && !leastToMostRecent_.isEmpty()) {
        const QString oldest = leastToMostRecent_.dequeue();
        if (entries_.contains(oldest)) {
            entries_.remove(oldest);
        }
    }
    pruneQueue();
    return sharedPages;
}

void CollectionListingCache::invalidate(const QString &location)
{
    const QString directoryKey = keyFor(location, CollectionKind::Directory);
    const QString archiveKey = keyFor(location, CollectionKind::Archive);
    entries_.remove(directoryKey);
    entries_.remove(archiveKey);
    leastToMostRecent_.removeAll(directoryKey);
    leastToMostRecent_.removeAll(archiveKey);
    pruneQueue();
}

void CollectionListingCache::clear()
{
    entries_.clear();
    leastToMostRecent_.clear();
}

int CollectionListingCache::entryCount() const noexcept
{
    return entries_.size();
}

void CollectionListingCache::setMaximumCostKiB(int costKiB)
{
    maximumCostKiB_ = std::max(0, costKiB);
    entries_.setMaxCost(maximumCostKiB_);
    pruneQueue();
}

qint64 CollectionListingCache::estimatedBytes() const noexcept
{
    return static_cast<qint64>(entries_.totalCost()) * 1024;
}

QString CollectionListingCache::keyFor(const QString &location, CollectionKind kind)
{
    const QString normalized = normalizedCollectionPath(location);
    const QChar kindPrefix = kind == CollectionKind::Archive ? QLatin1Char('A')
                                                              : QLatin1Char('D');
    QString key;
    key.append(kindPrefix);
    key.append(QChar(0));
    key.append(normalized);
    return key;
}

qint64 CollectionListingCache::estimateBytes(const std::vector<ImageReference> &pages)
{
    qint64 bytes = static_cast<qint64>(pages.capacity()) *
                   static_cast<qint64>(sizeof(ImageReference));
    for (const ImageReference &page : pages) {
        const qint64 paths = static_cast<qint64>(page.containerPath.capacity()) +
                             static_cast<qint64>(page.entryPath.capacity());
        if (paths > (std::numeric_limits<qint64>::max)() - bytes) {
            return (std::numeric_limits<qint64>::max)();
        }
        bytes += paths;
    }
    return bytes + static_cast<qint64>(sizeof(Entry));
}

void CollectionListingCache::touch(const QString &key)
{
    leastToMostRecent_.removeAll(key);
    leastToMostRecent_.enqueue(key);
}

void CollectionListingCache::pruneQueue()
{
    QQueue<QString> liveKeys;
    QSet<QString> seen;
    while (!leastToMostRecent_.isEmpty()) {
        const QString key = leastToMostRecent_.dequeue();
        if (entries_.contains(key) && !seen.contains(key)) {
            seen.insert(key);
            liveKeys.enqueue(key);
        }
    }
    leastToMostRecent_ = std::move(liveKeys);
}

} // namespace ketupaview::ui
