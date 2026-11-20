#pragma once

#include <QString>

struct archive;

namespace ketupaview::archive::detail {

// Archive errors shown to the user are KetupaView's own translated messages:
// libarchive and libzip report English text that may also contain entry
// names. The library's error numbers go to the (English) log instead; its
// text is never logged, as the log records no file names.

// Why an archive operation failed, when the library's error number tells.
enum class ArchiveFailure {
    Unknown,
    Damaged,
    UnsupportedMethod,
    Password,
    OutOfMemory,
    ReadFailed,
};

// `fallback` (what failed, already translated) followed by the reason, if
// known: "Cannot open archive: the archive is damaged or not in a supported
// format".
[[nodiscard]] QString archiveErrorMessage(const QString &fallback, ArchiveFailure failure);

// The message for the last libarchive error on `reader`; logs its numbers.
[[nodiscard]] QString libarchiveError(struct archive *reader, const QString &fallback);

// The message for a libzip error (ZIP_ER_* code and the system errno it may
// carry); logs both numbers.
[[nodiscard]] QString libzipError(int zipCode, int systemCode, const QString &fallback);

} // namespace ketupaview::archive::detail
