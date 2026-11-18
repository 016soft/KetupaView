// Fast navigation through large images: work for images the user has already
// moved past must stop, and work that is still wanted must not be repeated.
#include "image/cancelled_decode_log_filter.h"
#include "image/image_decoder.h"
#include "image/image_loading_controller.h"
#include "image/loading_activity.h"

#include <ketupaview/core/cancellation.h>

#include <QElapsedTimer>
#include <QFile>
#include <QEventLoop>
#include <QGuiApplication>
#include <QHash>
#include <QImage>
#include <QMutex>
#include <QMutexLocker>
#include <QPainter>
#include <QRandomGenerator>
#include <QSet>
#include <QTemporaryDir>
#include <QThread>

#include <atomic>
#include <chrono>
#include <functional>
#include <iostream>
#include <thread>
#include <utility>

namespace {

using ketupaview::ImageReference;
using ketupaview::ui::ImageDecodeResult;
using ketupaview::ui::ImageLoadingController;
using ketupaview::ui::LoadingActivityKind;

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

void pumpEvents(int milliseconds)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < milliseconds) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
        QThread::msleep(1);
    }
}

ImageReference page(const QString &name)
{
    return ImageReference{ketupaview::ui::toUtf8Path(name), {}, 1, 1};
}

// A fake decoder whose calls block until released, so tests control which
// decodes are running. A blocked call returns early, with no image, when the
// cooperative cancellation of its thread is requested.
class GatedDecoder final {
public:
    ImageDecodeResult decode(const ImageReference &source)
    {
        const QString name = ketupaview::ui::fromUtf8Path(source.containerPath);
        bool failThisCall = false;
        {
            QMutexLocker locker(&mutex_);
            ++calls_[name];
            failThisCall = failFirstCall_.remove(name);
        }
        QElapsedTimer waited;
        waited.start();
        while (!released_.load() && waited.elapsed() < 5000) {
            if (ketupaview::cancellationRequested()) {
                QMutexLocker locker(&mutex_);
                cancelled_.insert(name);
                return {};
            }
            QThread::msleep(1);
        }
        ImageDecodeResult result;
        if (!failThisCall) {
            result.image = QImage(8, 6, QImage::Format_RGB32);
            result.image.fill(Qt::green);
        }
        return result;
    }

    ketupaview::ui::ImageLoadingFileOperations operations()
    {
        ketupaview::ui::ImageLoadingFileOperations operations;
        operations.getRevision = [](const QString &, ketupaview::CollectionKind, const QStringList &) {
            return ketupaview::ui::CollectionRevision{};
        };
        operations.decode = [this](const ImageReference &source, bool, std::int64_t) {
            return decode(source);
        };
        return operations;
    }

    int calls(const QString &name)
    {
        QMutexLocker locker(&mutex_);
        return calls_.value(name);
    }
    bool cancelled(const QString &name)
    {
        QMutexLocker locker(&mutex_);
        return cancelled_.contains(name);
    }
    void failFirstCall(const QString &name)
    {
        QMutexLocker locker(&mutex_);
        failFirstCall_.insert(name);
    }
    void releaseAll() { released_.store(true); }

private:
    QMutex mutex_;
    QHash<QString, int> calls_;
    QSet<QString> cancelled_;
    QSet<QString> failFirstCall_;
    std::atomic<bool> released_{false};
};

struct Delivery final {
    bool delivered = false;
    bool current = false;
    bool hasImage = false;

    ImageLoadingController::ImageReadyCallback callback()
    {
        return [this](const ImageReference &, ImageDecodeResult result, bool, bool isCurrent) {
            delivered = true;
            current = isCurrent;
            hasImage = !result.image.isNull();
        };
    }
};

ketupaview::ImageSequence sequenceOf(std::initializer_list<QString> names, const QString &current)
{
    std::vector<ImageReference> pages;
    for (const QString &name : names) {
        pages.push_back(page(name));
    }
    ketupaview::ImageSequence sequence;
    sequence.setPages(pages, page(current));
    return sequence;
}

bool requestAdoptsRunningPrefetch()
{
    GatedDecoder decoder;
    ImageLoadingController loader(nullptr, decoder.operations());
    loader.prefetchNeighbors(sequenceOf({QStringLiteral("a"), QStringLiteral("b")},
                                        QStringLiteral("a")),
                             false);
    bool ok = check(waitUntil([&] { return decoder.calls(QStringLiteral("b")) == 1; }),
                    "precondition: the next page is being prefetched");
    Delivery delivery;
    loader.requestImage(page(QStringLiteral("b")), false, false, delivery.callback());
    pumpEvents(100);
    ok &= check(decoder.calls(QStringLiteral("b")) == 1,
                "navigating to a page being prefetched does not decode it a second time");
    ok &= check(!decoder.cancelled(QStringLiteral("b")),
                "the prefetch the user navigated to is not cancelled");
    ok &= check(loader.currentImageRequestPending() &&
                    loader.loadingActivity().kind() == LoadingActivityKind::Image,
                "the adopted prefetch counts as the current image request");
    decoder.releaseAll();
    ok &= check(waitUntil([&] { return delivery.delivered; }) && delivery.current &&
                    delivery.hasImage && decoder.calls(QStringLiteral("b")) == 1,
                "the prefetched image is delivered to the navigation request");
    ok &= check(!loader.currentImageRequestPending() &&
                    loader.loadingActivity().kind() == LoadingActivityKind::None,
                "delivering the adopted prefetch ends the wait");
    ok &= check(loader.waitForPendingLoads(5000), "adoption loads drain");
    return ok;
}

bool failedAdoptedPrefetchFallsBack()
{
    GatedDecoder decoder;
    decoder.failFirstCall(QStringLiteral("b"));
    ImageLoadingController loader(nullptr, decoder.operations());
    loader.prefetchNeighbors(sequenceOf({QStringLiteral("a"), QStringLiteral("b")},
                                        QStringLiteral("a")),
                             false);
    bool ok = check(waitUntil([&] { return decoder.calls(QStringLiteral("b")) == 1; }),
                    "precondition: the next page is being prefetched");
    Delivery delivery;
    loader.requestImage(page(QStringLiteral("b")), false, false, delivery.callback());
    decoder.releaseAll();
    ok &= check(waitUntil([&] { return delivery.delivered; }) && delivery.current &&
                    delivery.hasImage,
                "an adopted prefetch without an image falls back to a foreground decode");
    ok &= check(loader.waitForPendingLoads(5000), "fallback loads drain");
    return ok;
}

bool supersededWorkIsCancelled()
{
    bool ok = true;
    {
        GatedDecoder decoder;
        ImageLoadingController loader(nullptr, decoder.operations());
        Delivery first;
        loader.requestImage(page(QStringLiteral("a")), false, false, first.callback());
        ok &= check(waitUntil([&] { return decoder.calls(QStringLiteral("a")) == 1; }),
                    "precondition: the first foreground decode is running");
        Delivery second;
        loader.requestImage(page(QStringLiteral("b")), false, false, second.callback());
        ok &= check(waitUntil([&] { return decoder.cancelled(QStringLiteral("a")); }, 2000),
                    "a running decode the user navigated past is cancelled");
        ok &= check(waitUntil([&] { return first.delivered; }, 2000) && !first.current,
                    "the cancelled request is reported as no longer current");
        decoder.releaseAll();
        ok &= check(waitUntil([&] { return second.delivered; }) && second.current &&
                        second.hasImage,
                    "the newest request still completes");
        ok &= check(loader.waitForPendingLoads(5000), "superseded loads drain");
    }
    {
        GatedDecoder decoder;
        ImageLoadingController loader(nullptr, decoder.operations());
        Delivery request;
        loader.requestImage(page(QStringLiteral("a")), false, false, request.callback());
        ok &= check(waitUntil([&] { return decoder.calls(QStringLiteral("a")) == 1; }),
                    "precondition: a foreground decode is running");
        loader.cancelCurrentImageRequest();
        ok &= check(waitUntil([&] { return decoder.cancelled(QStringLiteral("a")); }, 2000),
                    "cancelling the current request stops its running decode");
        ok &= check(loader.waitForPendingLoads(5000), "cancelled loads drain");
    }
    {
        GatedDecoder decoder;
        ImageLoadingController loader(nullptr, decoder.operations());
        // From b, the previous (a) and next (c) pages are prefetched.
        loader.prefetchNeighbors(sequenceOf({QStringLiteral("a"), QStringLiteral("b"),
                                             QStringLiteral("c")},
                                            QStringLiteral("b")),
                                 false);
        ok &= check(waitUntil([&] { return decoder.calls(QStringLiteral("a")) == 1; }),
                    "precondition: the previous page is being prefetched");
        Delivery delivery;
        loader.requestImage(page(QStringLiteral("c")), false, false, delivery.callback());
        // c is in the prefetch window, so the window's jobs keep running until
        // it moves, as the source session does right after a page request.
        loader.prefetchNeighbors(sequenceOf({QStringLiteral("a"), QStringLiteral("b"),
                                             QStringLiteral("c")},
                                            QStringLiteral("c")),
                                 false);
        ok &= check(waitUntil([&] { return decoder.cancelled(QStringLiteral("a")); }, 2000),
                    "a prefetch that left the window is cancelled");
        decoder.releaseAll();
        ok &= check(waitUntil([&] { return delivery.delivered; }) && delivery.current &&
                        delivery.hasImage && decoder.calls(QStringLiteral("c")) == 1,
                    "the prefetch of the requested page is delivered, decoded once");
        ok &= check(loader.waitForPendingLoads(5000), "prefetch loads drain");
    }
    {
        GatedDecoder decoder;
        ImageLoadingController loader(nullptr, decoder.operations());
        loader.prefetchNeighbors(sequenceOf({QStringLiteral("a"), QStringLiteral("b")},
                                            QStringLiteral("a")),
                                 false);
        ok &= check(waitUntil([&] { return decoder.calls(QStringLiteral("b")) == 1; }),
                    "precondition: the next page is being prefetched");
        Delivery adopted;
        loader.requestImage(page(QStringLiteral("b")), false, false, adopted.callback());
        Delivery newer;
        loader.requestImage(page(QStringLiteral("c")), false, false, newer.callback());
        ok &= check(waitUntil([&] { return decoder.cancelled(QStringLiteral("b")); }, 2000),
                    "an adopted prefetch the user moved past is cancelled");
        ok &= check(waitUntil([&] { return adopted.delivered; }, 2000) && !adopted.current,
                    "the moved-past adopted request is reported as no longer current");
        decoder.releaseAll();
        ok &= check(waitUntil([&] { return newer.delivered; }) && newer.current,
                    "the newest request completes after an adopted one is superseded");
        ok &= check(loader.waitForPendingLoads(5000), "adopted loads drain");
    }
    return ok;
}

bool nestedCancellationScopes()
{
    const ketupaview::CancellationFlag shutdown = ketupaview::makeCancellationFlag();
    const ketupaview::CancellationFlag request = ketupaview::makeCancellationFlag();
    const ketupaview::CancellationScope outer(shutdown);
    const ketupaview::CancellationScope inner(request);
    bool ok = check(!ketupaview::cancellationRequested(),
                    "nested scopes are not cancelled until one of them is");
    shutdown->store(true);
    ok &= check(ketupaview::cancellationRequested(),
                "cancelling an enclosing scope (shutdown) also cancels nested work");
    return ok;
}

// Large and detailed enough that a full decode takes far longer than the
// moment the cancellation below arrives.
QString writeLargeJpeg(const QTemporaryDir &directory)
{
    QImage image(6000, 4000, QImage::Format_RGB32);
    image.fill(Qt::darkGray);
    QPainter painter(&image);
    QRandomGenerator random(1234);
    for (int line = 0; line < 4000; ++line) {
        painter.setPen(QPen(QColor::fromRgb(random.generate()), 1 + random.bounded(5)));
        painter.drawLine(random.bounded(6000), random.bounded(4000), random.bounded(6000),
                         random.bounded(4000));
    }
    painter.end();
    const QString path = directory.filePath(QStringLiteral("large.jpg"));
    return image.save(path, "JPEG", 92) ? path : QString();
}

// Warnings from Qt's JPEG plugin, captured behind the cancelled-decode filter.
QMutex jpegWarningsMutex;
int jpegWarnings = 0;

void captureJpegWarnings(QtMsgType type, const QMessageLogContext &context, const QString &)
{
    if (type == QtWarningMsg && context.category != nullptr &&
        qstrcmp(context.category, "qt.gui.imageio.jpeg") == 0) {
        QMutexLocker locker(&jpegWarningsMutex);
        ++jpegWarnings;
    }
}

int takeJpegWarnings()
{
    QMutexLocker locker(&jpegWarningsMutex);
    return std::exchange(jpegWarnings, 0);
}

bool decoderStopsWhenCancelled(const QTemporaryDir &directory)
{
    const QString path = writeLargeJpeg(directory);
    bool ok = check(!path.isEmpty(), "precondition: large JPEG fixture written");
    const ImageReference source{ketupaview::ui::toUtf8Path(path), {}, -1, -1};

    QElapsedTimer fullTimer;
    fullTimer.start();
    const ImageDecodeResult full = [&] {
        const ketupaview::CancellationScope scope(ketupaview::makeCancellationFlag());
        return ketupaview::ui::decodeImage(source, false, 0);
    }();
    const qint64 fullMs = fullTimer.elapsed();
    ok &= check(!full.image.isNull() && full.image == QImage(path),
                "a decode that is not cancelled produces the same pixels as before");

    const ketupaview::CancellationFlag flag = ketupaview::makeCancellationFlag();
    std::thread canceller([flag] {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        flag->store(true);
    });
    QElapsedTimer cancelledTimer;
    cancelledTimer.start();
    const ImageDecodeResult cancelled = [&] {
        const ketupaview::CancellationScope scope(flag);
        return ketupaview::ui::decodeImage(source, false, 0);
    }();
    const qint64 cancelledMs = cancelledTimer.elapsed();
    canceller.join();
    std::cout << "INFO: full decode " << fullMs << " ms, cancelled decode " << cancelledMs
              << " ms\n";
    ok &= check(cancelled.image.isNull() && !cancelled.error.isEmpty(),
                "a decode cancelled while reading returns an error, never a partial image");
    ok &= check(fullMs >= 40 && cancelledMs * 2 < fullMs,
                "cancellation stops a large JPEG decode early");
    ok &= check(takeJpegWarnings() == 0,
                "a cancelled decode does not log a corrupt-JPEG warning");

    // A genuinely truncated file must still be reported.
    QFile complete(path);
    const QString truncatedPath = directory.filePath(QStringLiteral("truncated.jpg"));
    QFile truncated(truncatedPath);
    ok &= check(complete.open(QIODevice::ReadOnly) && truncated.open(QIODevice::WriteOnly) &&
                    truncated.write(complete.read(complete.size() / 2)) > 0,
                "precondition: truncated JPEG fixture written");
    truncated.close();
    const ImageReference truncatedSource{ketupaview::ui::toUtf8Path(truncatedPath), {}, -1, -1};
    {
        const ketupaview::CancellationScope scope(ketupaview::makeCancellationFlag());
        (void)ketupaview::ui::decodeImage(truncatedSource, false, 0);
    }
    ok &= check(takeJpegWarnings() > 0,
                "a truncated JPEG that was not cancelled still logs its warning");
    return ok;
}

} // namespace

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    qInstallMessageHandler(captureJpegWarnings);
    ketupaview::ui::installCancelledDecodeLogFilter();
    QTemporaryDir temporary;
    if (!temporary.isValid()) {
        return 2;
    }
    bool ok = requestAdoptsRunningPrefetch();
    ok &= failedAdoptedPrefetchFallsBack();
    ok &= supersededWorkIsCancelled();
    ok &= nestedCancellationScopes();
    ok &= decoderStopsWhenCancelled(temporary);
    return ok ? 0 : 1;
}
