#pragma once

#include <ketupaview/archive/archive_backend.h>
#include <ketupaview/core/collection_navigator.h>
#include <ketupaview/core/image_sequence.h>

#include <QString>
#include <QByteArray>
#include <QFileInfo>
#include <QFileInfoList>
#include <QStringList>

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
// For a directory the revision fingerprints only the files whose suffix is
// in `pageExtensions`; an archive's revision ignores them.
[[nodiscard]] CollectionRevision collectionRevision(const QString &path,
                                                    CollectionKind kind,
                                                    const QStringList &pageExtensions);
// Size + modification time of a plain image file; invalid if it is not a
// readable regular file.
[[nodiscard]] CollectionRevision imageFileRevision(const QString &path);
// Revision that decoded pixels depend on: the outer archive for an archive
// entry (via archiveRevision, normally collectionRevision) or the file itself.
[[nodiscard]] CollectionRevision imageSourceRevision(
    const ImageReference &source,
    const std::function<CollectionRevision(const QString &, CollectionKind)> &archiveRevision);
[[nodiscard]] std::vector<ImageReference> folderImages(const QString &path,
                                                      const QStringList &pageExtensions);
[[nodiscard]] std::vector<ImageReference> archivePages(const QString &archivePath,
                                                      const QStringList &pageExtensions);
// Page references for an archive listing, carrying the archive revision and
// the ZIP locator data of each entry.
[[nodiscard]] std::vector<ImageReference> archiveListingPages(
    const QString &archivePath, const ketupaview::archive::ListingResult &listing);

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
