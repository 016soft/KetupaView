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
    void setDirectory(QString directory);
    // How many positions prune() keeps (the most recently written); a
    // negative value keeps all of them.
    void setMaximumEntries(int entries);

    [[nodiscard]] std::optional<std::size_t> read(
        const QString &collectionPath, std::size_t totalPages) const;
    [[nodiscard]] bool write(const QString &collectionPath, std::size_t lastPageIndex,
                             std::size_t totalPages) const;

    // File system work for the background (CollectionPositionWriter); each
    // touches only files named like the ones write() creates.
    [[nodiscard]] int storedCount() const;
    // Removes the oldest positions beyond the maximum number of entries.
    // Returns how many were removed.
    int prune() const;
    // Removes every stored position. Returns how many were removed.
    int clear() const;

private:
    [[nodiscard]] QString stateFilePath(const QString &collectionPath) const;
    [[nodiscard]] QFileInfoList storedFiles() const;

    QString directory_;
    int maximumEntries_ = -1;
};

} // namespace ketupaview::ui
