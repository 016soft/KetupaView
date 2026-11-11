#include "collection_position_writer.h"

#include "background_task.h"

#include <ketupaview/core/collection_path.h>

#include <QDeadlineTimer>
#include <QRunnable>

#include <utility>
#include <vector>

namespace ketupaview::ui {

CollectionPositionWriter::CollectionPositionWriter(int delayMilliseconds, WriteOperation write,
                                                   QObject *parent)
    : QObject(parent)
    , write_(std::move(write))
{
    if (!write_) {
        write_ = [](const CollectionPositionStore &store, const QString &location,
                    std::size_t index, std::size_t total) {
            return store.write(location, index, total);
        };
    }
    pool_.setMaxThreadCount(1);
    delay_.setSingleShot(true);
    delay_.setInterval(delayMilliseconds);
    connect(&delay_, &QTimer::timeout, this, &CollectionPositionWriter::flush);
}

CollectionPositionWriter::~CollectionPositionWriter()
{
    flush();
    pool_.waitForDone();
}

void CollectionPositionWriter::setDirectory(QString directory)
{
    // Positions recorded so far belong to the old directory.
    flush();
    store_.setDirectory(std::move(directory));
    prunedThisSession_ = false;
}

void CollectionPositionWriter::setKey(QByteArray key)
{
    flush();
    store_.setKey(std::move(key));
}

void CollectionPositionWriter::migrateLegacy()
{
    pool_.start([store = store_] { (void)store.migrateLegacy(); });
}

void CollectionPositionWriter::setMaximumEntries(int entries)
{
    store_.setMaximumEntries(entries);
    prunedThisSession_ = false;
}

void CollectionPositionWriter::record(const QString &collectionLocation,
                                      std::size_t lastPageIndex, std::size_t totalPages)
{
    const QString key = ketupaview::normalizedCollectionPath(collectionLocation);
    if (!lastCollectionKey_.isEmpty() && key != lastCollectionKey_) {
        // Leaving a collection: its last position is final, write it now.
        flush();
    }
    lastCollectionKey_ = key;
    pending_.insert(key, {collectionLocation, lastPageIndex, totalPages});
    delay_.start();
}

void CollectionPositionWriter::flush()
{
    delay_.stop();
    if (pending_.isEmpty()) {
        return;
    }
    std::vector<Position> positions;
    positions.reserve(static_cast<std::size_t>(pending_.size()));
    for (const Position &position : std::as_const(pending_)) {
        positions.push_back(position);
    }
    pending_.clear();
    const bool prune = !prunedThisSession_;
    prunedThisSession_ = true;
    pool_.start([store = store_, write = write_, positions = std::move(positions), prune] {
        bool wrote = false;
        for (const Position &position : positions) {
            wrote = write(store, position.collectionLocation, position.lastPageIndex,
                          position.totalPages) ||
                    wrote;
        }
        if (prune && wrote) {
            (void)store.prune();
        }
    });
}

void CollectionPositionWriter::countStored(std::function<void(int)> done)
{
    flush();
    startBackgroundTask<int>(this, pool_, [store = store_] { return store.storedCount(); },
                             [done = std::move(done)](int count) { done(count); });
}

void CollectionPositionWriter::clearStored(std::function<void(int)> done)
{
    delay_.stop();
    pending_.clear();
    startBackgroundTask<int>(this, pool_, [store = store_] { return store.clear(); },
                             [done = std::move(done)](int removed) { done(removed); });
}

bool CollectionPositionWriter::flushAndWait(int timeoutMilliseconds)
{
    flush();
    return pool_.waitForDone(QDeadlineTimer(timeoutMilliseconds));
}

int CollectionPositionWriter::pendingCount() const noexcept
{
    return static_cast<int>(pending_.size());
}

} // namespace ketupaview::ui
