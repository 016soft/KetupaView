#pragma once

#include "collection_position_store.h"

#include <QHash>
#include <QObject>
#include <QString>
#include <QThreadPool>
#include <QTimer>

#include <cstddef>
#include <functional>

namespace ketupaview::ui {

// Writes remembered reading positions without file system access on the GUI
// thread. The newest position of each collection waits in memory and is
// written by one background worker (so writes stay in order) after a short
// delay, as soon as another collection is recorded, or on flush(). The
// window flushes and waits, with a timeout, when it closes; the destructor
// flushes and waits for the worker. After the first write of a session (and
// after the limit changes) the worker also prunes the store to its maximum
// number of entries (CollectionPositionStore::prune). Counting and clearing the stored
// positions run on the same worker and report back on the GUI thread.
class CollectionPositionWriter final : public QObject {
public:
    // Replaces CollectionPositionStore::write in tests.
    using WriteOperation = std::function<bool(const CollectionPositionStore &, const QString &,
                                              std::size_t, std::size_t)>;

    explicit CollectionPositionWriter(int delayMilliseconds = DefaultDelayMilliseconds,
                                      WriteOperation write = {}, QObject *parent = nullptr);
    ~CollectionPositionWriter() override;

    // Flushes what is pending under the old settings first.
    void setDirectory(QString directory);
    void setKey(QByteArray key);
    // Rewrites files of the older, clear-text format (see
    // CollectionPositionStore::migrateLegacy) on the worker.
    void migrateLegacy();
    // Negative keeps every position. A changed limit is applied after the
    // next write.
    void setMaximumEntries(int entries);
    void record(const QString &collectionLocation, std::size_t lastPageIndex,
                std::size_t totalPages);
    // Starts writing every pending position now.
    void flush();
    // flush(), then waits for the worker. False when it did not finish in time.
    [[nodiscard]] bool flushAndWait(int timeoutMilliseconds);
    [[nodiscard]] int pendingCount() const noexcept;
    // How many positions are stored, after the pending ones are written.
    void countStored(std::function<void(int)> done);
    // Forgets the pending positions and removes the stored ones; reports how
    // many files were removed.
    void clearStored(std::function<void(int)> done);

    static constexpr int DefaultDelayMilliseconds = 2000;

private:
    struct Position final {
        QString collectionLocation;
        std::size_t lastPageIndex = 0;
        std::size_t totalPages = 0;
    };

    CollectionPositionStore store_;
    WriteOperation write_;
    QHash<QString, Position> pending_;
    QString lastCollectionKey_;
    bool prunedThisSession_ = false;
    QTimer delay_;
    QThreadPool pool_;
};

} // namespace ketupaview::ui
