#include "zip_archive_utils.h"

#include "archive_errors.h"

#include "../performance/navigation_performance.h"
#include "../performance/storage_read_meter.h"

#include <QFileInfo>

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>

namespace ketupaview::archive::detail {
namespace {

constexpr qsizetype MaxEntryPathBytes = 16 * 1024;

// Indexed ZIP reads are used on every platform, through this libzip source
// adapter. It opens the archive through a UTF-16 path on Windows (UTF-8
// elsewhere) and reports each read's wait to StorageReadMeter, so a
// diagnostics report can tell storage time from decompression time.
// Central-directory lookup and member extraction remain platform-independent
// in zip_member_reader.cpp.
struct ZipFileSource final {
    explicit ZipFileSource(const QString &path, std::int64_t size)
#if defined(Q_OS_WIN)
        : nativePath(path.toStdWString())
#else
        : nativePath(path.toUtf8().toStdString())
#endif
        , fileSize(size >= 0 ? static_cast<std::uint64_t>(size) : 0)
    {
        zip_error_init(&error);
    }

    ~ZipFileSource()
    {
        if (file != nullptr) {
            std::fclose(file);
        }
        zip_error_fini(&error);
    }

#if defined(Q_OS_WIN)
    std::wstring nativePath;
#else
    std::string nativePath;
#endif
    std::FILE *file = nullptr;
    zip_error_t error{};
    std::uint64_t fileSize = 0;
};

std::FILE *openNativeFile(const ZipFileSource &source)
{
#if defined(Q_OS_WIN)
    return _wfopen(source.nativePath.c_str(), L"rb");
#else
    return std::fopen(source.nativePath.c_str(), "rb");
#endif
}

std::int64_t tellNativeFile(std::FILE *file)
{
#if defined(Q_OS_WIN)
    return _ftelli64(file);
#else
    return ftello(file);
#endif
}

bool seekNativeFile(std::FILE *file, std::int64_t offset)
{
#if defined(Q_OS_WIN)
    return _fseeki64(file, offset, SEEK_SET) == 0;
#else
    return fseeko(file, static_cast<off_t>(offset), SEEK_SET) == 0;
#endif
}

zip_int64_t zipFileSourceCallback(void *opaque, void *data, zip_uint64_t length,
                                  zip_source_cmd_t command)
{
    auto &source = *static_cast<ZipFileSource *>(opaque);
    switch (command) {
    case ZIP_SOURCE_OPEN:
        source.file = openNativeFile(source);
        if (source.file == nullptr) {
            zip_error_set(&source.error, ZIP_ER_OPEN, errno);
            return -1;
        }
        return 0;
    case ZIP_SOURCE_READ: {
        if (source.file == nullptr) {
            zip_error_set(&source.error, ZIP_ER_READ, EBADF);
            return -1;
        }
        const bool measure = ketupaview::ui::StorageReadMeter::active();
        const qint64 started = measure ? ketupaview::ui::NavigationPerformance::nowNs() : 0;
        const std::size_t bytes = std::fread(data, 1, static_cast<std::size_t>(length),
                                             source.file);
        if (measure) {
            ketupaview::ui::StorageReadMeter::add(
                ketupaview::ui::NavigationPerformance::nowNs() - started,
                static_cast<qint64>(bytes));
        }
        if (bytes == 0 && std::ferror(source.file)) {
            zip_error_set(&source.error, ZIP_ER_READ, errno);
            return -1;
        }
        return static_cast<zip_int64_t>(bytes);
    }
    case ZIP_SOURCE_CLOSE:
        if (source.file != nullptr) {
            if (std::fclose(source.file) != 0) {
                source.file = nullptr;
                zip_error_set(&source.error, ZIP_ER_CLOSE, errno);
                return -1;
            }
            source.file = nullptr;
        }
        return 0;
    case ZIP_SOURCE_STAT: {
        if (length < sizeof(zip_stat_t)) {
            zip_error_set(&source.error, ZIP_ER_INVAL, 0);
            return -1;
        }
        auto *stat = static_cast<zip_stat_t *>(data);
        zip_stat_init(stat);
        stat->size = source.fileSize;
        stat->valid = ZIP_STAT_SIZE;
        return sizeof(*stat);
    }
    case ZIP_SOURCE_ERROR:
        return zip_error_to_data(&source.error, data, length);
    case ZIP_SOURCE_FREE:
        delete &source;
        return 0;
    case ZIP_SOURCE_SEEK: {
        if (source.file == nullptr) {
            zip_error_set(&source.error, ZIP_ER_SEEK, EBADF);
            return -1;
        }
        auto *args = ZIP_SOURCE_GET_ARGS(zip_source_args_seek_t, data, length, &source.error);
        if (args == nullptr) {
            return -1;
        }
        const std::int64_t current = tellNativeFile(source.file);
        if (current < 0) {
            zip_error_set(&source.error, ZIP_ER_SEEK, errno);
            return -1;
        }
        const zip_int64_t target = zip_source_seek_compute_offset(
            static_cast<zip_uint64_t>(current), source.fileSize, args, length, &source.error);
        if (target < 0 || !seekNativeFile(source.file, target)) {
            if (target >= 0) {
                zip_error_set(&source.error, ZIP_ER_SEEK, errno);
            }
            return -1;
        }
        return 0;
    }
    case ZIP_SOURCE_TELL:
        if (source.file == nullptr) {
            zip_error_set(&source.error, ZIP_ER_TELL, EBADF);
            return -1;
        }
        return static_cast<zip_int64_t>(tellNativeFile(source.file));
    case ZIP_SOURCE_SUPPORTS:
        return ZIP_SOURCE_SUPPORTS_SEEKABLE;
    default:
        zip_error_set(&source.error, ZIP_ER_OPNOTSUPP, 0);
        return -1;
    }
}

} // namespace

QString zipError(zip_error_t &error, const QString &fallback)
{
    return libzipError(zip_error_code_zip(&error), zip_error_code_system(&error), fallback);
}

QString zipError(zip_t *reader, const QString &fallback)
{
    zip_error_t *error = reader != nullptr ? zip_get_error(reader) : nullptr;
    return error == nullptr ? fallback : zipError(*error, fallback);
}

zip_source_t *createZipArchiveSource(const QString &archivePath, std::int64_t archiveSize,
                                     zip_error_t *error)
{
    auto state = std::make_unique<ZipFileSource>(archivePath, archiveSize);
    zip_source_t *source = zip_source_function_create(zipFileSourceCallback, state.get(), error);
    if (source != nullptr) {
        state.release();
    }
    return source;
}

QString normalizedZipEntryPath(const char *entryName)
{
    if (entryName == nullptr) {
        return {};
    }
    const std::size_t byteLength = std::strlen(entryName);
    if (byteLength > static_cast<std::size_t>(MaxEntryPathBytes)) {
        return {};
    }

    QString path = QString::fromUtf8(entryName, static_cast<qsizetype>(byteLength));
    if (path.contains(QLatin1Char('\\'))) {
        path.replace(QLatin1Char('\\'), QLatin1Char('/'));
    }
    if (path.isEmpty() || path.startsWith(QLatin1Char('/')) ||
        (path.size() >= 2 && path.at(1) == QLatin1Char(':'))) {
        return {};
    }
    if (path.toUtf8().size() > MaxEntryPathBytes) {
        return {};
    }
    qsizetype componentStart = 0;
    while (componentStart <= path.size()) {
        qsizetype componentEnd = path.indexOf(QLatin1Char('/'), componentStart);
        if (componentEnd < 0) {
            componentEnd = path.size();
        }
        if (componentEnd - componentStart == 2 && path.at(componentStart) == QLatin1Char('.') &&
            path.at(componentStart + 1) == QLatin1Char('.')) {
            return {};
        }
        if (componentEnd == path.size()) {
            break;
        }
        componentStart = componentEnd + 1;
    }
    return path;
}

QString zipEntrySuffix(const QString &path)
{
    const qsizetype slash = path.lastIndexOf(QLatin1Char('/'));
    const qsizetype dot = path.lastIndexOf(QLatin1Char('.'));
    if (dot == slash + 1) {
        // Preserve QFileInfo's treatment of dotfiles while avoiding an allocation
        // on the common extension path.
        return QFileInfo(path).suffix().toLower();
    }
    return dot > slash ? path.mid(dot + 1).toLower() : QString();
}

ZipEntryTypeCheck checkRegularZipEntry(zip_t *reader, zip_uint64_t index,
                                       const zip_stat_t &stat, const QString &path)
{
    if (path.endsWith(QLatin1Char('/')) ||
        (stat.valid & ZIP_STAT_ENCRYPTION_METHOD) == 0) {
        return ZipEntryTypeCheck::Skip;
    }

    zip_uint8_t operatingSystem = ZIP_OPSYS_DEFAULT;
    zip_uint32_t attributes = 0;
    if (zip_file_get_external_attributes(reader, index, ZIP_FL_UNCHANGED,
                                         &operatingSystem, &attributes) != 0) {
        return ZipEntryTypeCheck::Error;
    }

    if (operatingSystem == ZIP_OPSYS_UNIX || operatingSystem == ZIP_OPSYS_OS_X) {
        const std::uint32_t mode = attributes >> 16;
        const std::uint32_t fileType = mode & 0170000U;
        if (fileType != 0 && fileType != 0100000U) {
            return ZipEntryTypeCheck::Skip;
        }
    } else if ((operatingSystem == ZIP_OPSYS_DOS ||
                operatingSystem == ZIP_OPSYS_VFAT ||
                operatingSystem == ZIP_OPSYS_WINDOWS_NTFS) &&
               (attributes & 0x10U) != 0) {
        return ZipEntryTypeCheck::Skip;
    }
    return ZipEntryTypeCheck::Regular;
}

} // namespace ketupaview::archive::detail
