#include "archive_errors.h"

#include "zip_archive_utils.h"

#include <ketupaview/core/log_categories.h>

#include <QCoreApplication>

#include <archive.h>

#include <cerrno>

namespace ketupaview::archive::detail {
namespace {

ArchiveFailure libarchiveFailure(int errorNumber)
{
    // libarchive's format error (ARCHIVE_ERRNO_FILE_FORMAT, in its private
    // headers) is EFTYPE where that exists and EILSEQ elsewhere.
#ifdef EFTYPE
    if (errorNumber == EFTYPE) {
        return ArchiveFailure::Damaged;
    }
#endif
    switch (errorNumber) {
    case EILSEQ:
        return ArchiveFailure::Damaged;
    case ENOMEM:
        return ArchiveFailure::OutOfMemory;
    case EIO:
    case ENOENT:
    case EACCES:
        return ArchiveFailure::ReadFailed;
    default:
        return ArchiveFailure::Unknown;
    }
}

ArchiveFailure libzipFailure(int zipCode)
{
    switch (zipCode) {
    case ZIP_ER_NOZIP:
    case ZIP_ER_INCONS:
    case ZIP_ER_CRC:
    case ZIP_ER_EOF:
    case ZIP_ER_ZLIB:
    case ZIP_ER_DATA_LENGTH:
        return ArchiveFailure::Damaged;
    case ZIP_ER_COMPNOTSUPP:
    case ZIP_ER_ENCRNOTSUPP:
        return ArchiveFailure::UnsupportedMethod;
    case ZIP_ER_NOPASSWD:
    case ZIP_ER_WRONGPASSWD:
        return ArchiveFailure::Password;
    case ZIP_ER_MEMORY:
        return ArchiveFailure::OutOfMemory;
    case ZIP_ER_OPEN:
    case ZIP_ER_READ:
    case ZIP_ER_SEEK:
    case ZIP_ER_NOENT:
        return ArchiveFailure::ReadFailed;
    default:
        return ArchiveFailure::Unknown;
    }
}

QString failureReason(ArchiveFailure failure)
{
    switch (failure) {
    case ArchiveFailure::Damaged:
        return QCoreApplication::translate(
            "ArchiveErrors", "the archive is damaged or not in a supported format");
    case ArchiveFailure::UnsupportedMethod:
        return QCoreApplication::translate(
            "ArchiveErrors", "the archive uses a compression or encryption method that is not supported");
    case ArchiveFailure::Password:
        return QCoreApplication::translate("ArchiveErrors",
                                           "the password is missing or wrong");
    case ArchiveFailure::OutOfMemory:
        return QCoreApplication::translate("ArchiveErrors", "not enough memory");
    case ArchiveFailure::ReadFailed:
        return QCoreApplication::translate("ArchiveErrors", "the archive file could not be read");
    case ArchiveFailure::Unknown:
        break;
    }
    return {};
}

} // namespace

QString archiveErrorMessage(const QString &fallback, ArchiveFailure failure)
{
    const QString reason = failureReason(failure);
    return reason.isEmpty()
               ? fallback
               : QCoreApplication::translate("ArchiveErrors", "%1: %2").arg(fallback, reason);
}

QString libarchiveError(struct archive *reader, const QString &fallback)
{
    const int errorNumber = reader != nullptr ? archive_errno(reader) : 0;
    qCWarning(lcKetupaArchive) << "libarchive error" << errorNumber;
    return archiveErrorMessage(fallback, libarchiveFailure(errorNumber));
}

QString libzipError(int zipCode, int systemCode, const QString &fallback)
{
    qCWarning(lcKetupaArchive) << "libzip error" << zipCode << "system error" << systemCode;
    return archiveErrorMessage(fallback, libzipFailure(zipCode));
}

} // namespace ketupaview::archive::detail
