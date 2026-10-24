#include "image/image_loading_controller.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QImage>
#include <QSemaphore>
#include <QTemporaryDir>
#include <QThread>

#include <atomic>
#include <functional>
#include <iostream>
#include <memory>
#include <utility>

namespace {

bool check(bool condition, const char *description)
{
    if (!condition) {
        std::cerr << "FAIL: " << description << '\n';
        return false;
    }
    std::cout << "PASS: " << description << '\n';
    return true;
}

bool writeMarker(const QString &path, const QByteArray &contents)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) &&
           file.write(contents) == contents.size();
}

bool waitUntil(const std::function<bool()> &predicate, int timeoutMs = 5000)
{
    QElapsedTimer timer;
    timer.start();
    while (!predicate() && timer.elapsed() < timeoutMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(1);
    }
    QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    return predicate();
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QTemporaryDir temporary;
    if (!temporary.isValid()) {
        return 2;
    }
    const QString sourceA = temporary.filePath(QStringLiteral("source-a.png"));
    const QString sourceB = temporary.filePath(QStringLiteral("source-b.png"));
    const QString sourceC = temporary.filePath(QStringLiteral("source-c.png"));
    if (!writeMarker(sourceA, QByteArray("a")) || !writeMarker(sourceB, QByteArray("b")) ||
        !writeMarker(sourceC, QByteArray("c"))) {
        return 2;
    }

    QSemaphore decodeAStarted;
    QSemaphore releaseA;
    QSemaphore decodeCStarted;
    QSemaphore releaseC;
    ketupaview::ui::ImageLoadingFileOperations operations;
    operations.decode = [&decodeAStarted, &releaseA, &decodeCStarted, &releaseC](
                            const ketupaview::ImageReference &source, bool,
                            std::int64_t) {
        const QString path = ketupaview::ui::fromUtf8Path(source.containerPath);
        if (path.endsWith(QStringLiteral("source-a.png"))) {
            decodeAStarted.release();
            releaseA.acquire();
        } else if (path.endsWith(QStringLiteral("source-c.png"))) {
            decodeCStarted.release();
            releaseC.acquire();
        }
        ketupaview::ui::ImageDecodeResult result;
        result.image = QImage(12, 9, QImage::Format_ARGB32);
        result.image.fill(path.endsWith(QStringLiteral("source-b.png")) ? Qt::blue : Qt::red);
        return result;
    };

    ketupaview::ui::ImageLoadingController loader(nullptr, std::move(operations));
    bool sourceACallbackCurrent = true;
    bool sourceBCallbackCurrent = false;
    bool sourceBDecoded = false;
    loader.requestImage({ketupaview::ui::toUtf8Path(sourceA), {}}, true, false,
                        [&sourceACallbackCurrent](const ketupaview::ImageReference &,
                                                  ketupaview::ui::ImageDecodeResult,
                                                  bool, bool current) {
                            sourceACallbackCurrent = current;
                        });
    bool ok = check(decodeAStarted.tryAcquire(1, 5000),
                    "first decode reached the deterministic worker gate");
    loader.requestImage({ketupaview::ui::toUtf8Path(sourceB), {}}, true, false,
                        [&sourceBCallbackCurrent, &sourceBDecoded](
                            const ketupaview::ImageReference &,
                            ketupaview::ui::ImageDecodeResult result, bool, bool current) {
                            sourceBCallbackCurrent = current;
                            sourceBDecoded = !result.image.isNull();
                        });
    ok &= check(waitUntil([&] { return sourceBDecoded; }),
                "new foreground image proceeds on an independent image worker");
    releaseA.release();
    ok &= check(loader.waitForPendingLoads(5000) && !sourceACallbackCurrent &&
                    sourceBCallbackCurrent,
                "superseded decode completion is delivered as stale and cannot replace the newer image");

    bool changedSourceWasRejected = false;
    loader.requestImage({ketupaview::ui::toUtf8Path(sourceC), {}}, true, false,
                        [&changedSourceWasRejected](const ketupaview::ImageReference &,
                                                     ketupaview::ui::ImageDecodeResult result,
                                                     bool, bool current) {
                            changedSourceWasRejected = current && result.image.isNull() &&
                                result.error.contains(QStringLiteral("changed while loading"));
                        });
    ok &= check(decodeCStarted.tryAcquire(1, 5000),
                "revision-change decode reached its deterministic gate");
    if (!writeMarker(sourceC, QByteArray("source c replaced with a different local revision"))) {
        return 2;
    }
    releaseC.release();
    ok &= check(loader.waitForPendingLoads(5000) && changedSourceWasRejected,
                "file replacement during decode is not committed under the old cache revision");

    QSemaphore prefetchStarted;
    QSemaphore releasePrefetch;
    ketupaview::ui::ImageLoadingFileOperations prefetchOperations;
    prefetchOperations.decode = [&prefetchStarted, &releasePrefetch, sourceB](
                                    const ketupaview::ImageReference &source, bool,
                                    std::int64_t) {
        if (ketupaview::ui::fromUtf8Path(source.containerPath) == sourceB) {
            prefetchStarted.release();
            releasePrefetch.acquire();
        }
        ketupaview::ui::ImageDecodeResult result;
        result.image = QImage(12, 9, QImage::Format_ARGB32);
        result.image.fill(Qt::green);
        return result;
    };
    ketupaview::ui::ImageLoadingController prefetchLoader(nullptr,
                                                        std::move(prefetchOperations));
    ketupaview::ImageSequence neighborSequence;
    const ketupaview::ImageReference pageA{ketupaview::ui::toUtf8Path(sourceA), {}, 1, 1};
    const ketupaview::ImageReference pageB{ketupaview::ui::toUtf8Path(sourceB), {}, 1, 1};
    neighborSequence.setPages({pageA, pageB}, pageA);
    prefetchLoader.prefetchNeighbors(neighborSequence, false);
    ok &= check(prefetchStarted.tryAcquire(1, 5000),
                "bounded neighbor prefetch reached its injected worker gate");
    bool foregroundReady = false;
    prefetchLoader.requestImage(
        pageA, false, false,
        [&foregroundReady](const ketupaview::ImageReference &,
                           ketupaview::ui::ImageDecodeResult result, bool, bool current) {
            foregroundReady = current && !result.image.isNull();
        });
    ok &= check(waitUntil([&] { return foregroundReady; }),
                "foreground decode proceeds independently of gated prefetch");
    releasePrefetch.release();
    ok &= check(prefetchLoader.waitForPendingLoads(5000) &&
                    prefetchLoader.cachedImage(pageB, false) == nullptr,
                "obsolete speculative result is discarded instead of polluting the image cache");

    QSemaphore slowAStarted;
    QSemaphore releaseSlowA;
    QSemaphore slowBStarted;
    QSemaphore releaseSlowB;
    auto sourceACalls = std::make_shared<std::atomic<int>>(0);
    ketupaview::ui::ImageLoadingFileOperations queueOperations;
    queueOperations.decode = [sourceACalls, &slowAStarted, &releaseSlowA,
                              &slowBStarted, &releaseSlowB](
                                 const ketupaview::ImageReference &source, bool,
                                 std::int64_t) {
        const QString path = ketupaview::ui::fromUtf8Path(source.containerPath);
        if (path.endsWith(QStringLiteral("source-a.png")) &&
            sourceACalls->fetch_add(1, std::memory_order_relaxed) == 0) {
            slowAStarted.release();
            releaseSlowA.acquire();
        } else if (path.endsWith(QStringLiteral("source-b.png"))) {
            slowBStarted.release();
            releaseSlowB.acquire();
        }
        ketupaview::ui::ImageDecodeResult result;
        result.image = QImage(12, 9, QImage::Format_ARGB32);
        result.image.fill(Qt::cyan);
        return result;
    };
    ketupaview::ui::ImageLoadingController queueLoader(nullptr, std::move(queueOperations));
    bool stalePendingWasRejected = false;
    bool latestQueuedWasDisplayed = false;
    bool slowAWasStale = false;
    bool slowBWasStale = false;
    queueLoader.requestImage(pageA, false, false,
                             [&slowAWasStale](const auto &, auto, bool, bool current) {
                                 slowAWasStale = !current;
                             });
    ok &= slowAStarted.tryAcquire(1, 5000);
    queueLoader.requestImage(pageB, false, false,
                             [&slowBWasStale](const auto &, auto, bool, bool current) {
                                 slowBWasStale = !current;
                             });
    ok &= slowBStarted.tryAcquire(1, 5000);
    queueLoader.requestImage({ketupaview::ui::toUtf8Path(sourceC), {}}, false, false,
                             [&stalePendingWasRejected](const auto &, auto, bool,
                                                        bool current) {
                                 stalePendingWasRejected = !current;
                             });
    queueLoader.requestImage(pageA, false, false,
                             [&latestQueuedWasDisplayed](const auto &,
                                                         ketupaview::ui::ImageDecodeResult result,
                                                         bool, bool current) {
                                 latestQueuedWasDisplayed = current && !result.image.isNull();
                             });
    releaseSlowA.release();
    ok &= check(waitUntil([&] { return latestQueuedWasDisplayed; }),
                "foreground image queue keeps the newest request behind two active decodes");
    releaseSlowB.release();
    ok &= check(queueLoader.waitForPendingLoads(5000) && stalePendingWasRejected &&
                    slowAWasStale && slowBWasStale,
                "superseded queued/active decodes are rejected and the queue remains bounded");
    return ok ? 0 : 1;
}
