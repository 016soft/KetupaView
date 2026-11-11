#include <ketupaview/archive/archive_backend.h>

#include <QCoreApplication>

#include <ketupaview/core/natural_order.h>
#include <ketupaview/archive/archive_format.h>
#include "archive_cancellation.h"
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
namespace {

constexpr qsizetype ReadBlockBytes = 64 * 1024;
constexpr qsizetype MaxEntryPathBytes = 16 * 1024;

struct ArchivePerfOperation final {
    ArchivePerfOperation(ketupaview::ui::NavigationPerfStage operationStage,
                         bool includeByteCount = false)
        : operationId(ketupaview::ui::NavigationPerformance::currentOperation())
        , stage(operationStage)
        , includeBytes(includeByteCount)
    {
        tracing = ketupaview::ui::NavigationPerformance::enabled();
        started = tracing ? ketupaview::ui::NavigationPerformance::nowNs() : 0;
    }

    ~ArchivePerfOperation()
    {
        if (!tracing) {
            return;
        }
        ketupaview::ui::NavigationPerformance::record(operationId, stage, started,
                                                      headersScanned, success);
        if (headerScanStarted > 0) {
            ketupaview::ui::NavigationPerformance::duration(
                operationId, ketupaview::ui::NavigationPerfStage::ArchiveHeaderScan,
                headerScanDurationNs >= 0 ? headerScanDurationNs
                                          : ketupaview::ui::NavigationPerformance::nowNs() -
                                                headerScanStarted,
                headersScanned, success);
        }
        if (archiveTotalBytes >= 0) {
            ketupaview::ui::NavigationPerformance::instant(
                operationId, ketupaview::ui::NavigationPerfStage::ArchiveTotalBytes,
                archiveTotalBytes, success);
        }
        if (memberExtractStarted > 0) {
            ketupaview::ui::NavigationPerformance::record(
                operationId, ketupaview::ui::NavigationPerfStage::ArchiveMemberExtract,
                memberExtractStarted, bytesRead, success);
        }
        if (includeBytes) {
            ketupaview::ui::NavigationPerformance::instant(
                operationId, ketupaview::ui::NavigationPerfStage::ArchiveMemberBytes,
                bytesRead, success);
        }
        if (dataReadCalls > 0) {
            ketupaview::ui::NavigationPerformance::instant(
                operationId, ketupaview::ui::NavigationPerfStage::ArchiveDataReadCalls,
                dataReadCalls, success);
        }
        if (dataSkipCalls > 0) {
            ketupaview::ui::NavigationPerformance::instant(
                operationId, ketupaview::ui::NavigationPerfStage::ArchiveDataSkipCalls,
                dataSkipCalls, success);
        }
    }

    ketupaview::ui::NavigationOperationId operationId = 0;
    ketupaview::ui::NavigationPerfStage stage;
    qint64 started = 0;
    qint64 headersScanned = 0;
    qint64 bytesRead = 0;
    qint64 dataReadCalls = 0;
    qint64 dataSkipCalls = 0;
    qint64 headerScanStarted = 0;
    qint64 headerScanDurationNs = -1;
    qint64 memberExtractStarted = 0;
    qint64 archiveTotalBytes = -1;
    bool success = false;
    bool tracing = false;
    bool includeBytes = false;
};

QString archiveError(struct archive *reader, const QString &fallback)
{
    const char *error = archive_error_string(reader);
    return error == nullptr ? fallback : QString::fromUtf8(error);
}

QString normalizedEntryPath(struct archive_entry *entry)
{
    const char *path = archive_entry_pathname_utf8(entry);
    QString normalized;
    if (path != nullptr) {
        const std::size_t length = std::strlen(path);
        if (length > static_cast<std::size_t>(MaxEntryPathBytes)) {
            return {};
        }
        normalized = QString::fromUtf8(path, static_cast<qsizetype>(length));
    } else {
#if defined(Q_OS_WIN)
        // The UTF-8 accessor can be unavailable for legacy ZIP names that cannot
        // be converted using the active locale. Prefer libarchive's wide value
        // on Windows rather than treating its locale-encoded char* as UTF-8.
        const wchar_t *widePath = archive_entry_pathname_w(entry);
        if (widePath != nullptr) {
            const std::size_t length = std::wcslen(widePath);
            if (length > static_cast<std::size_t>(MaxEntryPathBytes)) {
                return {};
            }
            normalized = QString::fromWCharArray(widePath, static_cast<qsizetype>(length));
            if (normalized.toUtf8().size() > MaxEntryPathBytes) {
                return {};
            }
        }
#endif
        if (normalized.isNull()) {
            path = archive_entry_pathname(entry);
            if (path == nullptr) {
                return {};
            }
            const std::size_t length = std::strlen(path);
            if (length > static_cast<std::size_t>(MaxEntryPathBytes)) {
                return {};
            }
            normalized = QString::fromLocal8Bit(path, static_cast<qsizetype>(length));
        }
    }

    normalized.replace(QLatin1Char('\\'), QLatin1Char('/'));
    if (normalized.isEmpty() || normalized.startsWith(QLatin1Char('/')) ||
        (normalized.size() >= 2 && normalized.at(1) == QLatin1Char(':'))) {
        return {};
    }
    const QStringList components = normalized.split(QLatin1Char('/'), Qt::KeepEmptyParts);
    for (const QString &component : components) {
        if (component == QStringLiteral("..")) {
            return {};
        }
    }
    return normalized;
}

bool isRegularUnencryptedFile(struct archive *reader, struct archive_entry *entry)
{
    if (archive_entry_filetype(entry) != AE_IFREG || archive_entry_hardlink(entry) != nullptr ||
        archive_entry_symlink(entry) != nullptr) {
        return false;
    }
    const int encryptionState = archive_entry_is_encrypted(entry);
    if (encryptionState == 0) {
        return true;
    }
    // libarchive's RAR5 reader marks encrypted file headers explicitly but
    // leaves ordinary RAR5 entries as "unknown" (-1). Other formats keep the
    // conservative rule: only entries explicitly known to be unencrypted pass.
    return encryptionState < 0 &&
           (archive_format(reader) & ARCHIVE_FORMAT_BASE_MASK) == ARCHIVE_FORMAT_RAR_V5;
}

std::optional<QString> rar5MetadataError(const QString &archivePath)
{
    const ketupaview::archive::ArchiveFormat format =
        ketupaview::archive::archiveFormatForPath(archivePath);
    if (format != ketupaview::archive::ArchiveFormat::Rar &&
        format != ketupaview::archive::ArchiveFormat::Cbr) {
        return std::nullopt;
    }
    switch (detail::scanRar5Metadata(archivePath)) {
    case detail::Rar5MetadataStatus::NotRar5:
    case detail::Rar5MetadataStatus::Clear:
        return std::nullopt;
    case detail::Rar5MetadataStatus::Encrypted:
        return QCoreApplication::translate(
            "ArchiveErrors", "Encrypted RAR entries are not supported");
    case detail::Rar5MetadataStatus::MultiVolume:
        return QCoreApplication::translate(
            "ArchiveErrors", "Multi-volume RAR archives are not supported");
    case detail::Rar5MetadataStatus::Invalid:
        return QCoreApplication::translate(
            "ArchiveErrors", "Could not validate RAR5 archive metadata");
    case detail::Rar5MetadataStatus::TooManyEntries:
        return QCoreApplication::translate("ArchiveErrors", "Archive has too many entries");
    }
    return QCoreApplication::translate(
        "ArchiveErrors", "Could not validate RAR5 archive metadata");
}

} // namespace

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
        const la_int64_t declaredSize = archive_entry_size(entry);
        if (trace && declaredSize >= 0) {
            ketupaview::ui::NavigationPerformance::instant(
                operation.operationId,
                ketupaview::ui::NavigationPerfStage::ArchiveMemberDeclaredBytes,
                declaredSize, true);
        }
        if (maxBytes > 0 && declaredSize > maxBytes) {
            result.error = QCoreApplication::translate("ArchiveErrors", "Archive image exceeds the configured size limit");
            result.sizeLimitExceeded = true;
            return result;
        }
        // Avoid trusting an archive's declared size for a large eager allocation.
        if (sink == nullptr && maxBytes > 0 && declaredSize > 0) {
            result.bytes.reserve(static_cast<qsizetype>(
                std::min<la_int64_t>(declaredSize, 16LL * 1024LL * 1024LL)));
        }

        if (operation.headerScanStarted > 0) {
            operation.headerScanDurationNs = std::max<qint64>(
                0, ketupaview::ui::NavigationPerformance::nowNs() -
                       operation.headerScanStarted);
        }
        operation.memberExtractStarted = trace
            ? ketupaview::ui::NavigationPerformance::nowNs()
            : 0;
        char block[ReadBlockBytes];
        std::int64_t written = 0;
        for (;;) {
            if (cancellationRequested()) {
                result.error = detail::cancelledArchiveError();
                result.bytes.clear();
                return result;
            }
            ++operation.dataReadCalls;
            const la_ssize_t bytesRead = archive_read_data(reader.get(), block, sizeof(block));
            if (bytesRead == 0) {
                break;
            }
            if (bytesRead < 0) {
                result.error = archiveError(reader.get(), QCoreApplication::translate("ArchiveErrors", "Archive entry read failed"));
                result.bytes.clear();
                return result;
            }
            if (maxBytes > 0 && bytesRead > maxBytes - written) {
                result.error = QCoreApplication::translate("ArchiveErrors", "Decompressed archive image exceeds the size limit");
                result.sizeLimitExceeded = true;
                result.bytes.clear();
                return result;
            }
            if (bytesRead > AbsoluteMaxImageEntryBytes - written) {
                result.error = QCoreApplication::translate("ArchiveErrors", "Archive image exceeds the supported buffer size");
                result.bytes.clear();
                return result;
            }
            if (sink != nullptr) {
                if (!sink->write(block, bytesRead)) {
                    result.error = QCoreApplication::translate(
                        "ArchiveErrors", "Cannot store the extracted archive member");
                    return result;
                }
            } else {
                result.bytes.append(block, static_cast<qsizetype>(bytesRead));
            }
            written += bytesRead;
            operation.bytesRead += bytesRead;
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
