#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

#include <cstdint>
#include <functional>
#include <vector>

namespace ketupaview::archive {

inline constexpr std::int64_t MaxImageEntryBytes = 256LL * 1024LL * 1024LL;
// Hard ceiling for one decompressed member, applied even when the user limit
// is 0 ("unlimited"), so a decompression bomb ends with an error instead of
// growing a buffer until allocation fails.
inline constexpr std::int64_t AbsoluteMaxImageEntryBytes = 2LL * 1024LL * 1024LL * 1024LL;
// A video member up to this size is played from memory; a larger one (within
// the entry limits above) is extracted to a temporary file first.
inline constexpr std::int64_t MaxInMemoryVideoEntryBytes = 256LL * 1024LL * 1024LL;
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

// Receives a member's bytes block by block instead of ReadResult::bytes, so a
// large member can be written to a file. The size limits apply unchanged.
// write() returns false to stop the read with an error (for example a full
// disk); restart() discards what was written (a ZIP password retry).
struct MemberSink final {
    std::function<bool(const char *data, std::int64_t size)> write;
    std::function<bool()> restart;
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
// With a sink the bytes go to it and ReadResult::bytes stays empty.
[[nodiscard]] ReadResult readImageEntry(const QString &archivePath, const QString &entryPath,
                                        std::int64_t maxBytes = MaxImageEntryBytes,
                                        MemberSink *sink = nullptr);
[[nodiscard]] ReadResult readImageEntry(const QString &archivePath, const QString &entryPath,
                                        const ZipEntryLocator &locator,
                                        std::int64_t maxBytes = MaxImageEntryBytes,
                                        MemberSink *sink = nullptr);

// Reads several members in one pass from the start of the archive to its
// end, calling `visit` with each member of `entryPaths` in archive order.
// Formats that must decompress everything before a member (solid 7z and RAR)
// then decompress the archive once instead of once per member; ZIP members
// are read one by one through the central directory. A member that cannot be
// read is visited with ReadResult::error set and no bytes. `visit` returns
// false to stop early. Returns an error for the archive as a whole (it could
// not be opened or scanned), else empty; members never reached are not
// visited. Stops when cancellationRequested().
using EntryVisitor = std::function<bool(const QString &entryPath, ReadResult result)>;
[[nodiscard]] QString readImageEntries(const QString &archivePath, const QStringList &entryPaths,
                                       std::int64_t maxBytes, const EntryVisitor &visit);

} // namespace ketupaview::archive
