#include "archive_member_read.h"

#include "archive/archive_format.h"

#include <QCoreApplication>
#include <QFileInfo>

namespace ketupaview::ui {
namespace {

QString fromUtf8(const std::string &value)
{
    return QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size()));
}

} // namespace

ketupaview::archive::ReadResult readArchiveMember(const ImageReference &source,
                                                  std::int64_t maxBytes,
                                                  ketupaview::archive::MemberSink *sink)
{
    const QString archivePath = fromUtf8(source.containerPath);
    const QString entryPath = fromUtf8(source.entryPath);
    const auto archiveFormat = ketupaview::archive::archiveFormatForPath(archivePath);
    const bool validateGenericArchiveRevision =
        archiveFormat != ketupaview::archive::ArchiveFormat::Zip &&
        archiveFormat != ketupaview::archive::ArchiveFormat::Cbz;
    const auto archiveMatchesListing = [&source, &archivePath,
                                        validateGenericArchiveRevision] {
        if (!validateGenericArchiveRevision) {
            // ZIP/CBZ's indexed libzip path already validates its own snapshot;
            // avoid adding metadata I/O to that optimized read path.
            return true;
        }
        if (source.sourceSizeBytes < 0 || source.sourceModifiedTimeMs < 0) {
            return true;
        }
        const QFileInfo current(archivePath);
        return current.isFile() && current.size() == source.sourceSizeBytes &&
               current.lastModified().toMSecsSinceEpoch() == source.sourceModifiedTimeMs;
    };
    if (!archiveMatchesListing()) {
        ketupaview::archive::ReadResult changed;
        changed.backendAvailable = ketupaview::archive::isAvailable();
        changed.error = QCoreApplication::translate(
            "ImageDecoder", "Archive changed since its images were listed");
        return changed;
    }
    ketupaview::archive::ReadResult result;
    if (source.zipCentralDirectoryIndex >= 0) {
        const ketupaview::archive::ZipEntryLocator locator{
            source.zipCentralDirectoryIndex, source.zipListingArchiveSizeBytes,
            source.zipListingArchiveModifiedTimeMs, source.fileSizeBytes,
            source.modifiedTimeSeconds, source.zipCrc32};
        result = ketupaview::archive::readImageEntry(archivePath, entryPath, locator, maxBytes,
                                                     sink);
    } else {
        result = ketupaview::archive::readImageEntry(archivePath, entryPath, maxBytes, sink);
    }
    if (!archiveMatchesListing()) {
        result.bytes.clear();
        result.error = QCoreApplication::translate(
            "ImageDecoder", "Archive changed while an image was being read");
        result.sizeLimitExceeded = false;
    }
    return result;
}

} // namespace ketupaview::ui
