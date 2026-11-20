// Decoding at window size, sharper re-decodes, the prefetch window and the
// report's storage and decode statistics.
#include "image/display_size_decoding.h"
#include "image/image_canvas.h"
#include "image/image_decoder.h"
#include "image/image_loading_controller.h"
#include "image/reduced_image_tracker.h"
#include "performance/image_trace.h"
#include "performance/media_statistics.h"
#include "preferences/image_processing_page.h"

#include <ketupaview/core/viewer_preferences.h>

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QHash>
#include <QImageReader>
#include <QImageWriter>
#include <QJsonArray>
#include <QJsonObject>
#include <QMutex>
#include <QMutexLocker>
#include <QPainter>
#include <QSettings>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QThread>

#include <functional>
#include <iostream>

namespace {

using ketupaview::ImageReference;
using ketupaview::ReducedDecoding;
using ketupaview::ui::DisplayDecodeTarget;
using ketupaview::ui::ImageDecodeResult;
using ketupaview::ui::ImageLoadingController;

bool check(bool condition, const char *description)
{
    if (!condition) {
        std::cerr << "FAIL: " << description << '\n';
        return false;
    }
    std::cout << "PASS: " << description << '\n';
    return true;
}

bool waitUntil(const std::function<bool()> &predicate, int timeoutMs = 5000)
{
    QElapsedTimer timer;
    timer.start();
    while (!predicate() && timer.elapsed() < timeoutMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
        QThread::msleep(1);
    }
    QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
    return predicate();
}

// A noisy image, so JPEG and PNG files are realistically large.
QImage patternImage(int width, int height)
{
    QImage image(width, height, QImage::Format_RGB32);
    QPainter painter(&image);
    painter.fillRect(image.rect(), Qt::darkBlue);
    for (int x = 0; x < width; x += 37) {
        painter.setPen(QColor::fromHsv(x % 360, 200, 230));
        painter.drawLine(x, 0, width - x, height);
    }
    return image;
}

ImageReference fileReference(const QString &path)
{
    return ImageReference{ketupaview::ui::toUtf8Path(path), {}, 1, 1};
}

bool reducedSizeRule()
{
    bool ok = true;
    const auto reduced = ketupaview::ui::reducedDisplaySize({8000, 6000}, {1600, 1200});
    ok &= check(reduced && *reduced == QSize(1600, 1200),
                "a large image reduces to the size it is fitted at");
    // A tall page fitted to the window's width needs the larger scale.
    const auto tall = ketupaview::ui::reducedDisplaySize({2000, 8000}, {1000, 800});
    ok &= check(tall && tall->width() >= 1000,
                "a tall page keeps enough pixels to be fitted to the window's width");
    ok &= check(!ketupaview::ui::reducedDisplaySize({2000, 1500}, {1600, 1200}),
                "an image barely larger than the view is decoded at full size");
    ok &= check(!ketupaview::ui::reducedDisplaySize({8000, 6000}, {}),
                "no view size means no reduction");
    return ok;
}

bool decoderReducesForDisplay(const QTemporaryDir &directory)
{
    bool ok = true;
    const QString jpegPath = directory.filePath(QStringLiteral("large.jpg"));
    const QString bmpPath = directory.filePath(QStringLiteral("large.bmp"));
    const QImage source = patternImage(4000, 3000);
    ok &= check(source.save(jpegPath, "JPEG", 90) && source.save(bmpPath, "BMP"),
                "precondition: large JPEG and BMP fixtures written");
    const DisplayDecodeTarget view{{1000, 750}, ReducedDecoding::FastFormats};

    QElapsedTimer timer;
    timer.start();
    const ImageDecodeResult full = ketupaview::ui::decodeImage(fileReference(jpegPath), false);
    const qint64 fullMs = timer.restart();
    const ImageDecodeResult jpeg =
        ketupaview::ui::decodeImage(fileReference(jpegPath), false,
                                    ketupaview::archive::MaxImageEntryBytes, view);
    const qint64 reducedMs = timer.elapsed();
    std::cout << "INFO: 12 MP JPEG full decode " << fullMs << " ms, at window size "
              << reducedMs << " ms\n";
    ok &= check(!full.reducedForDisplay && full.image.size() == QSize(4000, 3000),
                "without a view the JPEG is decoded at full size");
    ok &= check(jpeg.reducedForDisplay && jpeg.image.size() == QSize(1000, 750) &&
                    jpeg.sourceSize == QSize(4000, 3000),
                "a JPEG is decoded at 1/4 size directly and reports its full size");

    const ImageDecodeResult off =
        ketupaview::ui::decodeImage(fileReference(jpegPath), false,
                                    ketupaview::archive::MaxImageEntryBytes,
                                    {{1000, 750}, ReducedDecoding::Off});
    ok &= check(!off.reducedForDisplay && off.image.size() == QSize(4000, 3000),
                "with reduced decoding off the JPEG is decoded at full size");

    const bool bmpScales = QImageReader(bmpPath).supportsOption(QImageIOHandler::ScaledSize);
    const ImageDecodeResult bmpFast =
        ketupaview::ui::decodeImage(fileReference(bmpPath), false,
                                    ketupaview::archive::MaxImageEntryBytes, view);
    ok &= check(bmpScales == bmpFast.reducedForDisplay,
                "fast formats only: a format without scaled reading stays full size");
    const ImageDecodeResult bmpAll = ketupaview::ui::decodeImage(
        fileReference(bmpPath), false, ketupaview::archive::MaxImageEntryBytes,
        {{1000, 750}, ReducedDecoding::AllFormats});
    ok &= check(bmpAll.reducedForDisplay && bmpAll.image.width() <= 1001 &&
                    bmpAll.image.width() >= 1000 && bmpAll.sourceSize == QSize(4000, 3000),
                "all formats: any image is reduced after decoding");
    return ok;
}

bool trackerAsksOnce()
{
    bool ok = true;
    ketupaview::ui::ReducedImageTracker tracker;
    tracker.reset({1000, 750}, {4000, 3000});
    ok &= check(tracker.reduced() && tracker.fullSize() == QSize(4000, 3000),
                "a reduced image keeps its full size");
    ok &= check(!tracker.sharperSizeNeeded(0.25), "fitted, the reduced pixels suffice");
    const auto zoomed = tracker.sharperSizeNeeded(0.5);
    ok &= check(zoomed && zoomed->width() == 3000,
                "zooming in asks for more pixels, with headroom");
    ok &= check(!tracker.sharperSizeNeeded(0.55), "the next zoom step does not ask again");
    const auto actual = tracker.sharperSizeNeeded(1.0);
    ok &= check(actual && actual->isEmpty(), "actual size asks for the full image");
    bool used = false;
    ok &= check(!tracker.waitForFullImage([&used](const QImage &) { used = true; }),
                "the full image is not asked for twice");
    const auto waiters = tracker.sharpened({4000, 3000});
    for (const auto &use : waiters) {
        use(QImage());
    }
    ok &= check(used && !tracker.reduced(), "waiters get the full image once it arrives");
    return ok;
}

bool canvasShowsFullSizeAndAsksForPixels()
{
    bool ok = true;
    ImageCanvas canvas;
    canvas.resize(400, 300);
    QList<QSize> requests;
    canvas.setSharperImageHandler([&requests](QSize size) { requests.append(size); });
    QImage reduced(1000, 750, QImage::Format_RGB32);
    reduced.fill(Qt::red);
    canvas.setImage(reduced, 0, QStringLiteral("reduced"), QSize(4000, 3000));
    ok &= check(canvas.showsReducedImage() && canvas.imageSize() == QSize(4000, 3000),
                "the canvas reports the full image size for a reduced image");
    (void)canvas.grab();
    QCoreApplication::processEvents();
    ok &= check(requests.isEmpty(), "fitted to the window, no sharper image is needed");
    canvas.showActualSize();
    (void)canvas.grab();
    ok &= check(waitUntil([&] { return !requests.isEmpty(); }, 1000) &&
                    requests.last().isEmpty(),
                "actual size asks for the full image");
    QImage copied;
    canvas.withFullImage([&copied](const QImage &image) { copied = image; });
    QImage full(4000, 3000, QImage::Format_RGB32);
    full.fill(Qt::green);
    canvas.setSharperImage(full);
    ok &= check(!canvas.showsReducedImage() && copied.size() == QSize(4000, 3000) &&
                    canvas.imageSize() == QSize(4000, 3000),
                "the sharper image replaces the pixels and reaches waiting copies");
    return ok;
}

// Decodes instantly to an image of the size set per test, counting calls.
class CountingDecoder final {
public:
    explicit CountingDecoder(QSize size)
        : size_(size)
    {
    }

    ketupaview::ui::ImageLoadingFileOperations operations()
    {
        ketupaview::ui::ImageLoadingFileOperations operations;
        operations.getRevision = [](const QString &, ketupaview::CollectionKind,
                                    const QStringList &) {
            ketupaview::ui::CollectionRevision revision;
            revision.valid = true;
            revision.sizeBytes = 1;
            revision.modifiedTimeMs = 1;
            return revision;
        };
        operations.decode = [this](const ImageReference &source, bool, std::int64_t) {
            {
                QMutexLocker locker(&mutex_);
                ++calls_[ketupaview::ui::fromUtf8Path(source.entryPath)];
            }
            ImageDecodeResult result;
            result.image = QImage(size_, QImage::Format_RGB32);
            result.image.fill(Qt::gray);
            return result;
        };
        return operations;
    }

    int calls(const QString &name)
    {
        QMutexLocker locker(&mutex_);
        return calls_.value(name);
    }

private:
    QSize size_;
    QMutex mutex_;
    QHash<QString, int> calls_;
};

// Archive members: their revision comes from the fake operations, while a
// file's would come from the real file system.
ketupaview::ImageSequence pages(int count, int current)
{
    std::vector<ImageReference> references;
    for (int index = 0; index < count; ++index) {
        references.push_back(ImageReference{"book.zip",
                                             ketupaview::ui::toUtf8Path(
                                                 QStringLiteral("p%1").arg(index)),
                                             1, 1});
    }
    ketupaview::ImageSequence sequence;
    sequence.setPages(references, references.at(static_cast<std::size_t>(current)));
    return sequence;
}

// Prefetches around `current` twice (the second time with a known size)
// and returns which pages were decoded.
QList<int> prefetchedPages(QSize imageSize, int current, int previous = -1)
{
    CountingDecoder decoder(imageSize);
    ImageLoadingController loader(nullptr, decoder.operations());
    loader.setCacheMaximumCostKiB(4 * 1024);
    loader.setPrefetchSettings({4, 1, 50});
    if (previous >= 0) {
        loader.prefetchNeighbors(pages(10, previous), false);
        (void)loader.waitForPendingLoads(5000);
    }
    loader.prefetchNeighbors(pages(10, current), false);
    (void)loader.waitForPendingLoads(5000);
    loader.prefetchNeighbors(pages(10, current), false);
    (void)loader.waitForPendingLoads(5000);
    QList<int> decoded;
    for (int index = 0; index < 10; ++index) {
        if (decoder.calls(QStringLiteral("p%1").arg(index)) > 0) {
            decoded.append(index);
        }
    }
    std::cout << "INFO: prefetched";
    for (const int index : decoded) {
        std::cout << ' ' << index;
    }
    std::cout << '\n';
    return decoded;
}

bool prefetchWindowFollowsSizeAndDirection()
{
    bool ok = true;
    // 64×64 RGB32 is 16 KiB: four pages ahead and one behind fit easily.
    const QList<int> small = prefetchedPages({64, 64}, 2);
    ok &= check(small == QList<int>({1, 3, 4, 5, 6}),
                "small pages: four ahead and one behind are prefetched");
    // 512×512 RGB32 is 1 MiB; half of the 4 MiB cache holds two pages.
    const QList<int> large = prefetchedPages({512, 512}, 2);
    ok &= check(large.size() == 2 && large.contains(3),
                "large pages: only as many as fit in the prefetch memory share");
    // Moving from page 6 to 5 reads backwards.
    const QList<int> backwards = prefetchedPages({64, 64}, 5, 6);
    ok &= check(backwards.contains(1) && backwards.contains(4) && !backwards.contains(8),
                "reading backwards prefetches the pages before the current one");
    return ok;
}

ketupaview::ui::NavigationTraceRecord event(ketupaview::ui::NavigationPerfStage stage,
                                            qint64 amount, qint64 durationNs = 0,
                                            bool flag = true, quint32 thread = 7)
{
    ketupaview::ui::NavigationTraceRecord record;
    record.operationId = 42;
    record.threadIndex = thread;
    record.stage = stage;
    record.amount = amount;
    record.durationNs = durationNs;
    record.flag = flag;
    return record;
}

bool statisticsSeparateStorageAndCancellation()
{
    using ketupaview::ui::NavigationPerfStage;
    constexpr qint64 Ms = 1'000'000;
    ketupaview::ui::MediaStatistics statistics;
    const qint64 jpeg = ketupaview::ui::imageFormatTraceCode(QStringLiteral("JPEG"));
    // A reduced decode of a stored ZIP member.
    statistics.addEvent(event(NavigationPerfStage::ZipMemberCompression, 0));
    statistics.addEvent(event(NavigationPerfStage::ArchiveMemberRead, 0, 120 * Ms));
    statistics.addEvent(event(NavigationPerfStage::StorageRead, 10 * 1024 * 1024, 100 * Ms));
    statistics.addEvent(event(NavigationPerfStage::StorageReadSource, 1));
    statistics.addEvent(event(NavigationPerfStage::ImageFormat, jpeg));
    statistics.addEvent(event(NavigationPerfStage::ImageDecodedWidth, 1375));
    statistics.addEvent(event(NavigationPerfStage::ImageDecodedHeight, 1375));
    statistics.addEvent(event(NavigationPerfStage::ImageSourceWidth, 5500));
    statistics.addEvent(event(NavigationPerfStage::ImageSourceHeight, 5500));
    statistics.addEvent(event(NavigationPerfStage::ImageDecode, 0, 300 * Ms));
    // A cancelled decode on another thread: known type and size, no pixels.
    statistics.addEvent(event(NavigationPerfStage::ImageFormat, jpeg, 0, true, 8));
    statistics.addEvent(event(NavigationPerfStage::ImageSourceWidth, 5500, 0, true, 8));
    statistics.addEvent(event(NavigationPerfStage::ImageSourceHeight, 5500, 0, true, 8));
    statistics.addEvent(event(NavigationPerfStage::ImageDecodeCancelled, 0, 0, true, 8));
    statistics.addEvent(event(NavigationPerfStage::PrefetchDecode, 0, 50 * Ms, false, 8));

    bool ok = true;
    const QJsonArray decoded = statistics.decodedImagesJson();
    ok &= check(decoded.size() == 1, "both decodes share the JPEG 16–32 MP row");
    const QJsonObject row = decoded.at(0).toObject();
    ok &= check(row.value(QStringLiteral("size_class")).toString() ==
                        QStringLiteral("16_to_32_mp") &&
                    row.value(QStringLiteral("count")).toInt() == 2 &&
                    row.value(QStringLiteral("cancelled")).toInt() == 1 &&
                    row.value(QStringLiteral("failed")).toInt() == 0 &&
                    row.value(QStringLiteral("reduced")).toInt() == 1,
                "a cancelled decode is counted as cancelled under its real type and size");
    const double excludingRead = row.value(QStringLiteral("decode_excluding_read"))
                                     .toObject()
                                     .value(QStringLiteral("mean_ms"))
                                     .toDouble();
    ok &= check(std::abs(excludingRead - 180.0) < 1.0,
                "decode time without the member read is reported");
    const QJsonArray storage = statistics.storageReadsJson();
    const QJsonObject read = storage.isEmpty() ? QJsonObject() : storage.at(0).toObject();
    ok &= check(storage.size() == 1 &&
                    read.value(QStringLiteral("source")).toString() == QStringLiteral("zip") &&
                    read.value(QStringLiteral("compression")).toString() ==
                        QStringLiteral("stored") &&
                    std::abs(read.value(QStringLiteral("storage_mib_per_s")).toDouble() -
                             100.0) < 0.5 &&
                    std::abs(read.value(QStringLiteral("member_read_beyond_storage_mean_ms"))
                                 .toDouble() -
                             20.0) < 0.5,
                "storage reads report throughput and what the member read added");
    return ok;
}

bool loadingPreferencesPersist(const QTemporaryDir &directory)
{
    bool ok = true;
    const QString path = directory.filePath(QStringLiteral("settings.ini"));
    {
        QSettings settings(path, QSettings::IniFormat);
        auto preferences = ketupaview::ViewerPreferences::defaults();
        ok &= check(preferences.reducedDecoding == ReducedDecoding::AllFormats &&
                        preferences.prefetchPagesAhead == ketupaview::DefaultPrefetchPagesAhead &&
                        preferences.keepOnlyNearbyPages && preferences.releaseMemoryWhenMinimized,
                    "loading preferences have their defaults");
        preferences.reducedDecoding = ReducedDecoding::FastFormats;
        preferences.prefetchPagesAhead = 9;
        preferences.prefetchThreads = 3;
        preferences.prefetchMemoryPercent = 30;
        preferences.pageTurnSettleMilliseconds = 0;
        preferences.keepOnlyNearbyPages = false;
        preferences.releaseMemoryWhenMinimized = false;
        preferences.save(settings);
    }
    {
        QSettings settings(path, QSettings::IniFormat);
        const auto loaded = ketupaview::ViewerPreferences::load(settings);
        ok &= check(loaded.reducedDecoding == ReducedDecoding::FastFormats &&
                        loaded.prefetchPagesAhead == 9 && loaded.prefetchThreads == 3 &&
                        loaded.prefetchMemoryPercent == 30 &&
                        loaded.pageTurnSettleMilliseconds == 0 && !loaded.keepOnlyNearbyPages &&
                        !loaded.releaseMemoryWhenMinimized,
                    "loading preferences survive a restart");
        settings.setValue(QStringLiteral("image/prefetchThreads"), 99);
        settings.setValue(QStringLiteral("image/prefetchMemoryPercent"), 1);
        settings.setValue(QStringLiteral("image/reducedDecoding"), 7);
        const auto clamped = ketupaview::ViewerPreferences::load(settings);
        ok &= check(clamped.prefetchThreads == ketupaview::MaximumPrefetchThreads &&
                        clamped.prefetchMemoryPercent ==
                            ketupaview::MinimumPrefetchMemoryPercent &&
                        clamped.reducedDecoding == ReducedDecoding::AllFormats,
                    "out-of-range loading preferences are clamped or ignored");
    }
    auto preferences = ketupaview::ViewerPreferences::defaults();
    ImageProcessingPage page(preferences);
    auto *mode = page.findChild<QComboBox *>(QStringLiteral("reducedDecoding"));
    auto *ahead = page.findChild<QSpinBox *>(QStringLiteral("prefetchPagesAhead"));
    auto *threads = page.findChild<QSpinBox *>(QStringLiteral("prefetchThreads"));
    auto *nearby = page.findChild<QCheckBox *>(QStringLiteral("keepOnlyNearbyPages"));
    auto *minimized = page.findChild<QCheckBox *>(QStringLiteral("releaseMemoryWhenMinimized"));
    ok &= check(mode != nullptr && ahead != nullptr && threads != nullptr && nearby != nullptr &&
                    minimized != nullptr,
                "the Image Processing page has the loading controls");
    if (mode != nullptr && ahead != nullptr && threads != nullptr && nearby != nullptr &&
        minimized != nullptr) {
        ok &= check(nearby->isChecked() && minimized->isChecked(),
                    "the memory release options start checked");
        nearby->setChecked(false);
        minimized->setChecked(false);
        mode->setCurrentIndex(mode->findData(static_cast<int>(ReducedDecoding::Off)));
        ahead->setValue(0);
        ok &= check(!threads->isEnabled(), "thread and memory controls follow prefetch off");
        page.applyTo(preferences);
        ok &= check(preferences.reducedDecoding == ReducedDecoding::Off &&
                        preferences.prefetchPagesAhead == 0 && !preferences.keepOnlyNearbyPages &&
                        !preferences.releaseMemoryWhenMinimized,
                    "the page applies the loading controls");
    }
    return ok;
}

} // namespace

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QTemporaryDir temporary;
    if (!temporary.isValid()) {
        return 2;
    }
    bool ok = reducedSizeRule();
    ok &= decoderReducesForDisplay(temporary);
    ok &= trackerAsksOnce();
    ok &= canvasShowsFullSizeAndAsksForPixels();
    ok &= prefetchWindowFollowsSizeAndDirection();
    ok &= statisticsSeparateStorageAndCancellation();
    ok &= loadingPreferencesPersist(temporary);
    return ok ? 0 : 1;
}
