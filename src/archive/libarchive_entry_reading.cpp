#include "libarchive_entry_reading.h"

#include "archive_cancellation.h"
#include "archive_errors.h"
#include "rar5_metadata_scanner.h"

#include <ketupaview/archive/archive_format.h>

#include <QCoreApplication>
#include <QStringList>

#include <algorithm>
#include <cstring>
#include <cwchar>

namespace ketupaview::archive::detail {

ArchivePerfOperation::~ArchivePerfOperation()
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


QString archiveError(struct archive *reader, const QString &fallback)
{
    return detail::libarchiveError(reader, fallback);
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

bool readCurrentMember(struct archive *reader, struct archive_entry *entry,
                       std::int64_t maxBytes, MemberSink *sink,
                       ArchivePerfOperation &operation, ReadResult &result)
{
    const bool trace = ketupaview::ui::NavigationPerformance::enabled();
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
        return false;
    }
    // Avoid trusting an archive's declared size for a large eager allocation.
    if (sink == nullptr && maxBytes > 0 && declaredSize > 0) {
        result.bytes.reserve(static_cast<qsizetype>(
            std::min<la_int64_t>(declaredSize, 16LL * 1024LL * 1024LL)));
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
            return false;
        }
        ++operation.dataReadCalls;
        const la_ssize_t bytesRead = archive_read_data(reader, block, sizeof(block));
        if (bytesRead == 0) {
            break;
        }
        if (bytesRead < 0) {
            result.error = archiveError(reader, QCoreApplication::translate("ArchiveErrors", "Archive entry read failed"));
            result.bytes.clear();
            return false;
        }
        if (maxBytes > 0 && bytesRead > maxBytes - written) {
            result.error = QCoreApplication::translate("ArchiveErrors", "Decompressed archive image exceeds the size limit");
            result.sizeLimitExceeded = true;
            result.bytes.clear();
            return false;
        }
        if (bytesRead > AbsoluteMaxImageEntryBytes - written) {
            result.error = QCoreApplication::translate("ArchiveErrors", "Archive image exceeds the supported buffer size");
            result.bytes.clear();
            return false;
        }
        if (sink != nullptr) {
            if (!sink->write(block, bytesRead)) {
                result.error = QCoreApplication::translate(
                    "ArchiveErrors", "Cannot store the extracted archive member");
                return false;
            }
        } else {
            result.bytes.append(block, static_cast<qsizetype>(bytesRead));
        }
        written += bytesRead;
        operation.bytesRead += bytesRead;
    }
    return true;
}


} // namespace ketupaview::archive::detail
