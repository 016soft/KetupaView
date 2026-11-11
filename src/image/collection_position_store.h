#pragma once

#include <QByteArray>
#include <QFileInfoList>
#include <QString>

#include <cstddef>
#include <optional>

namespace ketupaview::ui {

// One small JSON file per collection with its last viewed page. Neither the
// file name nor the content shows which collection it belongs to: the name is
// an HMAC-SHA256 of the normalized collection path under a per-installation
// key, and the file holds a second, independent HMAC to detect name
// collisions. Someone who reads only this directory cannot list what was
// opened; someone who also has the key (in the settings file) can still test
// a guessed path.
//
// Files of the older format (named by the plain SHA-256 of the path and
// holding the path itself) are still read; migrateLegacy() rewrites them.
// A value type: copies are used on worker threads.
class CollectionPositionStore final {
public:
    void setDirectory(QString directory);
    // The per-installation key (ViewerSettingsStore keeps it). Positions
    // written under one key cannot be read under another.
    void setKey(QByteArray key);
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
    // Rewrites every file of the older, clear-text format in the current
    // format (keeping its modification time) and removes it. Returns how
    // many were migrated.
    int migrateLegacy() const;

private:
    [[nodiscard]] QByteArray digest(const char *purpose, const QString &collectionPath) const;
    [[nodiscard]] QString stateFilePath(const QString &collectionPath) const;
    [[nodiscard]] QString legacyStateFilePath(const QString &collectionPath) const;
    [[nodiscard]] QFileInfoList storedFiles() const;

    QString directory_;
    QByteArray key_;
    int maximumEntries_ = -1;
};

} // namespace ketupaview::ui
