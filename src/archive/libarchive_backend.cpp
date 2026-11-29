#include <ketupaview/archive/archive_backend.h>

#include <QCoreApplication>

#include <ketupaview/core/natural_order.h>
#include <ketupaview/archive/archive_format.h>
#include "archive_cancellation.h"
#include "archive_errors.h"
#include "libarchive_entry_reading.h"
#include "libarchive_file_reader.h"
#include "rar5_metadata_scanner.h"
#include "zip_listing_backend.h"
#include "../performance/navigation_performance.h"

#include <QDateTime>
#include <QFileInfo>
#include <QSet>

#include <archive.h>
#include <archive_entry.h>

#include <algorithm>
#include <cstring>
#include <memory>
#include <optional>
#include <cwchar>

namespace ketupaview::archive {
using namespace detail;

bool isAvailable() noexcept
{
    return true;
}

ListingResult listImages(const QString &archivePath, const QStringList &supportedExtensions)
{
    if (detail::isZipArchivePath(archivePath)) {
        return detail::listZipImages(archivePath, supportedExtensions);
    }
    ArchivePerfOperation operation(ketupaview::ui::NavigationPerfStage::ArchiveList);
    ListingResult result;
    result.backendAvailable = true;
    if (const auto error = rar5MetadataError(archivePath)) {
        result.error = *error;
        return result;
    }
    const QFileInfo archiveInfo(archivePath);
    if (archiveInfo.exists() && archiveInfo.isFile()) {
        const QDateTime modified = archiveInfo.lastModified();
        result.archiveSizeBytes = archiveInfo.size();
        result.archiveModifiedTimeMs = modified.isValid() ? modified.toMSecsSinceEpoch() : -1;
        operation.archiveTotalBytes = result.archiveSizeBytes;
    }
    detail::LibarchiveFileReader fileReader(archivePath);
    std::unique_ptr<struct archive, decltype(&archive_read_free)> reader(archive_read_new(),
                                                                         archive_read_free);
    if (!reader) {
        result.error = QCoreApplication::translate("ArchiveErrors", "Cannot allocate archive reader");
        return result;
    }
    const bool trace = ketupaview::ui::NavigationPerformance::enabled();
    const qint64 openStarted = trace ? ketupaview::ui::NavigationPerformance::nowNs() : 0;
    if (!fileReader.open(reader.get(), &result.error)) {
        if (trace) {
            ketupaview::ui::NavigationPerformance::record(
                operation.operationId, ketupaview::ui::NavigationPerfStage::ArchiveReaderOpen,
                openStarted, 1, false);
        }
        return result;
    }
    if (trace) {
        ketupaview::ui::NavigationPerformance::record(
            operation.operationId, ketupaview::ui::NavigationPerfStage::ArchiveReaderOpen,
            openStarted, 1, true);
    }

    QSet<QString> extensions;
    for (const QString &extension : supportedExtensions) {
        extensions.insert(extension.toLower());
    }
    QSet<QString> seen;
    struct archive_entry *entry = nullptr;
    int status = ARCHIVE_OK;
    std::size_t totalEntries = 0;
    operation.headerScanStarted = trace ? ketupaview::ui::NavigationPerformance::nowNs() : 0;
    while ((status = archive_read_next_header(reader.get(), &entry)) == ARCHIVE_OK) {
        ++operation.headersScanned;
        if (cancellationRequested()) {
            result.error = detail::cancelledArchiveError();
            result.images.clear();
            return result;
        }
        if (++totalEntries > MaxArchiveEntries) {
            result.error = QCoreApplication::translate("ArchiveErrors", "Archive has too many entries");
            result.images.clear();
            return result;
        }
        if (isRegularUnencryptedFile(reader.get(), entry)) {
            const QString path = normalizedEntryPath(entry);
            if (!path.isEmpty() && extensions.contains(QFileInfo(path).suffix().toLower()) &&
                !seen.contains(path)) {
                if (result.images.size() >= MaxImageEntries) {
                    result.error = QCoreApplication::translate("ArchiveErrors", "Archive has too many image entries");
                    result.images.clear();
                    return result;
                }
                seen.insert(path);
                const std::int64_t modifiedTime = archive_entry_mtime_is_set(entry)
                                                      ? archive_entry_mtime(entry)
                                                      : -1;
                result.images.push_back({path, archive_entry_size(entry), modifiedTime});
            }
        }
        ++operation.dataSkipCalls;
        if (archive_read_data_skip(reader.get()) < ARCHIVE_WARN) {
            result.error = archiveError(reader.get(), QCoreApplication::translate("ArchiveErrors", "Cannot read archive listing"));
            result.images.clear();
            return result;
        }
    }
    if (operation.headerScanStarted > 0) {
        operation.headerScanDurationNs = std::max<qint64>(
            0, ketupaview::ui::NavigationPerformance::nowNs() - operation.headerScanStarted);
    }
    if (status != ARCHIVE_EOF) {
        result.error = archiveError(reader.get(), QCoreApplication::translate("ArchiveErrors", "Archive listing failed"));
        result.images.clear();
        return result;
    }
    operation.success = true;

    std::sort(result.images.begin(), result.images.end(), [](const ImageEntry &left,
                                                             const ImageEntry &right) {
        const int order = ketupaview::compareNaturalNames(left.path, right.path);
        return order != 0 ? order < 0 : left.path < right.path;
    });
    return result;
}

static ReadResult readImageEntryLibarchive(const QString &archivePath, const QString &entryPath,
                                           std::int64_t maxBytes,
                                           qint64 operationStartedOverride = 0,
                                           MemberSink *sink = nullptr)
{
    ArchivePerfOperation operation(ketupaview::ui::NavigationPerfStage::ArchiveMemberRead, true);
    if (operationStartedOverride > 0) {
        operation.started = operationStartedOverride;
    }
    ReadResult result;
    result.backendAvailable = true;
    if (maxBytes < 0) {
        result.error = QCoreApplication::translate("ArchiveErrors", "Invalid archive entry size limit");
        return result;
    }
    if (const auto error = rar5MetadataError(archivePath)) {
        result.error = *error;
        return result;
    }
    QString wantedPath = entryPath;
    wantedPath.replace(QLatin1Char('\\'), QLatin1Char('/'));
    detail::LibarchiveFileReader fileReader(archivePath);
    std::unique_ptr<struct archive, decltype(&archive_read_free)> reader(archive_read_new(),
                                                                         archive_read_free);
    if (!reader) {
        result.error = QCoreApplication::translate("ArchiveErrors", "Cannot allocate archive reader");
        return result;
    }
    const bool trace = ketupaview::ui::NavigationPerformance::enabled();
    const qint64 openStarted = trace ? ketupaview::ui::NavigationPerformance::nowNs() : 0;
    if (!fileReader.open(reader.get(), &result.error)) {
        if (trace) {
            ketupaview::ui::NavigationPerformance::record(
                operation.operationId, ketupaview::ui::NavigationPerfStage::ArchiveReaderOpen,
                openStarted, 1, false);
        }
        return result;
    }
    if (trace) {
        ketupaview::ui::NavigationPerformance::record(
            operation.operationId, ketupaview::ui::NavigationPerfStage::ArchiveReaderOpen,
            openStarted, 1, true);
    }

    struct archive_entry *entry = nullptr;
    int status = ARCHIVE_OK;
    std::size_t totalEntries = 0;
    operation.headerScanStarted = trace ? ketupaview::ui::NavigationPerformance::nowNs() : 0;
    while ((status = archive_read_next_header(reader.get(), &entry)) == ARCHIVE_OK) {
        ++operation.headersScanned;
        if (cancellationRequested()) {
            result.error = detail::cancelledArchiveError();
            return result;
        }
        if (++totalEntries > MaxArchiveEntries) {
            result.error = QCoreApplication::translate("ArchiveErrors", "Archive has too many entries");
            return result;
        }
        if (normalizedEntryPath(entry) != wantedPath) {
            ++operation.dataSkipCalls;
            if (archive_read_data_skip(reader.get()) < ARCHIVE_WARN) {
                result.error = archiveError(reader.get(), QCoreApplication::translate("ArchiveErrors", "Cannot scan archive"));
                return result;
            }
            continue;
        }
        if (!isRegularUnencryptedFile(reader.get(), entry)) {
            result.error = QCoreApplication::translate("ArchiveErrors", "Archive entry is encrypted or not a regular file");
            return result;
        }
        if (operation.headerScanStarted > 0) {
            operation.headerScanDurationNs = std::max<qint64>(
                0, ketupaview::ui::NavigationPerformance::nowNs() -
                       operation.headerScanStarted);
        }
        if (!readCurrentMember(reader.get(), entry, maxBytes, sink, operation, result)) {
            return result;
        }
        operation.success = true;
        return result;
    }
    result.error = status == ARCHIVE_EOF ? QCoreApplication::translate("ArchiveErrors", "Image entry not found")
                                         : archiveError(reader.get(),
                                                        QCoreApplication::translate("ArchiveErrors", "Archive scan failed"));
    return result;
}

ReadResult readImageEntry(const QString &archivePath, const QString &entryPath,
                          std::int64_t maxBytes, MemberSink *sink)
{
    if (maxBytes >= 0 && detail::isZipArchivePath(archivePath) &&
        ketupaview::ui::NavigationPerformance::enabled()) {
        // zip_member_backend values: 1=indexed libzip, 2=legacy libarchive.
        // zip_member_fallback values: 1=no stable listing index, 2=unsupported method.
        const auto operationId = ketupaview::ui::NavigationPerformance::currentOperation();
        ketupaview::ui::NavigationPerformance::instant(
            operationId, ketupaview::ui::NavigationPerfStage::ZipMemberBackend, 2);
        ketupaview::ui::NavigationPerformance::instant(
            operationId, ketupaview::ui::NavigationPerfStage::ZipMemberFallback, 1);
    }
    return readImageEntryLibarchive(archivePath, entryPath, maxBytes, 0, sink);
}

ReadResult readImageEntry(const QString &archivePath, const QString &entryPath,
                          const ZipEntryLocator &locator, std::int64_t maxBytes,
                          MemberSink *sink)
{
    if (detail::isZipArchivePath(archivePath) && locator.centralDirectoryIndex >= 0) {
        const bool tracing = ketupaview::ui::NavigationPerformance::enabled();
        const qint64 operationStarted = tracing
                                            ? ketupaview::ui::NavigationPerformance::nowNs()
                                            : 0;
        detail::ZipMemberReadResult indexed =
            detail::readZipImageEntry(archivePath, entryPath, locator, maxBytes, sink);
        if (indexed.fallbackReason ==
            detail::ZipMemberFallbackReason::UnsupportedCompressionMethod) {
            if (tracing) {
                const auto operationId =
                    ketupaview::ui::NavigationPerformance::currentOperation();
                ketupaview::ui::NavigationPerformance::instant(
                    operationId, ketupaview::ui::NavigationPerfStage::ZipMemberBackend, 2);
                ketupaview::ui::NavigationPerformance::instant(
                    operationId, ketupaview::ui::NavigationPerfStage::ZipMemberFallback, 2);
            }
            if (sink != nullptr && sink->restart && !sink->restart()) {
                ReadResult failed;
                failed.backendAvailable = true;
                failed.error = QCoreApplication::translate(
                    "ArchiveErrors", "Cannot store the extracted archive member");
                return failed;
            }
            ReadResult fallback = readImageEntryLibarchive(
                archivePath, entryPath, maxBytes, operationStarted, sink);
            return fallback;
        }
        return indexed.read;
    }
    return readImageEntry(archivePath, entryPath, maxBytes, sink);
}

} // namespace ketupaview::archive
