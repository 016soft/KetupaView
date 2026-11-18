#include "image_source_catalog.h"

#include "image_decoder.h"
#include "../performance/navigation_performance.h"
#include "../platform/document_portal_path.h"

#include <ketupaview/archive/archive_backend.h>
#include <ketupaview/archive/archive_format.h>
#include <ketupaview/core/cancellation.h>
#include <ketupaview/core/collection_path.h>
#include <ketupaview/core/file_name_case.h>
#include <ketupaview/core/natural_order.h>

#include <QDateTime>
#include <QCryptographicHash>
#include <QByteArrayView>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QSet>
#include <QThread>

#include <algorithm>
#include <string>
#include <utility>

namespace ketupaview::ui {

std::string toUtf8Path(const QString &path)
{
    const QByteArray bytes = path.toUtf8();
    return std::string(bytes.constData(), static_cast<std::size_t>(bytes.size()));
}

QString fromUtf8Path(const std::string &path)
{
    return QString::fromUtf8(path.data(), static_cast<qsizetype>(path.size()));
}

namespace {

QString normalizedLocation(const QString &path)
{
    return normalizedCollectionPath(path);
}

CollectionDirectoryListing enumerateCollectionDirectory(const QString &path)
{
    const QFileInfo parent(path);
    if (!parent.exists() || !parent.isDir()) {
        return {CollectionDirectoryListing::Status::InvalidParent, {},
                QCoreApplication::translate("ImageNavigation", "The parent folder is unavailable.")};
    }
    if (!parent.isReadable()) {
        return {CollectionDirectoryListing::Status::CannotEnumerate, {},
                QCoreApplication::translate("ImageNavigation", "The parent folder cannot be read.")};
    }

    const QDir directory(path);
    const QFileInfoList entries = directory.entryInfoList(
        QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Readable, QDir::NoSort);
    return {CollectionDirectoryListing::Status::Ready, entries, {}};
}

} // namespace

QString collectionLocationForSource(const ImageReference &source)
{
    const QFileInfo sourceInfo(fromUtf8Path(source.containerPath));
    return QDir::cleanPath(
        source.isArchiveEntry() ? sourceInfo.absoluteFilePath()
                                : (sourceInfo.isDir() ? sourceInfo.absoluteFilePath()
                                                      : sourceInfo.absolutePath()));
}

std::vector<ImageReference> archiveListingPages(
    const QString &archivePath, const ketupaview::archive::ListingResult &listing)
{
    std::vector<ImageReference> pages;
    pages.reserve(listing.images.size());
    for (const auto &image : listing.images) {
        pages.push_back({toUtf8Path(archivePath), toUtf8Path(image.path),
                         image.uncompressedSize, image.modifiedTimeSeconds,
                         listing.archiveSizeBytes, listing.archiveModifiedTimeMs,
                         image.zipCentralDirectoryIndex, listing.archiveSizeBytes,
                         listing.archiveModifiedTimeMs, image.zipCrc32});
    }
    return pages;
}

CollectionRevision imageFileRevision(const QString &path)
{
    const QFileInfo info(path);
    const QDateTime modified = info.lastModified();
    if (!info.isFile() || !modified.isValid()) {
        return {};
    }
    return {info.size(), modified.toMSecsSinceEpoch(), true};
}

CollectionRevision imageSourceRevision(
    const ImageReference &source,
    const std::function<CollectionRevision(const QString &, CollectionKind)> &archiveRevision)
{
    const QString path = fromUtf8Path(source.containerPath);
    return source.isArchiveEntry() ? archiveRevision(path, CollectionKind::Archive)
                                   : imageFileRevision(path);
}

CollectionRevision collectionRevision(const QString &path, CollectionKind kind,
                                      const QStringList &pageExtensions)
{
    const QFileInfo info(path);
    if (!info.exists() ||
        (kind == CollectionKind::Archive && !info.isFile()) ||
        (kind == CollectionKind::Directory && !info.isDir())) {
        return {};
    }
    const QDateTime modified = info.lastModified();
    if (!modified.isValid()) {
        return {};
    }
    CollectionRevision revision{kind == CollectionKind::Archive ? info.size() : -1,
                                modified.toMSecsSinceEpoch(), true};
    if (kind == CollectionKind::Directory) {
        struct ChildMetadata final {
            QString name;
            qint64 size = -1;
            qint64 modifiedMs = -1;
        };
        QSet<QString> supported;
        for (const QString &extension : pageExtensions) {
            supported.insert(extension);
        }
        const QDir directory(path);
        if (!directory.isReadable()) {
            return {};
        }
        std::vector<ChildMetadata> children;
        const QFileInfoList entries = directory.entryInfoList(QDir::Files | QDir::Readable,
                                                               QDir::NoSort);
        children.reserve(static_cast<std::size_t>(entries.size()));
        for (const QFileInfo &entry : entries) {
            if (cancellationRequested()) {
                return {};
            }
            if (!supported.contains(entry.suffix().toLower())) {
                continue;
            }
            const QDateTime childModified = entry.lastModified();
            children.push_back({entry.fileName(), entry.size(),
                                childModified.isValid() ? childModified.toMSecsSinceEpoch() : -1});
        }
        std::sort(children.begin(), children.end(), [](const auto &left, const auto &right) {
            return left.name < right.name;
        });
        QCryptographicHash fingerprint(QCryptographicHash::Sha256);
        for (const ChildMetadata &child : children) {
            fingerprint.addData(child.name.toUtf8());
            fingerprint.addData(QByteArrayView("\0", 1));
            fingerprint.addData(QByteArray::number(child.size));
            fingerprint.addData(QByteArrayView("\0", 1));
            fingerprint.addData(QByteArray::number(child.modifiedMs));
            fingerprint.addData(QByteArrayView("\0", 1));
        }
        revision.metadataFingerprint = fingerprint.result();
    }
    return revision;
}

OpenTarget inspectOpenTarget(const QString &path)
{
    OpenTarget target;
    // Inside a Flatpak a single opened file arrives through the document
    // portal; its real location is what has the neighbouring images.
    const QFileInfo info(ketupaview::platform::resolveDocumentPortalPath(path));
    target.absolutePath = info.absoluteFilePath();
    if (info.isDir()) {
        target.kind = OpenTarget::Kind::Directory;
        target.readable = QDir(target.absolutePath).isReadable();
    } else if (ketupaview::archive::isArchiveFormat(
                   ketupaview::archive::archiveFormatForPath(target.absolutePath))) {
        target.kind = OpenTarget::Kind::Archive;
    }
    return target;
}

std::vector<ImageReference> folderImages(const QString &path, const QStringList &pageExtensions)
{
    const bool trace = NavigationPerformance::enabled();
    const qint64 started = trace ? NavigationPerformance::nowNs() : 0;
    const QFileInfo current(path);
    const bool directoryInput = current.isDir();
    const QDir directory(directoryInput ? current.absoluteFilePath() : current.absolutePath());
    QSet<QString> supported;
    for (const QString &extension : pageExtensions) {
        supported.insert(extension);
    }

    QStringList paths;
    const QFileInfoList entries = directory.entryInfoList(QDir::Files | QDir::Readable,
                                                           QDir::NoSort);
    for (const QFileInfo &entry : entries) {
        if (cancellationRequested()) {
            return {};
        }
        if (supported.contains(entry.suffix().toLower())) {
            paths.append(entry.absoluteFilePath());
        }
    }
    const QString absoluteCurrent = current.absoluteFilePath();
    // On case-insensitive platforms the requested spelling may differ from
    // the directory entry; appending it would list the same file twice.
    const Qt::CaseSensitivity pathCase = PlatformFileNameCase == FileNameCase::Insensitive
        ? Qt::CaseInsensitive : Qt::CaseSensitive;
    if (!directoryInput && !paths.contains(absoluteCurrent, pathCase)) {
        paths.append(absoluteCurrent);
    }
    std::sort(paths.begin(), paths.end(), [](const QString &left, const QString &right) {
        return compareNaturalNames(QFileInfo(left).fileName(), QFileInfo(right).fileName()) < 0;
    });

    std::vector<ImageReference> result;
    result.reserve(static_cast<std::size_t>(paths.size()));
    for (const QString &entry : paths) {
        // Each entry is a stat call, which is slow on network folders.
        if (cancellationRequested()) {
            return {};
        }
        const QFileInfo info(entry);
        const QDateTime modified = info.lastModified();
        const qint64 modifiedSeconds = modified.isValid() ? modified.toSecsSinceEpoch() : -1;
        result.push_back({toUtf8Path(entry), {}, info.size(), modifiedSeconds, info.size(),
                          modified.isValid() ? modified.toMSecsSinceEpoch() : -1});
    }
    if (trace) {
        NavigationPerformance::record(NavigationPerformance::currentOperation(),
                                      NavigationPerfStage::FolderImageEnumeration, started,
                                      static_cast<qint64>(result.size()),
                                      QCoreApplication::instance() != nullptr &&
                                          QThread::currentThread() ==
                                              QCoreApplication::instance()->thread());
    }
    return result;
}

std::vector<ImageReference> archivePages(const QString &archivePath,
                                         const QStringList &pageExtensions)
{
    const auto listing = ketupaview::archive::listImages(archivePath, pageExtensions);
    if (!listing.error.isEmpty()) {
        return {};
    }
    std::vector<ImageReference> result;
    result.reserve(listing.images.size());
    for (const auto &entry : listing.images) {
        result.push_back({toUtf8Path(archivePath), toUtf8Path(entry.path),
                          entry.uncompressedSize, entry.modifiedTimeSeconds,
                          listing.archiveSizeBytes, listing.archiveModifiedTimeMs,
                          entry.zipCentralDirectoryIndex, listing.archiveSizeBytes,
                          listing.archiveModifiedTimeMs, entry.zipCrc32});
    }
    return result;
}

CollectionDiscoveryResult collectionsForSource(const ImageReference &source,
                                                CollectionDiscoveryOperations operations)
{
    const bool trace = NavigationPerformance::enabled();
    const qint64 started = trace ? NavigationPerformance::nowNs() : 0;
    const bool archiveSource = source.isArchiveEntry();
    const QString currentLocation = collectionLocationForSource(source);
    const QString parentDirectory = QFileInfo(currentLocation).absolutePath();

    if (!operations.enumerateDirectory) {
        operations.enumerateDirectory = enumerateCollectionDirectory;
    }
    CollectionDiscoveryResult result;
    result.parentDirectory = parentDirectory;
    result.currentLocation = currentLocation;
    const CollectionDirectoryListing listing = operations.enumerateDirectory(parentDirectory);
    switch (listing.status) {
    case CollectionDirectoryListing::Status::InvalidParent:
        result.status = CollectionDiscoveryResult::Status::InvalidParent;
        result.diagnostic = listing.diagnostic;
        if (trace) {
            NavigationPerformance::record(NavigationPerformance::currentOperation(),
                                          NavigationPerfStage::CatalogEnumeration, started);
        }
        return result;
    case CollectionDirectoryListing::Status::CannotEnumerate:
        result.status = CollectionDiscoveryResult::Status::CannotEnumerate;
        result.diagnostic = listing.diagnostic;
        if (trace) {
            NavigationPerformance::record(NavigationPerformance::currentOperation(),
                                          NavigationPerfStage::CatalogEnumeration, started);
        }
        return result;
    case CollectionDirectoryListing::Status::Ready:
        break;
    }

    QSet<QString> seen;
    for (const QFileInfo &entry : listing.entries) {
        if (entry.isDir()) {
            if (!entry.isReadable()) {
                continue;
            }
            const QString location = QDir::cleanPath(entry.absoluteFilePath());
            seen.insert(normalizedLocation(location));
            result.candidates.push_back({toUtf8Path(location), toUtf8Path(entry.fileName()),
                                         CollectionKind::Directory});
            continue;
        }
        if (!entry.isFile() || !entry.isReadable()) {
            continue;
        }
        if (!ketupaview::archive::isArchiveFormat(
                ketupaview::archive::archiveFormatForPath(entry.fileName()))) {
            continue;
        }
        const QString location = QDir::cleanPath(entry.absoluteFilePath());
        seen.insert(normalizedLocation(location));
        result.candidates.push_back({toUtf8Path(location), toUtf8Path(entry.fileName()),
                                     CollectionKind::Archive});
    }

    // The current source was already selected/opened. Keep it as the navigation
    // anchor even if a portal does not expose it in its parent listing.
    if (!seen.contains(normalizedLocation(currentLocation))) {
        result.candidates.push_back(
            {toUtf8Path(currentLocation), toUtf8Path(QFileInfo(currentLocation).fileName()),
             archiveSource ? CollectionKind::Archive : CollectionKind::Directory});
    }
    if (trace) {
        NavigationPerformance::record(NavigationPerformance::currentOperation(),
                                      NavigationPerfStage::CatalogEnumeration, started,
                                      static_cast<qint64>(result.candidates.size()));
    }
    return result;
}

} // namespace ketupaview::ui
