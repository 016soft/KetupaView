#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

#include <cstdint>
#include <vector>

namespace ketupaview::archive {

inline constexpr std::int64_t MaxImageEntryBytes = 256LL * 1024LL * 1024LL;
// Hard ceiling for one decompressed member, applied even when the user limit
// is 0 ("unlimited"), so a decompression bomb ends with an error instead of
// growing a buffer until allocation fails.
inline constexpr std::int64_t AbsoluteMaxImageEntryBytes = 2LL * 1024LL * 1024LL * 1024LL;
inline constexpr std::size_t MaxImageEntries = 50000;
inline constexpr std::size_t MaxArchiveEntries = 100000;

struct ImageEntry final {
    QString path;
    std::int64_t uncompressedSize = -1;
    std::int64_t modifiedTimeSeconds = -1;
    // ZIP central-directory index; -1 for formats/listings without this locator.
    std::int64_t zipCentralDirectoryIndex = -1;
    // Central-directory CRC, when present; -1 if the archive omits it.
    std::int64_t zipCrc32 = -1;
};

struct ListingResult final {
    std::vector<ImageEntry> images;
    QString error;
    bool backendAvailable = false;
    std::int64_t archiveSizeBytes = -1;
    std::int64_t archiveModifiedTimeMs = -1;
};

struct ReadResult final {
    QByteArray bytes;
    QString error;
    bool backendAvailable = false;
    bool sizeLimitExceeded = false;
    bool passwordRequired = false;
};

struct ZipEntryLocator final {
    std::int64_t centralDirectoryIndex = -1;
    std::int64_t archiveSizeBytes = -1;
    std::int64_t archiveModifiedTimeMs = -1;
    std::int64_t expectedMemberSizeBytes = -1;
    std::int64_t expectedMemberModifiedTimeSeconds = -1;
    std::int64_t expectedMemberCrc32 = -1;
};

[[nodiscard]] bool isAvailable() noexcept;
[[nodiscard]] ListingResult listImages(const QString &archivePath,
                                       const QStringList &supportedExtensions);
// Zero disables the application-level entry cap; negative limits are invalid.
[[nodiscard]] ReadResult readImageEntry(const QString &archivePath, const QString &entryPath,
                                        std::int64_t maxBytes = MaxImageEntryBytes);
[[nodiscard]] ReadResult readImageEntry(const QString &archivePath, const QString &entryPath,
                                        const ZipEntryLocator &locator,
                                        std::int64_t maxBytes = MaxImageEntryBytes);

} // namespace ketupaview::archive
