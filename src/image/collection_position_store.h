#pragma once

#include <QDateTime>
#include <QFileInfoList>
#include <QString>

#include <cstddef>
#include <optional>

namespace ketupaview::ui {

// One small JSON file per collection, named by the SHA-256 of its path, with
// the last viewed page. A value type: copies are used on worker threads.
class CollectionPositionStore final {
public:
    // At most this many positions are kept (the most recently written).
    static constexpr int MaximumStoredPositions = 2000;

    void setDirectory(QString directory);
    // Positions not written for this many days are not restored and are
    // removed by prune(); 0 keeps them for ever.
    void setMaximumAgeDays(int days);

    [[nodiscard]] std::optional<std::size_t> read(
        const QString &collectionPath, std::size_t totalPages) const;
    [[nodiscard]] bool write(const QString &collectionPath, std::size_t lastPageIndex,
                             std::size_t totalPages) const;

    // File system work for the background (CollectionPositionWriter); each
    // touches only files named like the ones write() creates.
    [[nodiscard]] int storedCount() const;
    // Removes positions beyond MaximumStoredPositions (oldest first) and
    // those older than the maximum age. Returns how many were removed.
    int prune(const QDateTime &now = QDateTime::currentDateTimeUtc()) const;
    // Removes every stored position. Returns how many were removed.
    int clear() const;

private:
    [[nodiscard]] QString stateFilePath(const QString &collectionPath) const;
    [[nodiscard]] QFileInfoList storedFiles() const;
    [[nodiscard]] bool expired(const QFileInfo &file, const QDateTime &now) const;

    QString directory_;
    int maximumAgeDays_ = 0;
};

} // namespace ketupaview::ui
