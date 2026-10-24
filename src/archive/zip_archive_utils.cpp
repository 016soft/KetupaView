#include "zip_archive_utils.h"

#include <QFileInfo>

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>

namespace ketupaview::archive::detail {
namespace {

constexpr qsizetype MaxEntryPathBytes = 16 * 1024;

// Indexed ZIP reads are used on every platform. Windows needs this libzip
// source adapter solely to open the archive through a UTF-16 filesystem path;
// central-directory lookup and member extraction remain platform-independent
// in zip_member_reader.cpp.
#if defined(Q_OS_WIN)
struct WindowsZipFileSource final {
    explicit WindowsZipFileSource(const QString &path, std::int64_t size)
        : widePath(path.toStdWString())
        , fileSize(size >= 0 ? static_cast<std::uint64_t>(size) : 0)
    {
        zip_error_init(&error);
    }

    ~WindowsZipFileSource()
    {
        if (file != nullptr) {
            std::fclose(file);
        }
        zip_error_fini(&error);
    }

    std::wstring widePath;
    std::FILE *file = nullptr;
    zip_error_t error{};
    std::uint64_t fileSize = 0;
};

zip_int64_t windowsZipFileSourceCallback(void *opaque, void *data, zip_uint64_t length,
                                         zip_source_cmd_t command)
{
    auto &source = *static_cast<WindowsZipFileSource *>(opaque);
    switch (command) {
    case ZIP_SOURCE_OPEN:
        source.file = _wfopen(source.widePath.c_str(), L"rb");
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
        const std::size_t bytes = std::fread(data, 1, static_cast<std::size_t>(length),
                                             source.file);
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
        const __int64 current = _ftelli64(source.file);
        if (current < 0) {
            zip_error_set(&source.error, ZIP_ER_SEEK, errno);
            return -1;
        }
        const zip_int64_t target = zip_source_seek_compute_offset(
            static_cast<zip_uint64_t>(current), source.fileSize, args, length, &source.error);
        if (target < 0 || _fseeki64(source.file, target, SEEK_SET) != 0) {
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
        return static_cast<zip_int64_t>(_ftelli64(source.file));
    case ZIP_SOURCE_SUPPORTS:
        return ZIP_SOURCE_SUPPORTS_SEEKABLE;
    default:
        zip_error_set(&source.error, ZIP_ER_OPNOTSUPP, 0);
        return -1;
    }
}
#endif

} // namespace

QString zipError(zip_error_t &error, const QString &fallback)
{
    const char *message = zip_error_strerror(&error);
    return message == nullptr ? fallback : QString::fromUtf8(message);
}

QString zipError(zip_t *reader, const QString &fallback)
{
    const char *message = zip_strerror(reader);
    return message == nullptr ? fallback : QString::fromUtf8(message);
}

zip_source_t *createZipArchiveSource(const QString &archivePath, std::int64_t archiveSize,
                                     zip_error_t *error)
{
#if defined(Q_OS_WIN)
    // Preserve Unicode Windows archive paths while still exposing seek/read
    // operations to the same indexed libzip reader used on POSIX.
    auto state = std::make_unique<WindowsZipFileSource>(archivePath, archiveSize);
    zip_source_t *source = zip_source_function_create(
        windowsZipFileSourceCallback, state.get(), error);
    if (source != nullptr) {
        state.release();
    }
    return source;
#else
    // POSIX paths are encoded as UTF-8 for libzip's seekable file source.
    const QByteArray path = archivePath.toUtf8();
    return zip_source_file_create(path.constData(), 0, -1, error);
#endif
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

ZipEntryTypeCheck checkRegularUnencryptedEntry(zip_t *reader, zip_uint64_t index,
                                              const zip_stat_t &stat, const QString &path)
{
    if (path.endsWith(QLatin1Char('/')) ||
        (stat.valid & ZIP_STAT_ENCRYPTION_METHOD) == 0 ||
        stat.encryption_method != ZIP_EM_NONE) {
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
