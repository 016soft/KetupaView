#pragma once

#include <ketupaview/core/collection_navigator.h>
#include <ketupaview/core/image_sequence.h>

#include <QString>
#include <QByteArray>
#include <QFileInfo>
#include <QFileInfoList>

#include <functional>
#include <string>
#include <vector>

namespace ketupaview::ui {

struct CollectionRevision final {
    std::int64_t sizeBytes = -1;
    std::int64_t modifiedTimeMs = -1;
    bool valid = false;
    QByteArray metadataFingerprint;

    friend bool operator==(const CollectionRevision &, const CollectionRevision &) = default;
};

[[nodiscard]] std::string toUtf8Path(const QString &path);
[[nodiscard]] QString fromUtf8Path(const std::string &path);
[[nodiscard]] QString collectionLocationForSource(const ImageReference &source);
[[nodiscard]] CollectionRevision collectionRevision(const QString &path,
                                                    CollectionKind kind);
[[nodiscard]] std::vector<ImageReference> folderImages(const QString &path);
[[nodiscard]] std::vector<ImageReference> archivePages(const QString &archivePath);

struct CollectionDirectoryListing final {
    enum class Status {
        Ready,
        InvalidParent,
        CannotEnumerate,
    };

    Status status = Status::Ready;
    QFileInfoList entries;
    QString diagnostic;
};

struct CollectionDiscoveryResult final {
    enum class Status {
        Ready,
        InvalidParent,
        CannotEnumerate,
    };

    std::vector<ImageCollection> candidates;
    QString parentDirectory;
    QString currentLocation;
    Status status = Status::Ready;
    QString diagnostic;
};

// Injectable filesystem operations keep discovery fault-testable. The content
// readers are intentionally not called by collection discovery; they are
// present so tests can assert that discovery never scans candidates.
struct CollectionDiscoveryOperations final {
    std::function<CollectionDirectoryListing(const QString &)> enumerateDirectory;
    std::function<std::vector<ImageReference>(const QString &)> readFolderImages;
    std::function<std::vector<ImageReference>(const QString &)> readArchivePages;
};

[[nodiscard]] CollectionDiscoveryResult collectionsForSource(
    const ImageReference &source, CollectionDiscoveryOperations operations = {});

} // namespace ketupaview::ui
