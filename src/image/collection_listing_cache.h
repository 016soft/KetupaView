#pragma once

#include "image_source_catalog.h"

#include <ketupaview/core/image_cache_budget.h>

#include <QCache>
#include <QQueue>
#include <QSet>

#include <memory>
#include <optional>
#include <vector>

namespace ketupaview::ui {

class CollectionListingCache final {
public:
    enum class LookupStatus {
        Hit,
        Miss,
        Stale,
        Unverifiable,
    };

    struct Lookup final {
        LookupStatus status = LookupStatus::Miss;
        std::shared_ptr<const std::vector<ImageReference>> pages;
    };

    struct Snapshot final {
        CollectionRevision revision;
        std::shared_ptr<const std::vector<ImageReference>> pages;
    };

    CollectionListingCache();

    // An entry made under other page formats (PageFormats::revision) is
    // stale like one whose collection changed.
    [[nodiscard]] Lookup lookup(const QString &location, CollectionKind kind,
                                const CollectionRevision &revision,
                                quint64 pageFormatsRevision);
    [[nodiscard]] std::optional<Snapshot> snapshot(const QString &location,
                                                   CollectionKind kind);
    [[nodiscard]] std::shared_ptr<const std::vector<ImageReference>> store(
        const QString &location, CollectionKind kind, const CollectionRevision &revision,
        quint64 pageFormatsRevision, std::vector<ImageReference> pages);
    void invalidate(const QString &location);
    void clear();
    [[nodiscard]] int entryCount() const noexcept;
    [[nodiscard]] qint64 estimatedBytes() const noexcept;

    static constexpr int MaxEntries = 128;
    static constexpr int MaxCostKiB = ketupaview::DefaultCollectionListingCacheBudgetKiB;

    void setMaximumCostKiB(int costKiB);

private:
    struct Entry final {
        CollectionKind kind = CollectionKind::Directory;
        CollectionRevision revision;
        quint64 pageFormatsRevision = 0;
        std::shared_ptr<const std::vector<ImageReference>> pages;
        qint64 estimatedBytes = 0;
    };

    [[nodiscard]] static QString keyFor(const QString &location, CollectionKind kind);
    [[nodiscard]] static qint64 estimateBytes(const std::vector<ImageReference> &pages);
    void touch(const QString &key);
    void pruneQueue();

    QCache<QString, Entry> entries_{MaxCostKiB};
    int maximumCostKiB_ = MaxCostKiB;
    QQueue<QString> leastToMostRecent_;
};

} // namespace ketupaview::ui
