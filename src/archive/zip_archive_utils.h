#pragma once

#include <zip.h>

// Distribution builds may use a libzip older than the pinned 1.11 (Ubuntu
// 24.04 has 1.7.3). These identifiers are newer; their values are part of the
// ZIP format and libzip's stable error numbering. An older libzip simply never
// reports the error and does not support the method, so the existing
// "method unsupported" fallback applies.
#ifndef ZIP_CM_ZSTD
#define ZIP_CM_ZSTD 93 // libzip 1.8
#endif
#ifndef ZIP_ER_DATA_LENGTH
#define ZIP_ER_DATA_LENGTH 33 // libzip 1.10
#endif

#include <QString>

#include <cstdint>

namespace ketupaview::archive::detail {

enum class ZipEntryTypeCheck {
    Regular,
    Skip,
    Error,
};

[[nodiscard]] QString zipError(zip_error_t &error, const QString &fallback);
[[nodiscard]] QString zipError(zip_t *reader, const QString &fallback);
[[nodiscard]] zip_source_t *createZipArchiveSource(const QString &archivePath,
                                                   std::int64_t archiveSize,
                                                   zip_error_t *error);
[[nodiscard]] QString normalizedZipEntryPath(const char *entryName);
[[nodiscard]] QString zipEntrySuffix(const QString &path);
[[nodiscard]] ZipEntryTypeCheck checkRegularZipEntry(
    zip_t *reader, zip_uint64_t index, const zip_stat_t &stat, const QString &path);

} // namespace ketupaview::archive::detail
