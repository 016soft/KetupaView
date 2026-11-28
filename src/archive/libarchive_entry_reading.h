#pragma once

#include <ketupaview/archive/archive_backend.h>

#include "../performance/navigation_performance.h"

#include <QString>

#include <archive.h>
#include <archive_entry.h>

#include <optional>

// The libarchive reading steps shared by listing, reading one member
// (libarchive_backend.cpp) and reading several in one pass
// (libarchive_member_pass.cpp): entry path validation, the regular-file and
// encryption checks, the RAR5 metadata gate, reading a member's data within
// the size limits, and the trace record of one archive operation.

namespace ketupaview::archive::detail {

constexpr qsizetype ReadBlockBytes = 64 * 1024;
constexpr qsizetype MaxEntryPathBytes = 16 * 1024;

// Records one archive operation's trace stages when it ends (while tracing).
struct ArchivePerfOperation final {
    ArchivePerfOperation(ketupaview::ui::NavigationPerfStage operationStage,
                         bool includeByteCount = false)
        : operationId(ketupaview::ui::NavigationPerformance::currentOperation())
        , stage(operationStage)
        , includeBytes(includeByteCount)
    {
        tracing = ketupaview::ui::NavigationPerformance::enabled();
        started = tracing ? ketupaview::ui::NavigationPerformance::nowNs() : 0;
    }

    ~ArchivePerfOperation();

    ketupaview::ui::NavigationOperationId operationId = 0;
    ketupaview::ui::NavigationPerfStage stage;
    qint64 started = 0;
    qint64 headersScanned = 0;
    qint64 bytesRead = 0;
    qint64 dataReadCalls = 0;
    qint64 dataSkipCalls = 0;
    qint64 headerScanStarted = 0;
    qint64 headerScanDurationNs = -1;
    qint64 memberExtractStarted = 0;
    qint64 archiveTotalBytes = -1;
    bool success = false;
    bool tracing = false;
    bool includeBytes = false;
};

[[nodiscard]] QString archiveError(struct archive *reader, const QString &fallback);
// The member's path with '/' separators; empty when it is unsafe (absolute,
// a drive letter, "..") or too long.
[[nodiscard]] QString normalizedEntryPath(struct archive_entry *entry);
[[nodiscard]] bool isRegularUnencryptedFile(struct archive *reader, struct archive_entry *entry);
// Why a RAR archive cannot be read (encrypted headers, several volumes...);
// nullopt for other formats and readable RAR archives.
[[nodiscard]] std::optional<QString> rar5MetadataError(const QString &archivePath);
// Reads the data of the member whose header was just read into `result`
// (or `sink`), within the size limits. False with `result.error` set when
// the member cannot be read.
bool readCurrentMember(struct archive *reader, struct archive_entry *entry,
                       std::int64_t maxBytes, MemberSink *sink,
                       ArchivePerfOperation &operation, ReadResult &result);

} // namespace ketupaview::archive::detail
