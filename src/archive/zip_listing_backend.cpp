#include "zip_listing_backend.h"
#include "zip_archive_utils.h"
#include "archive_cancellation.h"

#include <QCoreApplication>

#include <ketupaview/archive/archive_format.h>
#include <ketupaview/core/natural_order.h>
#include "../performance/navigation_performance.h"

#include <QDateTime>
#include <QFileInfo>
#include <QSet>

#include <zip.h>

#include <algorithm>
#include <cstdint>
#include <limits>
#include <memory>

namespace ketupaview::archive::detail {
namespace {

struct ZipListingPerformance final {
    ZipListingPerformance()
        : operationId(ketupaview::ui::NavigationPerformance::currentOperation())
        , tracing(ketupaview::ui::NavigationPerformance::enabled())
        , started(tracing ? ketupaview::ui::NavigationPerformance::nowNs() : 0)
    {
    }

    ~ZipListingPerformance()
    {
        if (!tracing) {
            return;
        }
        ketupaview::ui::NavigationPerformance::record(
            operationId, ketupaview::ui::NavigationPerfStage::ArchiveList,
            started, entriesScanned, success);
        if (headerScanStarted > 0) {
            const qint64 duration = headerScanDurationNs >= 0
                                        ? headerScanDurationNs
                                        : ketupaview::ui::NavigationPerformance::nowNs() -
                                              headerScanStarted;
            ketupaview::ui::NavigationPerformance::duration(
                operationId, ketupaview::ui::NavigationPerfStage::ArchiveHeaderScan,
                std::max<qint64>(0, duration), entriesScanned, success);
        }
        if (archiveBytes >= 0) {
            ketupaview::ui::NavigationPerformance::instant(
                operationId, ketupaview::ui::NavigationPerfStage::ArchiveTotalBytes,
                archiveBytes, success);
        }
    }

    ketupaview::ui::NavigationOperationId operationId = 0;
    bool tracing = false;
    qint64 started = 0;
    qint64 headerScanStarted = 0;
    qint64 headerScanDurationNs = -1;
    qint64 entriesScanned = 0;
    qint64 archiveBytes = -1;
    bool success = false;
};

} // namespace

bool isZipArchivePath(const QString &archivePath)
{
    return isZipFamily(archiveFormatForPath(archivePath));
}

ListingResult listZipImages(const QString &archivePath,
                            const QStringList &supportedExtensions)
{
    ZipListingPerformance operation;
    ListingResult result;
    result.backendAvailable = true;

    const QFileInfo archiveInfo(archivePath);
    if (archiveInfo.exists() && archiveInfo.isFile()) {
        const QDateTime modified = archiveInfo.lastModified();
        result.archiveSizeBytes = archiveInfo.size();
        result.archiveModifiedTimeMs = modified.isValid() ? modified.toMSecsSinceEpoch() : -1;
        operation.archiveBytes = result.archiveSizeBytes;
    }

    zip_error_t openError;
    zip_error_init(&openError);
    const qint64 openStarted = operation.tracing
                                   ? ketupaview::ui::NavigationPerformance::nowNs()
                                   : 0;
    zip_source_t *source = createZipArchiveSource(
        archivePath, result.archiveSizeBytes, &openError);
    std::unique_ptr<zip_t, decltype(&zip_discard)> reader(nullptr, zip_discard);
    if (source != nullptr) {
        reader.reset(zip_open_from_source(source, ZIP_RDONLY, &openError));
        if (!reader) {
            zip_source_free(source);
        }
    }
    if (operation.tracing) {
        ketupaview::ui::NavigationPerformance::record(
            operation.operationId, ketupaview::ui::NavigationPerfStage::ArchiveReaderOpen,
            openStarted, 1, reader != nullptr);
    }
    if (!reader) {
        result.error = zipError(openError, QCoreApplication::translate("ArchiveErrors", "Cannot open ZIP archive"));
        zip_error_fini(&openError);
        return result;
    }
    zip_error_fini(&openError);

    const zip_int64_t entryCount = zip_get_num_entries(reader.get(), ZIP_FL_UNCHANGED);
    if (entryCount < 0) {
        result.error = zipError(reader.get(), QCoreApplication::translate("ArchiveErrors", "Cannot read ZIP directory"));
        return result;
    }
    if (static_cast<std::uint64_t>(entryCount) > MaxArchiveEntries) {
        result.error = QCoreApplication::translate("ArchiveErrors", "Archive has too many entries");
        return result;
    }

    QSet<QString> extensions;
    for (const QString &extension : supportedExtensions) {
        extensions.insert(extension.toLower());
    }
    QSet<QString> seen;
    result.images.reserve(static_cast<std::size_t>(std::min<zip_int64_t>(
        entryCount, static_cast<zip_int64_t>(MaxImageEntries))));

    operation.headerScanStarted = operation.tracing
                                      ? ketupaview::ui::NavigationPerformance::nowNs()
                                      : 0;
    for (zip_uint64_t index = 0; index < static_cast<zip_uint64_t>(entryCount); ++index) {
        if (cancellationRequested()) {
            result.error = cancelledArchiveError();
            result.images.clear();
            return result;
        }
        ++operation.entriesScanned;
        zip_stat_t stat;
        zip_stat_init(&stat);
        if (zip_stat_index(reader.get(), index, ZIP_FL_ENC_GUESS, &stat) != 0) {
            result.error = zipError(reader.get(), QCoreApplication::translate("ArchiveErrors", "Cannot read ZIP listing"));
            result.images.clear();
            return result;
        }

        const QString path = normalizedZipEntryPath(stat.name);
        if (path.isEmpty() ||
            !extensions.contains(zipEntrySuffix(path)) ||
            seen.contains(path)) {
            continue;
        }
        const ZipEntryTypeCheck type =
            checkRegularZipEntry(reader.get(), index, stat, path);
        if (type == ZipEntryTypeCheck::Error) {
            result.error = zipError(reader.get(), QCoreApplication::translate("ArchiveErrors", "Cannot read ZIP entry attributes"));
            result.images.clear();
            return result;
        }
        if (type == ZipEntryTypeCheck::Skip) {
            continue;
        }
        if (result.images.size() >= MaxImageEntries) {
            result.error = QCoreApplication::translate("ArchiveErrors", "Archive has too many image entries");
            result.images.clear();
            return result;
        }

        seen.insert(path);
        const std::int64_t size = (stat.valid & ZIP_STAT_SIZE) != 0 &&
                                          stat.size <= static_cast<zip_uint64_t>(
                                                           std::numeric_limits<std::int64_t>::max())
                                      ? static_cast<std::int64_t>(stat.size)
                                      : -1;
        const std::int64_t modifiedTime = (stat.valid & ZIP_STAT_MTIME) != 0
                                              ? static_cast<std::int64_t>(stat.mtime)
                                              : -1;
        const std::int64_t crc32 = (stat.valid & ZIP_STAT_CRC) != 0
                                       ? static_cast<std::int64_t>(stat.crc)
                                       : -1;
        result.images.push_back({path, size, modifiedTime,
                                 static_cast<std::int64_t>(index), crc32});
    }
    if (operation.headerScanStarted > 0) {
        operation.headerScanDurationNs = std::max<qint64>(
            0, ketupaview::ui::NavigationPerformance::nowNs() -
                   operation.headerScanStarted);
    }

    const auto imageLess = [](const ImageEntry &left, const ImageEntry &right) {
        const int order = ketupaview::compareNaturalNames(left.path, right.path);
        return order != 0 ? order < 0 : left.path < right.path;
    };
    if (!std::is_sorted(result.images.begin(), result.images.end(), imageLess)) {
        std::sort(result.images.begin(), result.images.end(), imageLess);
    }
    operation.success = true;
    return result;
}

} // namespace ketupaview::archive::detail
