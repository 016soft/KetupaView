#include <ketupaview/archive/archive_backend.h>
#include "performance/navigation_performance.h"

#include <QApplication>
#include <QBuffer>
#include <QCryptographicHash>
#include <QEventLoop>
#include <QImage>
#include <QImageReader>
#include <QPaintEvent>
#include <QPainter>
#include <QTimer>
#include <QWidget>

#include <zip.h>

#ifndef ZIP_CM_ZSTD
#define ZIP_CM_ZSTD 93 // libzip older than 1.8 (see zip_archive_utils.h)
#endif

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#if defined(_WIN32)
#include <windows.h>
#include <psapi.h>
#pragma comment(lib, "Psapi.lib")
#else
#include <sys/resource.h>
#endif

namespace {

using Clock = std::chrono::steady_clock;
using ketupaview::ui::NavigationOperationId;
using ketupaview::ui::NavigationPerfEvent;
using ketupaview::ui::NavigationPerfStage;

qint64 nowNs()
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               Clock::now().time_since_epoch())
        .count();
}

std::uint64_t peakWorkingSetBytes()
{
#if defined(_WIN32)
    PROCESS_MEMORY_COUNTERS counters{};
    counters.cb = sizeof(counters);
    return GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters))
               ? static_cast<std::uint64_t>(counters.PeakWorkingSetSize)
               : 0;
#else
    rusage usage{};
    if (getrusage(RUSAGE_SELF, &usage) != 0) {
        return 0;
    }
    return static_cast<std::uint64_t>(usage.ru_maxrss) * 1024;
#endif
}

struct EventCollector final {
    void add(const NavigationPerfEvent &event)
    {
        std::lock_guard lock(mutex);
        events.push_back(event);
    }

    [[nodiscard]] std::vector<NavigationPerfEvent> forOperation(
        NavigationOperationId operationId) const
    {
        std::lock_guard lock(mutex);
        std::vector<NavigationPerfEvent> result;
        std::copy_if(events.begin(), events.end(), std::back_inserter(result),
                     [operationId](const auto &event) {
                         return event.operationId == operationId;
                     });
        return result;
    }

    mutable std::mutex mutex;
    std::vector<NavigationPerfEvent> events;
};

qint64 duration(const std::vector<NavigationPerfEvent> &events,
                NavigationPerfStage stage)
{
    qint64 result = 0;
    for (const auto &event : events) {
        if (event.stage == stage) {
            result += event.durationNs;
        }
    }
    return result;
}

qint64 amount(const std::vector<NavigationPerfEvent> &events,
              NavigationPerfStage stage)
{
    qint64 result = 0;
    for (const auto &event : events) {
        if (event.stage == stage) {
            result += event.amount;
        }
    }
    return result;
}

class PaintProbe final : public QWidget {
public:
    void setImage(const QImage &image, QEventLoop *loop)
    {
        image_ = image;
        loop_ = loop;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.drawImage(rect(), image_);
        if (loop_ != nullptr) {
            QEventLoop *loop = std::exchange(loop_, nullptr);
            loop->quit();
        }
    }

private:
    QImage image_;
    QEventLoop *loop_ = nullptr;
};

bool waitForPaint(PaintProbe &probe, const QImage &image, qint64 *paintDurationNs)
{
    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    const qint64 started = nowNs();
    probe.setImage(image, &loop);
    timeout.start(5000);
    loop.exec();
    *paintDurationNs = std::max<qint64>(0, nowNs() - started);
    return timeout.isActive();
}

} // namespace

int main(int argc, char **argv)
{
    QApplication application(argc, argv);
    const QStringList arguments = application.arguments();
    if (arguments.size() == 2 && arguments.at(1) == QStringLiteral("--zip-method-support")) {
        for (const zip_int32_t method : {ZIP_CM_STORE, ZIP_CM_DEFLATE, ZIP_CM_BZIP2,
                                         ZIP_CM_LZMA, ZIP_CM_ZSTD, ZIP_CM_XZ}) {
            std::cout << method << ',' << zip_compression_method_supported(method, 0) << '\n';
        }
        return 0;
    }
    const bool tracing = arguments.size() == 6;
    if (!tracing && (arguments.size() != 7 ||
                     arguments.at(6) != QStringLiteral("--no-trace"))) {
        std::cerr << "usage: archive_member_read_benchmark <libarchive|indexed> "
                     "<archive> <member> <index> <sha256> [--no-trace]\n";
        return 2;
    }

    const QString mode = arguments.at(1);
    const QString archivePath = arguments.at(2);
    const QString memberPath = arguments.at(3);
    bool indexValid = false;
    const std::uint64_t memberIndex = arguments.at(4).toULongLong(&indexValid);
    if (!indexValid || (mode != QStringLiteral("libarchive") &&
                        mode != QStringLiteral("indexed"))) {
        return 2;
    }
    const QByteArray expectedSha256 = arguments.at(5).toLatin1().toLower();
    if (expectedSha256.size() != 64) {
        return 2;
    }

    EventCollector collector;
    if (tracing) {
        ketupaview::ui::NavigationPerformance::setObserver(
            [&collector](const auto &event) { collector.add(event); });
    }

    const qint64 totalStarted = nowNs();
    const NavigationOperationId listOperation =
        ketupaview::ui::NavigationPerformance::beginOperation(false);
    const qint64 listingStarted = nowNs();
    ketupaview::archive::ListingResult listing;
    {
        ketupaview::ui::NavigationPerformance::OperationScope scope(
            listOperation, ketupaview::ui::NavigationPerfThread::ArchiveWorker);
        listing = ketupaview::archive::listImages(
            archivePath, {QStringLiteral("png"), QStringLiteral("bmp"),
                          QStringLiteral("jpg"), QStringLiteral("webp")});
    }
    const qint64 listingNs = nowNs() - listingStarted;
    const auto selectedEntry = std::find_if(
        listing.images.cbegin(), listing.images.cend(),
        [&memberPath](const auto &entry) { return entry.path == memberPath; });
    if (!listing.error.isEmpty() || selectedEntry == listing.images.cend() ||
        (mode == QStringLiteral("indexed") &&
         selectedEntry->zipCentralDirectoryIndex != static_cast<std::int64_t>(memberIndex))) {
        ketupaview::ui::NavigationPerformance::clearObserver();
        std::cerr << "listing failed or selected member index did not match generated fixture\n";
        return 1;
    }

    const NavigationOperationId readOperation =
        ketupaview::ui::NavigationPerformance::beginOperation(false);
    ketupaview::archive::ReadResult read;
    const qint64 readWallStarted = nowNs();
    if (mode == QStringLiteral("libarchive")) {
        ketupaview::ui::NavigationPerformance::OperationScope scope(
            readOperation, ketupaview::ui::NavigationPerfThread::ImageWorker);
        read = ketupaview::archive::readImageEntry(archivePath, memberPath);
    } else {
        ketupaview::ui::NavigationPerformance::OperationScope scope(
            readOperation, ketupaview::ui::NavigationPerfThread::ImageWorker);
        const ketupaview::archive::ZipEntryLocator locator{
            selectedEntry->zipCentralDirectoryIndex, listing.archiveSizeBytes,
            listing.archiveModifiedTimeMs, selectedEntry->uncompressedSize,
            selectedEntry->modifiedTimeSeconds, selectedEntry->zipCrc32};
        read = ketupaview::archive::readImageEntry(archivePath, memberPath, locator);
    }
    const qint64 readWallNs = nowNs() - readWallStarted;
    const auto readEvents = collector.forOperation(readOperation);
    const QByteArray actualSha256 = QCryptographicHash::hash(read.bytes, QCryptographicHash::Sha256).toHex();
    if (!read.error.isEmpty() || read.bytes.isEmpty() || actualSha256 != expectedSha256) {
        ketupaview::ui::NavigationPerformance::clearObserver();
        std::cerr << "read failed or target content hash mismatch\n";
        return 1;
    }

    QBuffer buffer(&read.bytes);
    if (!buffer.open(QIODevice::ReadOnly)) {
        return 1;
    }
    QImageReader imageReader(&buffer);
    const qint64 decodeStarted = nowNs();
    const QImage image = imageReader.read();
    const qint64 decodeNs = nowNs() - decodeStarted;
    if (image.isNull()) {
        ketupaview::ui::NavigationPerformance::clearObserver();
        std::cerr << "generated target did not decode as an image\n";
        return 1;
    }

    PaintProbe probe;
    probe.resize(image.size());
    probe.show();
    application.processEvents();
    qint64 paintNs = 0;
    if (!waitForPaint(probe, image, &paintNs)) {
        ketupaview::ui::NavigationPerformance::clearObserver();
        std::cerr << "Qt paint did not complete\n";
        return 1;
    }
    const qint64 totalNs = nowNs() - totalStarted;
    ketupaview::ui::NavigationPerformance::clearObserver();

    const bool indexed = mode == QStringLiteral("indexed");
    const qint64 readOpenNs = duration(
        readEvents, indexed ? NavigationPerfStage::ZipIndexOpen
                            : NavigationPerfStage::ArchiveReaderOpen);
    const qint64 memberLookupNs = duration(readEvents, NavigationPerfStage::ZipMemberLookup);
    const qint64 headerScanNs = duration(readEvents, NavigationPerfStage::ArchiveHeaderScan);
    const qint64 memberExtractNs = duration(
        readEvents, indexed ? NavigationPerfStage::ZipMemberDataRead
                            : NavigationPerfStage::ArchiveMemberExtract);
    const qint64 headersScanned = amount(readEvents, NavigationPerfStage::ArchiveHeaderScan);
    const qint64 dataSkips = amount(readEvents, NavigationPerfStage::ArchiveDataSkipCalls);
    std::cout << std::setprecision(9)
              << "{\"ok\":true,\"mode\":\"" << mode.toLatin1().constData()
              << "\",\"listing_ms\":" << listingNs / 1'000'000.0
              << ",\"target_index\":" << memberIndex
              << ",\"read_open_ms\":" << readOpenNs / 1'000'000.0
              << ",\"member_lookup_ms\":" << memberLookupNs / 1'000'000.0
              << ",\"header_scan_ms\":" << headerScanNs / 1'000'000.0
              << ",\"member_read_ms\":" << readWallNs / 1'000'000.0
              << ",\"member_extract_ms\":" << memberExtractNs / 1'000'000.0
              << ",\"headers_scanned\":" << headersScanned
              << ",\"data_skips\":" << dataSkips
              << ",\"member_bytes\":" << read.bytes.size()
              << ",\"member_sha256\":\"" << actualSha256.constData() << "\""
              << ",\"decode_ms\":" << decodeNs / 1'000'000.0
              << ",\"first_qt_paint_ms\":" << paintNs / 1'000'000.0
              << ",\"total_ms\":" << totalNs / 1'000'000.0
              << ",\"image_width\":" << image.width()
              << ",\"image_height\":" << image.height()
              << ",\"peak_working_set_bytes\":" << peakWorkingSetBytes() << "}\n";
    return 0;
}
