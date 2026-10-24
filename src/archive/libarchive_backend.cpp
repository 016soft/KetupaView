#include <ketupaview/archive/archive_backend.h>

#include <QCoreApplication>

#include <ketupaview/core/natural_order.h>
#include "zip_listing_backend.h"
#include "../performance/navigation_performance.h"

#include <QFile>
#include <QDateTime>
#include <QFileInfo>
#include <QSet>

#include <archive.h>
#include <archive_entry.h>

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <cwchar>
#include <string>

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

struct QFileReaderState final {
    explicit QFileReaderState(const QString &path)
        : file(path)
        , operationId(ketupaview::ui::NavigationPerformance::currentOperation())
        , tracing(ketupaview::ui::NavigationPerformance::enabled())
    {
    }

    ~QFileReaderState()
    {
#if defined(Q_OS_LINUX)
        if (!tracing) {
            return;
        }
        ketupaview::ui::NavigationPerformance::duration(
            operationId, ketupaview::ui::NavigationPerfStage::LinuxQFileRead,
            readWaitNs, readCount, true);
        ketupaview::ui::NavigationPerformance::instant(
            operationId, ketupaview::ui::NavigationPerfStage::LinuxQFileReadBytes,
            readBytes, true);
        ketupaview::ui::NavigationPerformance::duration(
            operationId, ketupaview::ui::NavigationPerfStage::LinuxQFileSeek,
            seekWaitNs, seekCount, true);
        ketupaview::ui::NavigationPerformance::instant(
            operationId, ketupaview::ui::NavigationPerfStage::LinuxQFileSkip,
            skipCount, true);
        ketupaview::ui::NavigationPerformance::instant(
            operationId, ketupaview::ui::NavigationPerfStage::LinuxQFileReadMaxWait,
            maxReadWaitNs, true);
        ketupaview::ui::NavigationPerformance::instant(
            operationId, ketupaview::ui::NavigationPerfStage::LinuxQFileSeekMaxWait,
            maxSeekWaitNs, true);
#endif
    }

    QFile file;
    QByteArray buffer;
    ketupaview::ui::NavigationOperationId operationId = 0;
    bool tracing = false;
    qint64 readCount = 0;
    qint64 readBytes = 0;
    qint64 readWaitNs = 0;
    qint64 maxReadWaitNs = 0;
    qint64 seekCount = 0;
    qint64 seekWaitNs = 0;
    qint64 maxSeekWaitNs = 0;
    qint64 skipCount = 0;
};

#if !defined(Q_OS_WIN)
int openCallback(struct archive *reader, void *clientData)
{
    auto &state = *static_cast<QFileReaderState *>(clientData);
    if (state.file.open(QIODevice::ReadOnly)) {
        return ARCHIVE_OK;
    }
    const QByteArray error = state.file.errorString().toUtf8();
    archive_set_error(reader, EIO, "%s", error.constData());
    return ARCHIVE_FATAL;
}

la_ssize_t readCallback(struct archive *reader, void *clientData, const void **buffer)
{
    auto &state = *static_cast<QFileReaderState *>(clientData);
    const qint64 started = state.tracing
                               ? ketupaview::ui::NavigationPerformance::nowNs()
                               : 0;
    state.buffer = state.file.read(ReadBlockBytes);
    if (state.tracing) {
        const qint64 elapsed = std::max<qint64>(
            0, ketupaview::ui::NavigationPerformance::nowNs() - started);
        ++state.readCount;
        state.readBytes += state.buffer.size();
        state.readWaitNs += elapsed;
        state.maxReadWaitNs = std::max(state.maxReadWaitNs, elapsed);
    }
    if (state.buffer.isEmpty() && state.file.error() != QFileDevice::NoError) {
        const QByteArray error = state.file.errorString().toUtf8();
        archive_set_error(reader, EIO, "%s", error.constData());
        return -1;
    }
    *buffer = state.buffer.constData();
    return static_cast<la_ssize_t>(state.buffer.size());
}

la_int64_t skipCallback(struct archive *, void *clientData, la_int64_t request)
{
    auto &state = *static_cast<QFileReaderState *>(clientData);
    if (state.tracing) {
        ++state.skipCount;
    }
    if (request <= 0) {
        return 0;
    }
    const qint64 oldPosition = state.file.pos();
    const qint64 available = std::max<qint64>(0, state.file.size() - oldPosition);
    const qint64 amount = request > available ? available : static_cast<qint64>(request);
    const qint64 newPosition = oldPosition + amount;
    const qint64 started = state.tracing
                               ? ketupaview::ui::NavigationPerformance::nowNs()
                               : 0;
    if (!state.file.seek(newPosition)) {
        if (state.tracing) {
            const qint64 elapsed = std::max<qint64>(
                0, ketupaview::ui::NavigationPerformance::nowNs() - started);
            ++state.seekCount;
            state.seekWaitNs += elapsed;
            state.maxSeekWaitNs = std::max(state.maxSeekWaitNs, elapsed);
        }
        return 0;
    }
    if (state.tracing) {
        const qint64 elapsed = std::max<qint64>(
            0, ketupaview::ui::NavigationPerformance::nowNs() - started);
        ++state.seekCount;
        state.seekWaitNs += elapsed;
        state.maxSeekWaitNs = std::max(state.maxSeekWaitNs, elapsed);
    }
    return static_cast<la_int64_t>(newPosition - oldPosition);
}

la_int64_t seekCallback(struct archive *reader, void *clientData, la_int64_t offset, int whence)
{
    auto &state = *static_cast<QFileReaderState *>(clientData);
    const qint64 started = state.tracing
                               ? ketupaview::ui::NavigationPerformance::nowNs()
                               : 0;
    auto noteSeek = [&state, started] {
        if (!state.tracing) {
            return;
        }
        const qint64 elapsed = std::max<qint64>(
            0, ketupaview::ui::NavigationPerformance::nowNs() - started);
        ++state.seekCount;
        state.seekWaitNs += elapsed;
        state.maxSeekWaitNs = std::max(state.maxSeekWaitNs, elapsed);
    };
    qint64 base = 0;
    switch (whence) {
    case SEEK_SET: base = 0; break;
    case SEEK_CUR: base = state.file.pos(); break;
    case SEEK_END: base = state.file.size(); break;
    default:
        archive_set_error(reader, EINVAL, "%s", "Invalid archive seek origin");
        noteSeek();
        return ARCHIVE_FATAL;
    }

    if ((offset > 0 && base > (std::numeric_limits<qint64>::max)() - offset) ||
        (offset < 0 && offset < -base)) {
        archive_set_error(reader, EINVAL, "%s", "Archive seek is out of range");
        noteSeek();
        return ARCHIVE_FATAL;
    }
    noteSeek();
    const qint64 target = base + offset;
    if (target < 0 || target > state.file.size() || !state.file.seek(target)) {
        archive_set_error(reader, EINVAL, "%s", "Archive seek is out of range");
        return ARCHIVE_FATAL;
    }
    return static_cast<la_int64_t>(state.file.pos());
}

int closeCallback(struct archive *, void *clientData)
{
    auto &state = *static_cast<QFileReaderState *>(clientData);
    state.file.close();
    return ARCHIVE_OK;
}
#endif

QString archiveError(struct archive *reader, const QString &fallback)
{
    const char *error = archive_error_string(reader);
    return error == nullptr ? fallback : QString::fromUtf8(error);
}

bool openReader(struct archive *reader, const QString &archivePath, QFileReaderState &state,
                QString *error)
{
    if (archive_read_support_filter_all(reader) < ARCHIVE_WARN ||
        archive_read_support_format_all(reader) < ARCHIVE_WARN) {
        *error = archiveError(reader, QCoreApplication::translate("ArchiveErrors", "Cannot initialize archive reader"));
        return false;
    }
#if defined(Q_OS_WIN)
    Q_UNUSED(state);
    // Use libarchive's native wide-path opener on Windows. Besides preserving
    // Unicode names, this lets libarchive open UNC paths (\\server\share\…)
    // directly instead of routing network I/O through QFile callbacks.
    const std::wstring widePath = archivePath.toStdWString();
    if (archive_read_open_filename_w(reader, widePath.c_str(),
                                     static_cast<std::size_t>(ReadBlockBytes)) != ARCHIVE_OK) {
        *error = archiveError(reader, QCoreApplication::translate("ArchiveErrors", "Cannot open archive"));
        return false;
    }
#else
    state.file.setFileName(archivePath);
    if (archive_read_set_seek_callback(reader, seekCallback) < ARCHIVE_WARN) {
        *error = archiveError(reader, QCoreApplication::translate("ArchiveErrors", "Cannot initialize archive seek callback"));
        return false;
    }
    if (archive_read_open2(reader, &state, openCallback, readCallback, skipCallback,
                           closeCallback) != ARCHIVE_OK) {
        *error = archiveError(reader, QCoreApplication::translate("ArchiveErrors", "Cannot open archive"));
        return false;
    }
#endif
    return true;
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

bool isRegularUnencryptedFile(struct archive_entry *entry)
{
    return archive_entry_filetype(entry) == AE_IFREG && archive_entry_hardlink(entry) == nullptr &&
           archive_entry_symlink(entry) == nullptr && archive_entry_is_encrypted(entry) == 0;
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
    const QFileInfo archiveInfo(archivePath);
    if (archiveInfo.exists() && archiveInfo.isFile()) {
        const QDateTime modified = archiveInfo.lastModified();
        result.archiveSizeBytes = archiveInfo.size();
        result.archiveModifiedTimeMs = modified.isValid() ? modified.toMSecsSinceEpoch() : -1;
        operation.archiveTotalBytes = result.archiveSizeBytes;
    }
    QFileReaderState state(archivePath);
    std::unique_ptr<struct archive, decltype(&archive_read_free)> reader(archive_read_new(),
                                                                         archive_read_free);
    if (!reader) {
        result.error = QCoreApplication::translate("ArchiveErrors", "Cannot allocate archive reader");
        return result;
    }
    const bool trace = ketupaview::ui::NavigationPerformance::enabled();
    const qint64 openStarted = trace ? ketupaview::ui::NavigationPerformance::nowNs() : 0;
    if (!openReader(reader.get(), archivePath, state, &result.error)) {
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
        if (++totalEntries > MaxArchiveEntries) {
            result.error = QCoreApplication::translate("ArchiveErrors", "Archive has too many entries");
            result.images.clear();
            return result;
        }
        if (isRegularUnencryptedFile(entry)) {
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
                                           qint64 operationStartedOverride = 0)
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
    QString wantedPath = entryPath;
    wantedPath.replace(QLatin1Char('\\'), QLatin1Char('/'));
    QFileReaderState state(archivePath);
    std::unique_ptr<struct archive, decltype(&archive_read_free)> reader(archive_read_new(),
                                                                         archive_read_free);
    if (!reader) {
        result.error = QCoreApplication::translate("ArchiveErrors", "Cannot allocate archive reader");
        return result;
    }
    const bool trace = ketupaview::ui::NavigationPerformance::enabled();
    const qint64 openStarted = trace ? ketupaview::ui::NavigationPerformance::nowNs() : 0;
    if (!openReader(reader.get(), archivePath, state, &result.error)) {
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
    operation.headerScanStarted = trace ? ketupaview::ui::NavigationPerformance::nowNs() : 0;
    while ((status = archive_read_next_header(reader.get(), &entry)) == ARCHIVE_OK) {
        ++operation.headersScanned;
        if (normalizedEntryPath(entry) != wantedPath) {
            ++operation.dataSkipCalls;
            if (archive_read_data_skip(reader.get()) < ARCHIVE_WARN) {
                result.error = archiveError(reader.get(), QCoreApplication::translate("ArchiveErrors", "Cannot scan archive"));
                return result;
            }
            continue;
        }
        if (!isRegularUnencryptedFile(entry)) {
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
        if (maxBytes > 0 && declaredSize > 0) {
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
        for (;;) {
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
            if (maxBytes > 0 && bytesRead > maxBytes - result.bytes.size()) {
                result.error = QCoreApplication::translate("ArchiveErrors", "Decompressed archive image exceeds the size limit");
                result.sizeLimitExceeded = true;
                result.bytes.clear();
                return result;
            }
            result.bytes.append(block, static_cast<qsizetype>(bytesRead));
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
                          std::int64_t maxBytes)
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
    return readImageEntryLibarchive(archivePath, entryPath, maxBytes);
}

ReadResult readImageEntry(const QString &archivePath, const QString &entryPath,
                          const ZipEntryLocator &locator, std::int64_t maxBytes)
{
    if (detail::isZipArchivePath(archivePath) && locator.centralDirectoryIndex >= 0) {
        const bool tracing = ketupaview::ui::NavigationPerformance::enabled();
        const qint64 operationStarted = tracing
                                            ? ketupaview::ui::NavigationPerformance::nowNs()
                                            : 0;
        detail::ZipMemberReadResult indexed =
            detail::readZipImageEntry(archivePath, entryPath, locator, maxBytes);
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
            ReadResult fallback = readImageEntryLibarchive(
                archivePath, entryPath, maxBytes, operationStarted);
            return fallback;
        }
        return indexed.read;
    }
    return readImageEntry(archivePath, entryPath, maxBytes);
}

} // namespace ketupaview::archive
