#pragma once

#include <ketupaview/archive/archive_backend.h>

namespace ketupaview::archive::detail {

[[nodiscard]] bool isZipArchivePath(const QString &archivePath);
[[nodiscard]] ListingResult listZipImages(const QString &archivePath,
                                          const QStringList &supportedExtensions);

enum class ZipMemberFallbackReason : std::int64_t {
    None = 0,
    UnsupportedCompressionMethod = 2,
};

struct ZipMemberReadResult final {
    ReadResult read;
    ZipMemberFallbackReason fallbackReason = ZipMemberFallbackReason::None;
};

[[nodiscard]] ZipMemberReadResult readZipImageEntry(const QString &archivePath,
                                                    const QString &entryPath,
                                                    const ZipEntryLocator &locator,
                                                    std::int64_t maxBytes,
                                                    MemberSink *sink = nullptr);

} // namespace ketupaview::archive::detail
