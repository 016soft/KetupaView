#pragma once

#include <QString>

namespace ketupaview::archive::detail {

enum class Rar5MetadataStatus {
    NotRar5,
    Clear,
    Encrypted,
    MultiVolume,
    Invalid,
    TooManyEntries,
};

// This bounded, header-only preflight enforces the RAR5 encryption and
// single-volume policy consistently across packaged libarchive versions;
// libarchive remains the only listing/data reader.
[[nodiscard]] Rar5MetadataStatus scanRar5Metadata(const QString &archivePath);

} // namespace ketupaview::archive::detail
