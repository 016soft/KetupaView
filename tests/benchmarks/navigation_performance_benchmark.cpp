#include "app/main_window.h"
#include "navigation/navigation_commands.h"

#include "image/image_canvas.h"
#include "image/image_loading_controller.h"
#include "navigation/image_navigation_controller.h"
#include "performance/navigation_performance.h"

#include <QApplication>
#include <QBuffer>
#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QMutex>
#include <QMutexLocker>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QThread>

#include <archive.h>
#include <archive_entry.h>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <vector>

namespace {

struct PerfCollector final {
    void add(const ketupaview::ui::NavigationPerfEvent &event)
    {
        QMutexLocker lock(&mutex);
        events.push_back(event);
    }

    void clear()
    {
        QMutexLocker lock(&mutex);
        events.clear();
    }

    [[nodiscard]] std::vector<ketupaview::ui::NavigationPerfEvent> snapshot() const
    {
        QMutexLocker lock(&mutex);
        return events;
    }

    mutable QMutex mutex;
    std::vector<ketupaview::ui::NavigationPerfEvent> events;
};

struct ArchiveItem final {
    QByteArray name;
    QByteArray bytes;
};

QByteArray pngBytes(int seed)
{
    QImage image(160, 120, QImage::Format_ARGB32);
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const int red = (x * 3 + seed * 17) & 0xff;
            const int green = (y * 5 + seed * 31) & 0xff;
            const int blue = (x + y + seed * 47) & 0xff;
            image.setPixel(x, y, qRgb(red, green, blue));
        }
    }
    QByteArray bytes;
    QBuffer buffer(&bytes);
    if (!buffer.open(QIODevice::WriteOnly) || !image.save(&buffer, "PNG")) {
        return {};
    }
    return bytes;
}

bool writeArchive(const QString &path, const std::vector<ArchiveItem> &items, bool sevenZip)
{
    struct archive *writer = archive_write_new();
    if (writer == nullptr) {
        return false;
    }
    bool ok = (sevenZip ? archive_write_set_format_7zip(writer)
                        : archive_write_set_format_zip(writer)) == ARCHIVE_OK;
    if (!sevenZip) {
        ok = ok && archive_write_set_options(writer, "zip:hdrcharset=UTF-8") == ARCHIVE_OK;
    }
    const QByteArray nativePath = QFile::encodeName(path);
    if (ok) {
        ok = archive_write_open_filename(writer, nativePath.constData()) == ARCHIVE_OK;
    }
    for (const ArchiveItem &item : items) {
        if (!ok) {
            break;
        }
        struct archive_entry *entry = archive_entry_new();
        if (entry == nullptr) {
            ok = false;
            break;
        }
        archive_entry_set_pathname_utf8(entry, item.name.constData());
        archive_entry_set_filetype(entry, AE_IFREG);
        archive_entry_set_perm(entry, 0644);
        archive_entry_set_size(entry, item.bytes.size());
        ok = archive_write_header(writer, entry) == ARCHIVE_OK;
        if (ok) {
            ok = archive_write_data(writer, item.bytes.constData(),
                                    static_cast<std::size_t>(item.bytes.size())) ==
                 item.bytes.size();
        }
        archive_entry_free(entry);
    }
    if (archive_write_close(writer) != ARCHIVE_OK) {
        ok = false;
    }
    if (archive_write_free(writer) != ARCHIVE_OK) {
        ok = false;
    }
    return ok;
}

bool writePage(const QString &path, const QByteArray &bytes)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

std::vector<ArchiveItem> imageItems(int count, bool firstMemberLast = false)
{
    std::vector<ArchiveItem> items;
    items.reserve(static_cast<std::size_t>(count));
    for (int index = 0; index < count; ++index) {
        const int sourceIndex = firstMemberLast ? (count - 1 - index) : index;
        const QString name = QStringLiteral("nested/page_%1.png")
                                 .arg(sourceIndex, 3, 10, QLatin1Char('0'));
        items.push_back({name.toUtf8(), pngBytes(sourceIndex)});
    }
    return items;
}

bool makeArchive(const QString &path, int pageCount, bool sevenZip = false,
                 bool firstMemberLast = false)
{
    const auto items = imageItems(pageCount, firstMemberLast);
    if (items.empty() || items.front().bytes.isEmpty()) {
        return false;
    }
    return writeArchive(path, items, sevenZip);
}

QByteArray largePngBytes(int seed)
{
    QImage image(2400, 1600, QImage::Format_ARGB32);
    image.fill(QColor((seed * 43) & 0xff, (seed * 71) & 0xff, (seed * 97) & 0xff));
    QByteArray bytes;
    QBuffer buffer(&bytes);
    return buffer.open(QIODevice::WriteOnly) && image.save(&buffer, "PNG") ? bytes
                                                                            : QByteArray{};
}

bool makeLargeArchive(const QString &path, int pageCount)
{
    std::vector<ArchiveItem> items;
    items.reserve(static_cast<std::size_t>(pageCount));
    for (int index = 0; index < pageCount; ++index) {
        const QString name = QStringLiteral("large/page_%1.png")
                                 .arg(index, 3, 10, QLatin1Char('0'));
        items.push_back({name.toUtf8(), largePngBytes(index)});
    }
    return writeArchive(path, items, false);
}

bool makeFolder(const QString &path, int pageCount)
{
    if (!QDir().mkpath(path)) {
        return false;
    }
    for (int index = 0; index < pageCount; ++index) {
        const QString page = QDir(path).filePath(
            QStringLiteral("page_%1.png").arg(index, 3, 10, QLatin1Char('0')));
        if (!writePage(page, pngBytes(index))) {
            return false;
        }
    }
    return true;
}

void dumpEvents(const std::vector<ketupaview::ui::NavigationPerfEvent> &events)
{
    for (const auto &event : events) {
        std::cerr << "perf-debug op=" << event.operationId
                  << " stage=" << static_cast<int>(event.stage)
                  << " duration_ns=" << event.durationNs << " amount=" << event.amount
                  << " flag=" << event.flag << '\n';
    }
}

qint64 eventTimestamp(const std::vector<ketupaview::ui::NavigationPerfEvent> &events,
                      ketupaview::ui::NavigationOperationId operationId,
                      ketupaview::ui::NavigationPerfStage stage)
{
    const auto event = std::find_if(events.begin(), events.end(),
                                    [operationId, stage](const auto &candidate) {
                                        return candidate.operationId == operationId &&
                                               candidate.stage == stage;
                                    });
    return event == events.end() ? 0 : event->timestampNs;
}

qint64 eventDuration(const std::vector<ketupaview::ui::NavigationPerfEvent> &events,
                     ketupaview::ui::NavigationOperationId operationId,
                     ketupaview::ui::NavigationPerfStage stage)
{
    qint64 total = 0;
    for (const auto &event : events) {
        if (event.operationId == operationId && event.stage == stage) {
            total += event.durationNs;
        }
    }
    return total;
}

qint64 eventCount(const std::vector<ketupaview::ui::NavigationPerfEvent> &events,
                  ketupaview::ui::NavigationOperationId operationId,
                  ketupaview::ui::NavigationPerfStage stage)
{
    return static_cast<qint64>(std::count_if(
        events.begin(), events.end(), [operationId, stage](const auto &event) {
            return event.operationId == operationId && event.stage == stage;
        }));
}

qint64 eventAmount(const std::vector<ketupaview::ui::NavigationPerfEvent> &events,
                   ketupaview::ui::NavigationOperationId operationId,
                   ketupaview::ui::NavigationPerfStage stage)
{
    qint64 amount = 0;
    for (const auto &event : events) {
        if (event.operationId == operationId && event.stage == stage) {
            amount += event.amount;
        }
    }
    return amount;
}

struct Sample final {
    QString scenario;
    int iteration = 0;
    ketupaview::ui::NavigationOperationId operationId = 0;
    qint64 totalNs = -1;
    qint64 catalogNs = 0;
    qint64 candidateListingNs = 0;
    qint64 archiveListNs = 0;
    qint64 archiveMemberReadNs = 0;
    qint64 archiveHeaderScanNs = 0;
    qint64 archiveHeaderScanEntries = 0;
    qint64 zipIndexOpenNs = 0;
    qint64 zipMemberLookupNs = 0;
    qint64 zipMemberDataReadNs = 0;
    qint64 decodeNs = 0;
    qint64 workerQueueWaitNs = 0;
    qint64 collectionFingerprintNs = 0;
    qint64 listingCacheLookupNs = 0;
    qint64 canvasPaintNs = 0;
    qint64 firstPaintDelayNs = -1;
    qint64 catalogScans = 0;
    qint64 catalogCandidates = 0;
    qint64 folderEnumerationNs = 0;
    qint64 guiThreadFolderEnumerations = 0;
    qint64 archiveListCalls = 0;
    qint64 readerOpens = 0;
    qint64 archiveListHeaders = 0;
    qint64 zipMemberReadCalls = 0;
    qint64 zipMemberBackend = 0;
    qint64 zipMemberFallbackReason = 0;
    qint64 memberBytes = 0;
    qint64 archiveDataReadCalls = 0;
    qint64 archiveDataSkipCalls = 0;
    qint64 imageCacheHits = 0;
    qint64 listingCacheHits = 0;
    qint64 listingCacheMisses = 0;
    qint64 prefetchQueued = 0;
    qint64 prefetchFinished = 0;
    int decodedCacheKiB = 0;
    int scaledCacheKiB = 0;
    qint64 listingCacheBytes = 0;
    int listingCacheEntries = 0;
    qint64 scaledCacheHits = 0;
    qint64 scaledCacheMisses = 0;
    qint64 scaledImageScaleNs = 0;
};

Sample sampleFor(const QString &scenario, int iteration,
                 ketupaview::ui::NavigationOperationId operationId,
                 const std::vector<ketupaview::ui::NavigationPerfEvent> &events)
{
    using ketupaview::ui::NavigationPerfStage;
    Sample sample;
    sample.scenario = scenario;
    sample.iteration = iteration;
    sample.operationId = operationId;
    const qint64 operationStart = eventTimestamp(
        events, operationId, NavigationPerfStage::OperationStart);
    const qint64 intent = eventTimestamp(events, operationId,
                                         NavigationPerfStage::CollectionIntent);
    const qint64 firstPaint = eventTimestamp(events, operationId,
                                             NavigationPerfStage::FirstPaint);
    const qint64 origin = intent > 0 ? intent : operationStart;
    if (origin > 0 && firstPaint > 0) {
        sample.totalNs = firstPaint - origin;
        sample.firstPaintDelayNs = sample.totalNs;
    }
    sample.catalogNs = eventDuration(events, operationId,
                                     NavigationPerfStage::CatalogEnumeration);
    sample.candidateListingNs =
        (eventDuration(events, operationId, NavigationPerfStage::CandidateArchiveListing) +
         eventDuration(events, operationId, NavigationPerfStage::CandidateFolderListing));
    sample.archiveListNs = eventDuration(events, operationId,
                                         NavigationPerfStage::ArchiveList);
    sample.archiveMemberReadNs = eventDuration(events, operationId,
                                               NavigationPerfStage::ArchiveMemberRead);
    sample.archiveHeaderScanNs = eventDuration(events, operationId,
                                               NavigationPerfStage::ArchiveHeaderScan);
    sample.archiveHeaderScanEntries = eventAmount(
        events, operationId, NavigationPerfStage::ArchiveHeaderScan);
    sample.zipIndexOpenNs = eventDuration(events, operationId,
                                          NavigationPerfStage::ZipIndexOpen);
    sample.zipMemberLookupNs = eventDuration(events, operationId,
                                             NavigationPerfStage::ZipMemberLookup);
    sample.zipMemberDataReadNs = eventDuration(events, operationId,
                                               NavigationPerfStage::ZipMemberDataRead);
    sample.decodeNs = eventDuration(events, operationId, NavigationPerfStage::ImageDecode);
    sample.workerQueueWaitNs = eventDuration(events, operationId,
                                             NavigationPerfStage::WorkerQueueWait);
    sample.collectionFingerprintNs = eventDuration(
        events, operationId, NavigationPerfStage::CollectionFingerprint);
    sample.listingCacheLookupNs = eventDuration(
        events, operationId, NavigationPerfStage::ListingCacheLookup);
    sample.listingCacheHits = eventCount(events, operationId,
                                         NavigationPerfStage::ListingCacheHit);
    sample.listingCacheMisses = eventCount(events, operationId,
                                           NavigationPerfStage::ListingCacheMiss);
    sample.prefetchQueued = eventCount(events, operationId,
                                       NavigationPerfStage::PrefetchQueued);
    sample.prefetchFinished = eventCount(events, operationId,
                                         NavigationPerfStage::PrefetchFinished);
    const auto firstPaintEvent = std::find_if(events.begin(), events.end(),
                                              [operationId](const auto &event) {
        return event.operationId == operationId &&
               event.stage == NavigationPerfStage::FirstPaint;
    });
    if (firstPaintEvent != events.end()) {
        sample.canvasPaintNs = firstPaintEvent->durationNs;
    }
    sample.catalogScans = eventCount(events, operationId,
                                     NavigationPerfStage::CatalogEnumeration);
    sample.catalogCandidates = eventAmount(events, operationId,
                                          NavigationPerfStage::CatalogEnumeration);
    sample.archiveListCalls = eventCount(events, operationId,
                                         NavigationPerfStage::ArchiveList);
    sample.readerOpens = eventAmount(events, operationId,
                                     NavigationPerfStage::ArchiveReaderOpen);
    sample.archiveListHeaders = eventAmount(events, operationId,
                                            NavigationPerfStage::ArchiveList);
    sample.zipMemberReadCalls = eventAmount(events, operationId,
                                            NavigationPerfStage::ZipMemberReadCalls);
    sample.zipMemberBackend = eventAmount(events, operationId,
                                          NavigationPerfStage::ZipMemberBackend);
    sample.zipMemberFallbackReason = eventAmount(events, operationId,
                                                  NavigationPerfStage::ZipMemberFallback);
    sample.memberBytes = eventAmount(events, operationId,
                                     NavigationPerfStage::ArchiveMemberBytes);
    sample.archiveDataReadCalls = eventAmount(events, operationId,
                                               NavigationPerfStage::ArchiveDataReadCalls);
    sample.archiveDataSkipCalls = eventAmount(events, operationId,
                                              NavigationPerfStage::ArchiveDataSkipCalls);
    sample.imageCacheHits = eventCount(events, operationId,
                                       NavigationPerfStage::ImageCacheHit);
    sample.scaledCacheHits = eventCount(events, operationId,
                                        NavigationPerfStage::ScaledImageCacheHit);
    sample.scaledCacheMisses = eventCount(events, operationId,
                                          NavigationPerfStage::ScaledImageCacheMiss);
    sample.scaledImageScaleNs = eventDuration(events, operationId,
                                              NavigationPerfStage::ScaledImageScale);
    sample.folderEnumerationNs = eventDuration(events, operationId,
                                               NavigationPerfStage::FolderImageEnumeration);
    sample.guiThreadFolderEnumerations = static_cast<qint64>(std::count_if(
        events.begin(), events.end(), [operationId](const auto &event) {
            return event.operationId == operationId &&
                   event.stage == NavigationPerfStage::FolderImageEnumeration && event.flag;
        }));
    return sample;
}

std::vector<ketupaview::ui::NavigationOperationId> operationIds(
    const std::vector<ketupaview::ui::NavigationPerfEvent> &events,
    ketupaview::ui::NavigationPerfStage stage)
{
    std::vector<ketupaview::ui::NavigationOperationId> ids;
    for (const auto &event : events) {
        if (event.stage == stage && event.operationId != 0 &&
            std::find(ids.begin(), ids.end(), event.operationId) == ids.end()) {
            ids.push_back(event.operationId);
        }
    }
    return ids;
}

double percentile(std::vector<double> values, double fraction)
{
    if (values.empty()) {
        return -1.0;
    }
    std::sort(values.begin(), values.end());
    const auto index = static_cast<std::size_t>(
        std::ceil(fraction * static_cast<double>(values.size())) - 1.0);
    return values[(std::min)(index, values.size() - 1)];
}

double nsToUs(qint64 nanoseconds)
{
    return static_cast<double>(nanoseconds) / 1000.0;
}

void printSamples(const std::vector<Sample> &samples)
{
    std::cout << "sample,scenario,iteration,op_id,total_to_first_canvas_paint_us,catalog_us,"
                 "target_listing_us,archive_list_us,archive_member_read_us,zip_index_open_us,"
                 "zip_member_lookup_us,zip_member_data_read_us,zip_member_backend,"
                 "zip_member_fallback_reason,decode_us,"
                 "folder_enumeration_us,gui_thread_folder_enumerations,worker_queue_wait_us,"
                 "collection_fingerprint_us,listing_cache_lookup_us,listing_cache_hits,"
                 "listing_cache_misses,prefetch_queued,prefetch_finished,canvas_paint_us,"
                 "catalog_scans,catalog_candidates,listImages_calls,reader_opens,"
                 "archive_list_headers,archive_header_scan_us,archive_header_scan_entries,"
                 "zip_member_read_calls,member_bytes,archive_data_read_calls,archive_data_skip_calls,"
                 "image_cache_hits,decoded_cache_kib,listing_cache_bytes,"
                 "listing_cache_entries,scaled_cache_hits,scaled_cache_misses,"
                 "scaled_cache_scale_us,scaled_cache_kib\n";
    for (const Sample &sample : samples) {
        std::cout << "sample," << sample.scenario.toStdString() << ',' << sample.iteration << ','
                  << sample.operationId << ',' << nsToUs(sample.totalNs) << ','
                  << nsToUs(sample.catalogNs) << ',' << nsToUs(sample.candidateListingNs) << ','
                  << nsToUs(sample.archiveListNs) << ',' << nsToUs(sample.archiveMemberReadNs)
                  << ',' << nsToUs(sample.zipIndexOpenNs) << ','
                  << nsToUs(sample.zipMemberLookupNs) << ','
                  << nsToUs(sample.zipMemberDataReadNs) << ',' << sample.zipMemberBackend << ','
                  << sample.zipMemberFallbackReason << ',' << nsToUs(sample.decodeNs) << ','
                  << nsToUs(sample.folderEnumerationNs) << ','
                  << sample.guiThreadFolderEnumerations << ','
                  << nsToUs(sample.workerQueueWaitNs) << ','
                  << nsToUs(sample.collectionFingerprintNs) << ','
                  << nsToUs(sample.listingCacheLookupNs) << ','
                  << sample.listingCacheHits << ',' << sample.listingCacheMisses << ','
                  << sample.prefetchQueued << ',' << sample.prefetchFinished << ','
                  << nsToUs(sample.canvasPaintNs)
                  << ','
                  << sample.catalogScans << ',' << sample.catalogCandidates << ','
                  << sample.archiveListCalls << ','
                  << sample.readerOpens << ',' << sample.archiveListHeaders << ','
                  << nsToUs(sample.archiveHeaderScanNs) << ','
                  << sample.archiveHeaderScanEntries << ',' << sample.zipMemberReadCalls << ','
                  << sample.memberBytes << ','
                  << sample.archiveDataReadCalls << ',' << sample.archiveDataSkipCalls << ','
                  << sample.imageCacheHits << ','
                  << sample.decodedCacheKiB << ',' << sample.listingCacheBytes << ','
                  << sample.listingCacheEntries << ',' << sample.scaledCacheHits << ','
                  << sample.scaledCacheMisses << ',' << nsToUs(sample.scaledImageScaleNs) << ','
                  << sample.scaledCacheKiB << '\n';
    }
    std::vector<QString> scenarios;
    for (const auto &sample : samples) {
        if (std::find(scenarios.cbegin(), scenarios.cend(), sample.scenario) ==
            scenarios.cend()) {
            scenarios.push_back(sample.scenario);
        }
    }
    for (const QString &scenario : scenarios) {
        std::vector<double> durations;
        for (const auto &sample : samples) {
            if (sample.scenario == scenario && sample.totalNs >= 0) {
                durations.push_back(nsToUs(sample.totalNs));
            }
        }
        if (!durations.empty()) {
            std::cout << "summary," << scenario.toStdString() << ",n=" << durations.size()
                      << ",p50_us=" << percentile(durations, 0.50)
                      << ",p95_us=" << percentile(durations, 0.95) << '\n';
        }
    }
}

} // namespace

class NavigationPerformanceBenchmark final {
public:
    static bool awaitImage(MainWindow &window, PerfCollector &collector,
                           ketupaview::ui::NavigationOperationId operationId)
    {
        QElapsedTimer timer;
        timer.start();
        bool ready = false;
        while (timer.elapsed() < 5000) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
            const auto events = collector.snapshot();
            const auto imageReady = std::find_if(
                events.begin(), events.end(), [operationId](const auto &event) {
                    return event.operationId == operationId &&
                           event.stage == ketupaview::ui::NavigationPerfStage::ImageReady;
                });
            if (imageReady != events.end()) {
                if (!imageReady->flag) {
                    std::cerr << "image decode failed op=" << operationId << '\n';
                    dumpEvents(events);
                    return false;
                }
                ready = true;
                break;
            }
            QThread::msleep(1);
        }
        if (!ready) {
            std::cerr << "image-ready timeout op=" << operationId
                      << " status=" << window.statusBar()->currentMessage().toStdString() << '\n';
            dumpEvents(collector.snapshot());
            return false;
        }

        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        auto events = collector.snapshot();
        const bool alreadyPainted = std::any_of(
            events.begin(), events.end(), [operationId](const auto &event) {
                return event.operationId == operationId &&
                       event.stage == ketupaview::ui::NavigationPerfStage::FirstPaint;
            });
        if (!alreadyPainted && window.canvas_->hasImage()) {
            // Force the actual canvas paint path when an offscreen platform
            // coalesces updates; this excludes compositor presentation latency.
            QImage frame(window.canvas_->size(), QImage::Format_ARGB32_Premultiplied);
            window.canvas_->render(&frame);
        }
        events = collector.snapshot();
        const bool painted = std::any_of(events.begin(), events.end(),
                                         [operationId](const auto &event) {
            return event.operationId == operationId &&
                   event.stage == ketupaview::ui::NavigationPerfStage::FirstPaint;
        });
        return painted && window.waitForPendingLoads(30000);
    }

    static ketupaview::ui::NavigationOperationId latestOperation(
        const PerfCollector &collector)
    {
        const auto events = collector.snapshot();
        for (auto it = events.crbegin(); it != events.crend(); ++it) {
            if (it->stage == ketupaview::ui::NavigationPerfStage::OperationStart) {
                return it->operationId;
            }
        }
        return 0;
    }

    static bool openAndWait(MainWindow &window, PerfCollector &collector,
                            const QString &path)
    {
        std::cerr << "BENCH open start" << std::endl;
        window.show();
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        collector.clear();
        window.openImage(path);
        const auto operationId = latestOperation(collector);
        if (operationId == 0) {
            std::cerr << "No operation id was recorded for openImage\n";
            dumpEvents(collector.snapshot());
        }
        const bool opened = operationId != 0 && awaitImage(window, collector, operationId);
        std::cerr << "BENCH open finished=" << opened << std::endl;
        return opened;
    }

    static bool switchAndWait(MainWindow &window, PerfCollector &collector, bool forward,
                              QString scenario, int iteration,
                              std::vector<Sample> &samples)
    {
        std::cerr << "BENCH switch " << scenario.toStdString() << ' ' << iteration
                  << " start" << std::endl;
        collector.clear();
        window.navigationCommands_->navigateCollection(forward);
        const auto eventsAtStart = collector.snapshot();
        ketupaview::ui::NavigationOperationId operationId = 0;
        for (auto it = eventsAtStart.crbegin(); it != eventsAtStart.crend(); ++it) {
            if (it->stage == ketupaview::ui::NavigationPerfStage::CollectionIntent) {
                operationId = it->operationId;
                break;
            }
        }
        if (operationId == 0 || !awaitImage(window, collector, operationId)) {
            if (operationId == 0) {
                std::cerr << "No collection intent recorded\n";
                dumpEvents(eventsAtStart);
            }
            return false;
        }
        Sample sample = sampleFor(scenario, iteration, operationId, collector.snapshot());
        sample.decodedCacheKiB = window.imageLoadingController_->cacheCostKiB();
        sample.scaledCacheKiB = window.canvas_->scaledImageCacheCostKiB();
        sample.listingCacheBytes = window.navigationController_->listingCacheEstimatedBytes();
        sample.listingCacheEntries = window.navigationController_->listingCacheEntryCount();
        samples.push_back(std::move(sample));
        std::cerr << "BENCH switch finished=" << scenario.toStdString() << ' ' << iteration
                  << std::endl;
        return true;
    }

    static bool repeatedColdSwitches(const QString &root, const QString &profileRoot,
                                     const QString &startArchive, bool forward,
                                     const QString &scenario, int repetitions,
                                     PerfCollector &collector, std::vector<Sample> &samples)
    {
        for (int iteration = 0; iteration < repetitions; ++iteration) {
            MainWindow coldWindow(
                nullptr, QDir(profileRoot).filePath(
                             QStringLiteral("%1-%2.ini").arg(scenario).arg(iteration)));
            if (!openAndWait(coldWindow, collector, QDir(root).filePath(startArchive)) ||
                !switchAndWait(coldWindow, collector, forward, scenario, iteration + 1,
                               samples)) {
                return false;
            }
        }
        return true;
    }

    static bool repeatedColdFileOpens(const QString &filePath, const QString &profileRoot,
                                      const QString &scenario, int repetitions,
                                      PerfCollector &collector, std::vector<Sample> &samples)
    {
        for (int iteration = 0; iteration < repetitions; ++iteration) {
            MainWindow coldWindow(
                nullptr, QDir(profileRoot).filePath(
                             QStringLiteral("%1-%2.ini").arg(scenario).arg(iteration)));
            if (!openAndWait(coldWindow, collector, filePath)) {
                return false;
            }
            const auto operationId = latestOperation(collector);
            Sample sample = sampleFor(scenario, iteration + 1, operationId,
                                      collector.snapshot());
            sample.decodedCacheKiB = coldWindow.imageLoadingController_->cacheCostKiB();
            sample.scaledCacheKiB = coldWindow.canvas_->scaledImageCacheCostKiB();
            sample.listingCacheBytes =
                coldWindow.navigationController_->listingCacheEstimatedBytes();
            sample.listingCacheEntries =
                coldWindow.navigationController_->listingCacheEntryCount();
            samples.push_back(std::move(sample));
        }
        return true;
    }

    static bool run(MainWindow &window, PerfCollector &collector, const QString &root,
                    const QString &profileRoot, int warmSwitches,
                    std::vector<Sample> &samples)
    {
        std::cerr << "BENCH workload start" << std::endl;
        window.show();
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);

        const QString metadataRoot = QDir(root).filePath(QStringLiteral("metadata-only"));
        const QString metadataFolder = QDir(metadataRoot).filePath(QStringLiteral("current"));
        if (!QDir().mkpath(metadataFolder) ||
            !writePage(QDir(metadataFolder).filePath(QStringLiteral("page.png")), pngBytes(3))) {
            return false;
        }
        for (int index = 0; index < 100; ++index) {
            const QString candidate = QDir(metadataRoot).filePath(
                QStringLiteral("unselected-%1.zip").arg(index, 3, 10, QLatin1Char('0')));
            if (!writePage(candidate, QByteArray("synthetic corrupt-looking archive name"))) {
                return false;
            }
        }
        collector.clear();
        window.openImage(QDir(metadataFolder).filePath(QStringLiteral("page.png")));
        const auto metadataOperation = latestOperation(collector);
        if (metadataOperation == 0 || !awaitImage(window, collector, metadataOperation)) {
            return false;
        }
        samples.push_back(sampleFor(QStringLiteral("S1_metadata_100_unselected_archives"), 1,
                                    metadataOperation, collector.snapshot()));
        samples.back().decodedCacheKiB = window.imageLoadingController_->cacheCostKiB();
        samples.back().scaledCacheKiB = window.canvas_->scaledImageCacheCostKiB();
        samples.back().listingCacheBytes =
            window.navigationController_->listingCacheEstimatedBytes();
        samples.back().listingCacheEntries =
            window.navigationController_->listingCacheEntryCount();
        std::cerr << "BENCH S1 complete" << std::endl;

        if (!repeatedColdSwitches(root, profileRoot, QStringLiteral("volume2.zip"), true,
                                  QStringLiteral("S2_cold_zip_to_cbz"), warmSwitches,
                                  collector, samples) ||
            !repeatedColdSwitches(root, profileRoot, QStringLiteral("volume3.cbz"), true,
                                  QStringLiteral("S2_cold_cbz_to_7z"), warmSwitches,
                                  collector, samples)) {
            return false;
        }
        const QString archiveA = QDir(root).filePath(QStringLiteral("volume2.zip"));
        if (!openAndWait(window, collector, archiveA)) {
            return false;
        }
        std::cerr << "BENCH S2 complete" << std::endl;

        // Warm the two-archive cycle, then collect 20 forward/reverse pairs.
        if (!switchAndWait(window, collector, true, QStringLiteral("S3_warmup"), 0, samples) ||
            !switchAndWait(window, collector, false, QStringLiteral("S3_warmup"), 1, samples)) {
            return false;
        }
        samples.erase(std::remove_if(samples.begin(), samples.end(), [](const Sample &sample) {
            return sample.scenario == QStringLiteral("S3_warmup");
        }), samples.end());
        for (int index = 0; index < warmSwitches; ++index) {
            if (!switchAndWait(window, collector, true, QStringLiteral("S3_warm_zip_to_cbz"),
                               index + 1, samples) ||
                !switchAndWait(window, collector, false, QStringLiteral("S3_warm_cbz_to_zip"),
                               index + 1, samples)) {
                return false;
            }
        }

        const QString lateRoot = QDir(root).filePath(QStringLiteral("late-member"));
        if (!QDir().mkpath(lateRoot) ||
            !makeArchive(QDir(lateRoot).filePath(QStringLiteral("volume2.zip")), 50) ||
            !makeArchive(QDir(lateRoot).filePath(QStringLiteral("volume10.zip")), 60,
                         false, true)) {
            return false;
        }
        if (!repeatedColdSwitches(lateRoot, profileRoot, QStringLiteral("volume2.zip"), true,
                                  QStringLiteral("S4_late_zip_member"), warmSwitches,
                                  collector, samples)) {
            return false;
        }

        const QString folderRoot = QDir(root).filePath(QStringLiteral("many-images"));
        if (!makeFolder(folderRoot, 120)) {
            return false;
        }
        const QString oneImage = QDir(folderRoot).filePath(QStringLiteral("page_000.png"));
        if (!repeatedColdFileOpens(oneImage, profileRoot,
                                   QStringLiteral("S6_single_file_large_folder"),
                                   warmSwitches, collector, samples)) {
            return false;
        }

        const QString largeRoot = QDir(root).filePath(QStringLiteral("large-images"));
        if (!QDir().mkpath(largeRoot) ||
            !makeLargeArchive(QDir(largeRoot).filePath(QStringLiteral("volume2.zip")), 8) ||
            !makeLargeArchive(QDir(largeRoot).filePath(QStringLiteral("volume3.cbz")), 8)) {
            return false;
        }
        MainWindow largeWindow(nullptr, QDir(profileRoot).filePath(QStringLiteral("s9.ini")));
        const QString largeA = QDir(largeRoot).filePath(QStringLiteral("volume2.zip"));
        if (!openAndWait(largeWindow, collector, largeA) ||
            !switchAndWait(largeWindow, collector, true, QStringLiteral("S9_large_first"), 1,
                           samples) ||
            !switchAndWait(largeWindow, collector, false, QStringLiteral("S9_large_warmup"), 1,
                           samples) ||
            !switchAndWait(largeWindow, collector, true, QStringLiteral("S9_large_warmup"), 2,
                           samples)) {
            return false;
        }
        samples.erase(std::remove_if(samples.begin(), samples.end(), [](const Sample &sample) {
            return sample.scenario == QStringLiteral("S9_large_warmup");
        }), samples.end());
        for (int index = 0; index < warmSwitches; ++index) {
            if (!switchAndWait(largeWindow, collector, false,
                               QStringLiteral("S9_large_warm_cbz_to_zip"), index + 1,
                               samples) ||
                !switchAndWait(largeWindow, collector, true,
                               QStringLiteral("S9_large_warm_zip_to_cbz"), index + 1,
                               samples)) {
                return false;
            }
        }
        return true;
    }
};

int main(int argc, char **argv)
{
    QApplication application(argc, argv);
    QTemporaryDir fixtureRoot;
    if (!fixtureRoot.isValid()) {
        return 2;
    }
    const int warmPairs = application.arguments().size() > 1
                              ? (std::max)(20, application.arguments().at(1).toInt())
                              : 20;
    const QString root = fixtureRoot.path();
    const QString profileRoot = QDir(root).filePath(QStringLiteral("profile"));
    if (!QDir().mkpath(profileRoot)) {
        return 2;
    }

    constexpr int pageCount = 120;
    if (!makeArchive(QDir(root).filePath(QStringLiteral("volume2.zip")), pageCount) ||
        !makeArchive(QDir(root).filePath(QStringLiteral("volume3.cbz")), pageCount) ||
        !makeArchive(QDir(root).filePath(QStringLiteral("volume10.7z")), pageCount, true)) {
        std::cerr << "Synthetic archive fixture generation failed\n";
        return 2;
    }
    for (int index = 0; index < 256; ++index) {
        const QString name = QStringLiteral("zz-unselected-%1.zip")
                                 .arg(index, 3, 10, QLatin1Char('0'));
        if (!writePage(QDir(root).filePath(name), QByteArray("synthetic non-archive payload"))) {
            return 2;
        }
    }
    const auto items = imageItems(pageCount);
    qint64 totalArchiveBytes = 0;
    for (const QString &name : {QStringLiteral("volume2.zip"), QStringLiteral("volume3.cbz"),
                                QStringLiteral("volume10.7z")}) {
        totalArchiveBytes += QFileInfo(QDir(root).filePath(name)).size();
    }
    std::cout << "fixture,three archives,formats=ZIP/CBZ/7z,pages_per_archive=" << pageCount
              << ",unselected_archive_names=256"
              << ",synthetic_png_bytes="
              << (items.empty() ? 0 : items.front().bytes.size())
              << ",combined_archive_bytes=" << totalArchiveBytes << '\n';

    PerfCollector collector;
    ketupaview::ui::NavigationPerformance::setObserver(
        [&collector](const auto &event) { collector.add(event); });
    std::vector<Sample> samples;
    bool ok = false;
    {
        MainWindow window(nullptr, QDir(profileRoot).filePath(QStringLiteral("main.ini")));
        ok = NavigationPerformanceBenchmark::run(window, collector, root, profileRoot,
                                                 warmPairs, samples);
    }
    ketupaview::ui::NavigationPerformance::clearObserver();
    if (!ok) {
        std::cerr << "Benchmark workload failed to reach a first paint\n";
        return 1;
    }
    printSamples(samples);
    return 0;
}
