#pragma once

#include <zip.h>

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
[[nodiscard]] ZipEntryTypeCheck checkRegularUnencryptedEntry(
    zip_t *reader, zip_uint64_t index, const zip_stat_t &stat, const QString &path);

} // namespace ketupaview::archive::detail
