#include "zip_listing_backend.h"
#include "zip_archive_utils.h"
#include "archive_cancellation.h"

#include <ketupaview/archive/archive_password_session.h>

#include "../performance/navigation_performance.h"

#include <QCoreApplication>

#include <QDateTime>
#include <QFileInfo>

#include <algorithm>
#include <cstdint>
#include <limits>
#include <memory>
#include <vector>

namespace ketupaview::archive::detail {
namespace {

struct ZipMemberReadPerformance final {
    ZipMemberReadPerformance()
        : operationId(ketupaview::ui::NavigationPerformance::currentOperation())
        , tracing(ketupaview::ui::NavigationPerformance::enabled())
        , started(tracing ? ketupaview::ui::NavigationPerformance::nowNs() : 0)
    {
    }

    ~ZipMemberReadPerformance()
    {
        if (!tracing) {
            return;
        }
        using ketupaview::ui::NavigationPerfStage;
        if (recordMemberRead) {
            ketupaview::ui::NavigationPerformance::record(
                operationId, NavigationPerfStage::ArchiveMemberRead, started, bytesRead, success);
            ketupaview::ui::NavigationPerformance::instant(
                operationId, NavigationPerfStage::ArchiveMemberBytes, bytesRead, success);
            ketupaview::ui::NavigationPerformance::instant(
                operationId, NavigationPerfStage::ZipMemberReadBytes, bytesRead, success);
            ketupaview::ui::NavigationPerformance::instant(
                operationId, NavigationPerfStage::ZipMemberReadCalls, readCalls, success);
            ketupaview::ui::NavigationPerformance::instant(
                operationId, NavigationPerfStage::ZipMemberBackend, 1, success);
            if (compressionMethod >= 0) {
                ketupaview::ui::NavigationPerformance::instant(
                    operationId, NavigationPerfStage::ZipMemberCompression,
                    compressionMethod, success);
            }
        }
        if (declaredBytes >= 0) {
            ketupaview::ui::NavigationPerformance::instant(
                operationId, NavigationPerfStage::ArchiveMemberDeclaredBytes,
                declaredBytes, true);
        }
        if (indexOpenMeasured) {
            ketupaview::ui::NavigationPerformance::duration(
                operationId, NavigationPerfStage::ZipIndexOpen, indexOpenNs, 1,
                indexOpenSucceeded);
        }
        if (lookupMeasured) {
            ketupaview::ui::NavigationPerformance::duration(
                operationId, NavigationPerfStage::ZipMemberLookup, lookupNs, 1,
                lookupSucceeded);
        }
        if (dataReadMeasured) {
            ketupaview::ui::NavigationPerformance::duration(
                operationId, NavigationPerfStage::ZipMemberDataRead, dataReadNs,
                bytesRead, success);
        }
    }

    ketupaview::ui::NavigationOperationId operationId = 0;
    bool tracing = false;
    qint64 started = 0;
    qint64 declaredBytes = -1;
    qint64 compressionMethod = -1;
    qint64 bytesRead = 0;
    qint64 readCalls = 0;
    qint64 indexOpenNs = 0;
    qint64 lookupNs = 0;
    qint64 dataReadNs = 0;
    bool success = false;
    bool indexOpenMeasured = false;
    bool indexOpenSucceeded = false;
    bool lookupMeasured = false;
    bool lookupSucceeded = false;
    bool dataReadMeasured = false;
    bool recordMemberRead = true;
};

qint64 elapsedSince(qint64 started, bool tracing)
{
    return tracing ? std::max<qint64>(
                         0, ketupaview::ui::NavigationPerformance::nowNs() - started)
                   : 0;
}

bool legacySupportsZipMethod(zip_int32_t method)
{
    return method == ZIP_CM_BZIP2 || method == ZIP_CM_LZMA ||
           method == ZIP_CM_ZSTD || method == ZIP_CM_XZ || method == ZIP_CM_PPMD;
}

bool hasUniqueNormalizedPath(zip_t *reader, zip_uint64_t entryCount,
                             zip_uint64_t selectedIndex, const QString &wantedPath)
{
    std::size_t matches = 0;
    for (zip_uint64_t candidate = 0; candidate < entryCount; ++candidate) {
        zip_stat_t candidateStat;
        zip_stat_init(&candidateStat);
        if (zip_stat_index(reader, candidate, ZIP_FL_UNCHANGED | ZIP_FL_ENC_GUESS,
                           &candidateStat) != 0) {
            return false;
        }
        if (normalizedZipEntryPath(candidateStat.name) == wantedPath) {
            ++matches;
            if (candidate != selectedIndex) {
                return false;
            }
        }
    }
    return matches == 1;
}

} // namespace

ZipMemberReadResult readZipImageEntry(const QString &archivePath, const QString &entryPath,
                                      const ZipEntryLocator &locator, std::int64_t maxBytes,
                                      MemberSink *sink)
{
    ZipMemberReadResult outcome;
    ReadResult &result = outcome.read;
    ZipMemberReadPerformance performance;
    result.backendAvailable = true;
    if (maxBytes < 0) {
        result.error = QCoreApplication::translate("ArchiveErrors", "Invalid archive entry size limit");
        return outcome;
    }

    const QFileInfo archiveInfo(archivePath);
    const QDateTime modified = archiveInfo.lastModified();
    const std::int64_t currentModifiedMs = modified.isValid()
                                               ? modified.toMSecsSinceEpoch()
                                               : -1;
    if (!archiveInfo.exists() || !archiveInfo.isFile() ||
        (locator.archiveSizeBytes >= 0 && archiveInfo.size() != locator.archiveSizeBytes) ||
        (locator.archiveModifiedTimeMs >= 0 &&
         currentModifiedMs != locator.archiveModifiedTimeMs)) {
        result.error = QCoreApplication::translate("ArchiveErrors", "Archive changed since its ZIP member was listed");
        return outcome;
    }
    if (locator.centralDirectoryIndex < 0) {
        result.error = QCoreApplication::translate("ArchiveErrors", "ZIP member index is unavailable");
        return outcome;
    }
    const QByteArray wantedPathBytes = entryPath.toUtf8();
    const QString wantedPath = normalizedZipEntryPath(wantedPathBytes.constData());
    if (wantedPath.isEmpty()) {
        result.error = QCoreApplication::translate("ArchiveErrors", "Invalid archive image path");
        return outcome;
    }

    zip_error_t openError;
    zip_error_init(&openError);
    const qint64 openStarted = performance.tracing
                                   ? ketupaview::ui::NavigationPerformance::nowNs()
                                   : 0;
    zip_source_t *source = createZipArchiveSource(
        archivePath, archiveInfo.size(), &openError);
    std::unique_ptr<zip_t, decltype(&zip_discard)> reader(nullptr, zip_discard);
    if (source != nullptr) {
        reader.reset(zip_open_from_source(source, ZIP_RDONLY, &openError));
        if (!reader) {
            zip_source_free(source);
        }
    }
    performance.indexOpenMeasured = performance.tracing;
    performance.indexOpenNs = elapsedSince(openStarted, performance.tracing);
    performance.indexOpenSucceeded = reader != nullptr;
    if (!reader) {
        result.error = zipError(openError, QCoreApplication::translate("ArchiveErrors", "Cannot open ZIP archive"));
        zip_error_fini(&openError);
        return outcome;
    }
    zip_error_fini(&openError);

    const qint64 lookupStarted = performance.tracing
                                     ? ketupaview::ui::NavigationPerformance::nowNs()
                                     : 0;
    const zip_int64_t entryCount = zip_get_num_entries(reader.get(), ZIP_FL_UNCHANGED);
    if (entryCount < 0) {
        result.error = zipError(reader.get(), QCoreApplication::translate("ArchiveErrors", "Cannot read ZIP directory"));
        performance.lookupMeasured = performance.tracing;
        performance.lookupNs = elapsedSince(lookupStarted, performance.tracing);
        return outcome;
    }
    if (static_cast<std::uint64_t>(entryCount) > MaxArchiveEntries) {
        result.error = QCoreApplication::translate("ArchiveErrors", "Archive has too many entries");
        performance.lookupMeasured = performance.tracing;
        performance.lookupNs = elapsedSince(lookupStarted, performance.tracing);
        return outcome;
    }
    if (static_cast<std::uint64_t>(locator.centralDirectoryIndex) >=
        static_cast<std::uint64_t>(entryCount)) {
        result.error = zipError(reader.get(), QCoreApplication::translate("ArchiveErrors", "ZIP member index is out of range"));
        performance.lookupMeasured = performance.tracing;
        performance.lookupNs = elapsedSince(lookupStarted, performance.tracing);
        return outcome;
    }

    const auto index = static_cast<zip_uint64_t>(locator.centralDirectoryIndex);
    zip_stat_t stat;
    zip_stat_init(&stat);
    if (zip_stat_index(reader.get(), index, ZIP_FL_UNCHANGED | ZIP_FL_ENC_GUESS,
                       &stat) != 0) {
        result.error = zipError(reader.get(), QCoreApplication::translate("ArchiveErrors", "Cannot read ZIP member metadata"));
        performance.lookupMeasured = performance.tracing;
        performance.lookupNs = elapsedSince(lookupStarted, performance.tracing);
        return outcome;
    }
    const QString indexedPath = normalizedZipEntryPath(stat.name);
    if (indexedPath.isEmpty() || indexedPath != wantedPath) {
        result.error = QCoreApplication::translate("ArchiveErrors", "ZIP member no longer matches its listed identity");
        performance.lookupMeasured = performance.tracing;
        performance.lookupNs = elapsedSince(lookupStarted, performance.tracing);
        return outcome;
    }
    if ((locator.expectedMemberSizeBytes >= 0 &&
         ((stat.valid & ZIP_STAT_SIZE) == 0 ||
          stat.size != static_cast<zip_uint64_t>(locator.expectedMemberSizeBytes))) ||
        (locator.expectedMemberModifiedTimeSeconds >= 0 &&
         ((stat.valid & ZIP_STAT_MTIME) == 0 ||
          static_cast<std::int64_t>(stat.mtime) !=
              locator.expectedMemberModifiedTimeSeconds)) ||
        (locator.expectedMemberCrc32 >= 0 &&
         ((stat.valid & ZIP_STAT_CRC) == 0 ||
          stat.crc != static_cast<zip_uint32_t>(locator.expectedMemberCrc32)))) {
        result.error = QCoreApplication::translate("ArchiveErrors", "ZIP member metadata no longer matches its listing");
        performance.lookupMeasured = performance.tracing;
        performance.lookupNs = elapsedSince(lookupStarted, performance.tracing);
        return outcome;
    }

    const ZipEntryTypeCheck type =
        checkRegularZipEntry(reader.get(), index, stat, indexedPath);
    if (type != ZipEntryTypeCheck::Regular) {
        result.error = type == ZipEntryTypeCheck::Skip
                           ? QCoreApplication::translate("ArchiveErrors", "Archive entry is not a regular file")
                           : zipError(reader.get(),
                                      QCoreApplication::translate("ArchiveErrors", "Cannot read ZIP member attributes"));
        performance.lookupMeasured = performance.tracing;
        performance.lookupNs = elapsedSince(lookupStarted, performance.tracing);
        return outcome;
    }

    if ((stat.valid & ZIP_STAT_SIZE) != 0 &&
        stat.size <= static_cast<zip_uint64_t>(std::numeric_limits<std::int64_t>::max())) {
        performance.declaredBytes = static_cast<std::int64_t>(stat.size);
    }
    const bool encrypted = stat.encryption_method != ZIP_EM_NONE;
    if (encrypted && !zip_encryption_method_supported(stat.encryption_method, 1)) {
        result.error = QCoreApplication::translate(
            "ArchiveErrors", "Unsupported ZIP encryption method");
        return outcome;
    }
    if ((stat.valid & ZIP_STAT_COMP_METHOD) == 0) {
        result.error = QCoreApplication::translate("ArchiveErrors", "Cannot determine ZIP member compression method");
        performance.lookupMeasured = performance.tracing;
        performance.lookupNs = elapsedSince(lookupStarted, performance.tracing);
        return outcome;
    }
    performance.compressionMethod = stat.comp_method;
    if (!zip_compression_method_supported(stat.comp_method, 0)) {
        const bool legacyMethod = legacySupportsZipMethod(stat.comp_method);
        // libarchive finds members by path, so the fallback is only safe when
        // no other entry normalizes to the same path.
        const bool uniquePath =
            legacyMethod && hasUniqueNormalizedPath(reader.get(),
                                                    static_cast<zip_uint64_t>(entryCount),
                                                    index, wantedPath);
        performance.lookupMeasured = performance.tracing;
        performance.lookupSucceeded = false;
        performance.lookupNs = elapsedSince(lookupStarted, performance.tracing);
        if (uniquePath && !encrypted) {
            outcome.fallbackReason =
                ZipMemberFallbackReason::UnsupportedCompressionMethod;
            performance.recordMemberRead = false;
        } else if (encrypted) {
            result.error = QCoreApplication::translate(
                "ArchiveErrors", "Unsupported compression for encrypted ZIP member");
        } else {
            result.error = legacyMethod
                               ? QCoreApplication::translate("ArchiveErrors", "Unsupported ZIP compression with ambiguous member identity")
                               : QCoreApplication::translate("ArchiveErrors", "Unsupported ZIP compression method");
        }
        return outcome;
    }
    if ((stat.valid & ZIP_STAT_SIZE) != 0) {
        if (maxBytes > 0 && stat.size > static_cast<zip_uint64_t>(maxBytes)) {
            result.error = QCoreApplication::translate("ArchiveErrors", "Archive image exceeds the configured size limit");
            result.sizeLimitExceeded = true;
            performance.lookupMeasured = performance.tracing;
            performance.lookupNs = elapsedSince(lookupStarted, performance.tracing);
            return outcome;
        }
        if (maxBytes > 0 && stat.size > 0) {
            result.bytes.reserve(static_cast<qsizetype>(
                std::min<zip_uint64_t>(stat.size, 16ULL * 1024ULL * 1024ULL)));
        }
    }
    performance.lookupMeasured = performance.tracing;
    performance.lookupSucceeded = true;
    performance.lookupNs = elapsedSince(lookupStarted, performance.tracing);

    const qint64 dataReadStarted = performance.tracing
                                       ? ketupaview::ui::NavigationPerformance::nowNs()
                                       : 0;
    performance.dataReadMeasured = performance.tracing;
#if defined(Q_OS_WIN)
    constexpr std::size_t MaxReadBlockBytes = 1024 * 1024;
#else
    constexpr std::size_t MaxReadBlockBytes = 64 * 1024;
#endif
    constexpr std::size_t MinReadBlockBytes = 64 * 1024;
    std::size_t readBlockBytes = MinReadBlockBytes;
    if ((stat.valid & ZIP_STAT_SIZE) != 0 && stat.size > readBlockBytes) {
        readBlockBytes = static_cast<std::size_t>(
            std::min<zip_uint64_t>(stat.size, MaxReadBlockBytes));
    }
    std::vector<char> block(readBlockBytes);

    const QList<QByteArray> passwords = encrypted
        ? archivePasswordCandidates(archivePath) : QList<QByteArray>{QByteArray()};
    if (encrypted && passwords.isEmpty()) {
        result.passwordRequired = true;
        result.error = QCoreApplication::translate("ArchiveErrors", "Archive password required");
        return outcome;
    }

    std::int64_t written = 0;
    for (const QByteArray &password : passwords) {
        result.bytes.clear();
        if (written > 0 && sink != nullptr && sink->restart && !sink->restart()) {
            result.error = QCoreApplication::translate(
                "ArchiveErrors", "Cannot store the extracted archive member");
            return outcome;
        }
        written = 0;
        performance.bytesRead = 0;
        zip_file_t *rawFile = encrypted
            ? zip_fopen_index_encrypted(reader.get(), index, ZIP_FL_UNCHANGED,
                                        password.constData())
            : zip_fopen_index(reader.get(), index, ZIP_FL_UNCHANGED);
        if (rawFile == nullptr) {
            const int code = zip_error_code_zip(zip_get_error(reader.get()));
            if (encrypted && (code == ZIP_ER_WRONGPASSWD || code == ZIP_ER_NOPASSWD)) {
                archivePasswordRejected(archivePath, password);
                continue;
            }
            result.error = zipError(reader.get(),
                                    QCoreApplication::translate("ArchiveErrors",
                                                                "Cannot open ZIP image member"));
            return outcome;
        }

        std::unique_ptr<zip_file_t, decltype(&zip_fclose)> file(rawFile, zip_fclose);
        bool retryPassword = false;
        for (;;) {
            if (cancellationRequested()) {
                result.error = cancelledArchiveError();
                result.bytes.clear();
                return outcome;
            }
            ++performance.readCalls;
            const zip_int64_t count = zip_fread(file.get(), block.data(), block.size());
            if (count == 0) {
                break;
            }
            if (count < 0) {
                const int code = zip_error_code_zip(zip_file_get_error(file.get()));
                // Traditional ZIP encryption can pass the weak header check but
                // produce a decompression error with a wrong password.
                if (encrypted && (code == ZIP_ER_WRONGPASSWD || code == ZIP_ER_CRC ||
                                  code == ZIP_ER_ZLIB || code == ZIP_ER_COMPRESSED_DATA ||
                                  code == ZIP_ER_DATA_LENGTH)) {
                    retryPassword = true;
                    break;
                }
                result.error = QString::fromUtf8(zip_file_strerror(file.get()));
                result.bytes.clear();
                return outcome;
            }
            if ((maxBytes > 0 && count > maxBytes - written) ||
                count > ketupaview::archive::AbsoluteMaxImageEntryBytes - written) {
                result.error = maxBytes > 0
                    ? QCoreApplication::translate("ArchiveErrors",
                                                   "Decompressed archive image exceeds the size limit")
                    : QCoreApplication::translate("ArchiveErrors",
                                                   "Archive image exceeds the supported buffer size");
                result.sizeLimitExceeded = maxBytes > 0;
                result.bytes.clear();
                return outcome;
            }
            if (sink != nullptr) {
                if (!sink->write(block.data(), count)) {
                    result.error = QCoreApplication::translate(
                        "ArchiveErrors", "Cannot store the extracted archive member");
                    return outcome;
                }
            } else {
                result.bytes.append(block.data(), static_cast<qsizetype>(count));
            }
            written += count;
            performance.bytesRead += count;
        }
        if (retryPassword) {
            result.bytes.clear();
            file.reset();
            archivePasswordRejected(archivePath, password);
            continue;
        }
        // Read to EOF before considering a password valid: ZIP checksums and
        // AES authentication must be checked, not only the first image bytes.
        rawFile = file.release();
        if (zip_fclose(rawFile) != 0) {
            result.error = QCoreApplication::translate(
                "ArchiveErrors", "ZIP member integrity check failed");
            result.bytes.clear();
            return outcome;
        }
        if ((stat.valid & ZIP_STAT_SIZE) != 0 &&
            static_cast<zip_uint64_t>(written) != stat.size) {
            result.error = QCoreApplication::translate(
                "ArchiveErrors", "ZIP member size does not match its declared length");
            result.bytes.clear();
            return outcome;
        }
        if (encrypted) {
            archivePasswordVerified(archivePath, password);
        }
        performance.dataReadNs = elapsedSince(dataReadStarted, performance.tracing);
        performance.success = true;
        return outcome;
    }

    result.bytes.clear();
    result.passwordRequired = encrypted;
    result.error = QCoreApplication::translate(
        "ArchiveErrors", "Archive password required or incorrect");
    performance.dataReadNs = elapsedSince(dataReadStarted, performance.tracing);
    return outcome;
}

} // namespace ketupaview::archive::detail
