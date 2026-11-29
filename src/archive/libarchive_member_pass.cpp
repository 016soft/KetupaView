#include <ketupaview/archive/archive_backend.h>

#include "archive_cancellation.h"
#include "libarchive_entry_reading.h"
#include "libarchive_file_reader.h"
#include "zip_listing_backend.h"

#include <QCoreApplication>
#include <QSet>

#include <memory>

namespace ketupaview::archive {

using namespace detail;

QString readImageEntries(const QString &archivePath, const QStringList &entryPaths,
                         std::int64_t maxBytes, const EntryVisitor &visit)
{
    if (detail::isZipArchivePath(archivePath)) {
        // ZIP members are reached through the central directory; one pass
        // would not save anything.
        for (const QString &entryPath : entryPaths) {
            if (cancellationRequested()) {
                return detail::cancelledArchiveError();
            }
            if (!visit(entryPath, readImageEntry(archivePath, entryPath, maxBytes))) {
                return {};
            }
        }
        return {};
    }
    if (maxBytes < 0) {
        return QCoreApplication::translate("ArchiveErrors", "Invalid archive entry size limit");
    }
    if (const auto error = rar5MetadataError(archivePath)) {
        return *error;
    }
    QSet<QString> wanted;
    for (QString path : entryPaths) {
        wanted.insert(path.replace(QLatin1Char('\\'), QLatin1Char('/')));
    }
    ArchivePerfOperation operation(ketupaview::ui::NavigationPerfStage::ArchiveMemberRead, true);
    detail::LibarchiveFileReader fileReader(archivePath);
    std::unique_ptr<struct archive, decltype(&archive_read_free)> reader(archive_read_new(),
                                                                         archive_read_free);
    QString error;
    if (!reader) {
        return QCoreApplication::translate("ArchiveErrors", "Cannot allocate archive reader");
    }
    if (!fileReader.open(reader.get(), &error)) {
        return error;
    }
    struct archive_entry *entry = nullptr;
    int status = ARCHIVE_OK;
    std::size_t totalEntries = 0;
    while (!wanted.isEmpty() &&
           (status = archive_read_next_header(reader.get(), &entry)) == ARCHIVE_OK) {
        ++operation.headersScanned;
        if (cancellationRequested()) {
            return detail::cancelledArchiveError();
        }
        if (++totalEntries > MaxArchiveEntries) {
            return QCoreApplication::translate("ArchiveErrors", "Archive has too many entries");
        }
        const QString path = normalizedEntryPath(entry);
        if (!wanted.remove(path)) {
            // Skipping a member of a solid stream still decompresses it, but
            // only once for the whole pass.
            ++operation.dataSkipCalls;
            if (archive_read_data_skip(reader.get()) < ARCHIVE_WARN) {
                return archiveError(reader.get(), QCoreApplication::translate(
                                                      "ArchiveErrors", "Cannot scan archive"));
            }
            continue;
        }
        ReadResult result;
        result.backendAvailable = true;
        if (!isRegularUnencryptedFile(reader.get(), entry)) {
            result.error = QCoreApplication::translate(
                "ArchiveErrors", "Archive entry is encrypted or not a regular file");
        } else if (!readCurrentMember(reader.get(), entry, maxBytes, nullptr, operation,
                                      result) &&
                   !result.sizeLimitExceeded) {
            // A failed read leaves the stream unusable; a member over the
            // limit only skips that member.
            (void)visit(path, std::move(result));
            return {};
        }
        if (!visit(path, std::move(result))) {
            return {};
        }
    }
    if (!wanted.isEmpty() && status != ARCHIVE_EOF) {
        return archiveError(reader.get(),
                            QCoreApplication::translate("ArchiveErrors", "Archive scan failed"));
    }
    operation.success = true;
    return {};
}

} // namespace ketupaview::archive
