#include "collection_position_writer.h"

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
    pool_.start([store = store_, write = write_, positions = std::move(positions)] {
        for (const Position &position : positions) {
            (void)write(store, position.collectionLocation, position.lastPageIndex,
                        position.totalPages);
        }
    });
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
