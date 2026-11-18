#include "image/image_loading_controller.h"

#include <ketupaview/core/cancellation.h>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QImage>
#include <QMutex>
#include <QMutexLocker>
#include <QProcess>
#include <QSemaphore>
#include <QTemporaryDir>
#include <QThread>
#include <QThreadPool>

#include <atomic>
#include <functional>
#include <iostream>
#include <memory>
#include <new>
#include <stdexcept>
#include <utility>
#include <cstdlib>
#include <thread>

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

// Child process for the shutdown test: a folder listing blocks for 30 s, as
// a read on an unreachable share would. The process must still end soon
// after the loader's shutdown deadline, the way main() ends KetupaView.
int blockedShutdownProbe()
{
    ketupaview::ui::ImageLoadingFileOperations operations;
    operations.listFolder = [](const QString &, const QStringList &) {
        QThread::sleep(30);
        return std::vector<ketupaview::ImageReference>{};
    };
    auto *loader = new ketupaview::ui::ImageLoadingController(nullptr, std::move(operations));
    loader->requestFolderListing(QStringLiteral("/unreachable"),
                                 [](ketupaview::ui::FolderListingResult) {});
    QThread::msleep(100); // Let the listing start and block.
    if (!loader->shutdown(500)) {
        std::_Exit(0); // What main() does when background I/O does not stop.
    }
    delete loader;
    return 3; // The blocked listing was expected to outlive the deadline.
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (app.arguments().contains(QStringLiteral("--blocked-shutdown-probe"))) {
        return blockedShutdownProbe();
    }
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

    // A newer request served from the decoded-image cache supersedes a queued
    // foreground request. The queued request's owner must still be told that
    // it is no longer current; dropping its callback leaves the owner (and its
    // trace operation) waiting forever.
    {
        QSemaphore busyStarted;
        QSemaphore releaseBusy;
        ketupaview::ui::ImageLoadingFileOperations busyOperations;
        busyOperations.decode = [&busyStarted, &releaseBusy](
                                    const ketupaview::ImageReference &, bool, std::int64_t) {
            busyStarted.release();
            releaseBusy.acquire();
            ketupaview::ui::ImageDecodeResult result;
            result.image = QImage(3, 3, QImage::Format_ARGB32);
            result.image.fill(Qt::gray);
            return result;
        };
        ketupaview::ui::ImageLoadingController busyLoader(nullptr, std::move(busyOperations));
        const ketupaview::ImageReference pageC{ketupaview::ui::toUtf8Path(sourceC), {}};
        QImage cachedC(5, 5, QImage::Format_ARGB32);
        cachedC.fill(Qt::yellow);
        busyLoader.cacheImage(pageC, cachedC);
        const auto ignore = [](const auto &, auto, bool, bool) {};
        busyLoader.requestImage(pageA, false, false, ignore);
        busyLoader.requestImage(pageB, false, false, ignore);
        // Both requests occupy a foreground slot until their completions run on
        // this (not yet spinning) event loop. Requesting B makes A stale, so A's
        // worker may skip its decode; B's decode is the one that must start.
        ok &= check(busyStarted.tryAcquire(1, 5000) && busyLoader.currentImageRequestPending(),
                    "both foreground request slots are occupied");
        int queuedCallbacks = 0;
        bool queuedWasCurrent = true;
        busyLoader.requestImage(pageA, false, false,
                                [&](const auto &, auto, bool, bool current) {
                                    ++queuedCallbacks;
                                    queuedWasCurrent = current;
                                });
        bool cachedDisplayed = false;
        busyLoader.requestImage(pageC, false, false,
                                [&](const auto &, ketupaview::ui::ImageDecodeResult result,
                                    bool, bool current) {
                                    cachedDisplayed = current && !result.image.isNull();
                                });
        ok &= check(cachedDisplayed && queuedCallbacks == 1 && !queuedWasCurrent,
                    "a cache hit reports the superseded queued request as not current");
        releaseBusy.release(2);
        ok &= check(busyLoader.waitForPendingLoads(5000) && queuedCallbacks == 1,
                    "a superseded queued request is reported exactly once");
    }

    // Cancelling reports the queued request through its owner's callback,
    // which may throw (for example std::bad_alloc while building a message).
    // The exception must reach the caller instead of hitting a noexcept
    // boundary, which would terminate the application.
    {
        ketupaview::ui::ImageLoadingController cancellingLoader;
        ok &= check(!noexcept(cancellingLoader.cancelCurrentImageRequest()),
                    "cancelling the current request may propagate callback exceptions");
    }

    // Closing the viewer destroys the controller, whose thread pools wait for
    // their running tasks. A long listing (a network folder, a huge archive)
    // must be cancelled so the process can exit instead of lingering.
    {
        QSemaphore listingStarted;
        ketupaview::ui::ImageLoadingFileOperations slowOperations;
        slowOperations.listFolder = [&listingStarted](const QString &, const QStringList &) {
            listingStarted.release();
            QElapsedTimer slow;
            slow.start();
            while (!ketupaview::cancellationRequested() && slow.elapsed() < 3000) {
                QThread::msleep(5);
            }
            return std::vector<ketupaview::ImageReference>{};
        };
        QElapsedTimer shutdown;
        {
            ketupaview::ui::ImageLoadingController slowLoader(nullptr, std::move(slowOperations));
            slowLoader.requestFolderListing(QStringLiteral("/slow"),
                                            [](ketupaview::ui::FolderListingResult) {});
            ok &= check(listingStarted.tryAcquire(1, 5000), "the slow folder listing started");
            shutdown.start();
        }
        ok &= check(shutdown.elapsed() < 1000,
                    "destroying the loader cancels a running listing instead of waiting for it");
    }

    // A worker that throws (for example std::bad_alloc from an oversized
    // archive member) must surface as an error result. Rethrowing it from the
    // GUI-thread completion would escape through the event loop.
    ketupaview::ui::ImageLoadingFileOperations throwingOperations;
    throwingOperations.decode = [sourceB](const ketupaview::ImageReference &source, bool,
                                          std::int64_t) -> ketupaview::ui::ImageDecodeResult {
        if (ketupaview::ui::fromUtf8Path(source.containerPath) != sourceB) {
            throw std::bad_alloc();
        }
        ketupaview::ui::ImageDecodeResult result;
        result.image = QImage(4, 4, QImage::Format_ARGB32);
        result.image.fill(Qt::magenta);
        return result;
    };
    throwingOperations.listArchive = [](const QString &, const QStringList &)
        -> ketupaview::archive::ListingResult { throw std::runtime_error("listing failed"); };
    ketupaview::ui::ImageLoadingController throwingLoader(nullptr,
                                                          std::move(throwingOperations));
    bool throwingDecodeReported = false;
    bool recoveredAfterThrow = false;
    bool throwingListingReported = false;
    bool escaped = false;
    try {
        throwingLoader.requestImage(pageA, false, false,
                                    [&throwingDecodeReported](
                                        const auto &, ketupaview::ui::ImageDecodeResult result,
                                        bool, bool current) {
                                        throwingDecodeReported = current &&
                                            result.image.isNull() && !result.error.isEmpty();
                                    });
        waitUntil([&] { return throwingDecodeReported; });
        throwingLoader.requestImage(pageB, false, false,
                                    [&recoveredAfterThrow](
                                        const auto &, ketupaview::ui::ImageDecodeResult result,
                                        bool, bool current) {
                                        recoveredAfterThrow = current && !result.image.isNull();
                                    });
        waitUntil([&] { return recoveredAfterThrow; });
        throwingLoader.requestArchiveListing(
            sourceA,
            [&throwingListingReported](ketupaview::archive::ListingResult result) {
                throwingListingReported = result.images.empty() && !result.error.isEmpty();
            });
        waitUntil([&] { return throwingListingReported; });
    } catch (...) {
        escaped = true;
    }
    ok &= check(!escaped && throwingDecodeReported,
                "a throwing decode worker is reported as an error instead of escaping");
    ok &= check(!escaped && recoveredAfterThrow,
                "the image queue keeps working after a worker exception");
    ok &= check(!escaped && throwingListingReported,
                "a throwing archive listing worker is reported as an error");

    // ListingRequestQueue on its own: admission, merging, bounded eviction.
    {
        struct Request {
            QString path;
            std::vector<std::function<void(int)>> callbacks;
            ketupaview::ui::NavigationOperationId operationId = 0;
        };
        ketupaview::ui::ListingRequestQueue<Request> queue(1);
        const auto same = [](const Request &a, const Request &b) { return a.path == b.path; };
        int dropped = 0;
        const auto onDropped = [&dropped](Request &request) {
            dropped += static_cast<int>(request.callbacks.size());
        };
        const auto make = [](const QString &path) {
            Request request{path, {}, 0};
            request.callbacks.push_back([](int) {});
            return request;
        };
        const auto first = queue.submit(make(QStringLiteral("a")), same, onDropped);
        const auto merged1 = queue.submit(make(QStringLiteral("b")), same, onDropped);
        const auto merged2 = queue.submit(make(QStringLiteral("b")), same, onDropped);
        for (int index = 0; index < 8; ++index) {
            (void)queue.submit(make(QStringLiteral("c%1").arg(index)), same, onDropped);
        }
        const auto next = queue.finishOne();
        ok &= check(first && !merged1 && !merged2 && dropped == 2 && next &&
                        next->path == QStringLiteral("c0"),
                    "listing queue admits up to capacity, merges duplicates and evicts the oldest");
        queue.cancelQueued();
        ok &= check(!queue.finishOne(), "cancelled listing queue starts nothing further");
    }

    // DecodedImageCache keys separate orientation and archive limits, entries
    // record their source revision, and an image larger than the whole budget
    // is not retained (nor is an older image under its key).
    {
        ketupaview::ui::DecodedImageCache cache;
        const ketupaview::ImageReference page{"/pics/a.png", {}};
        const ketupaview::ui::CollectionRevision revision1{10, 1000, true};
        const QString key1 = ketupaview::ui::DecodedImageCache::key(page, false, 256);
        ok &= check(key1 != ketupaview::ui::DecodedImageCache::key(page, true, 256) &&
                        key1 != ketupaview::ui::DecodedImageCache::key(page, false, 512),
                    "decoded-image keys change with orientation and archive limit");
        cache.setMaximumCostKiB(16);
        QImage small(16, 16, QImage::Format_ARGB32);
        small.fill(Qt::red);
        QImage large(256, 256, QImage::Format_ARGB32);
        large.fill(Qt::red);
        cache.insert(key1, small, revision1);
        cache.insert(QStringLiteral("large"), large, revision1);
        ok &= check(cache.object(key1) != nullptr && cache.object(key1)->revision == revision1 &&
                        cache.object(QStringLiteral("large")) == nullptr,
                    "decoded-image cache keeps images within budget and skips oversized ones");
        cache.insert(key1, large, revision1);
        ok &= check(cache.object(key1) == nullptr,
                    "an oversized replacement does not leave the older image cached");
    }

    // Debug builds report a loading-layer file operation on the GUI thread.
    {
        static std::atomic<int> violations{0};
        const auto previous = ketupaview::ui::setWorkerThreadViolationHandler(
            [](const char *) { violations.fetch_add(1); });
        ketupaview::ui::ImageLoadingFileOperations checkedOperations;
        checkedOperations.getRevision = [](const QString &, ketupaview::CollectionKind,
                                           const QStringList &) {
            return ketupaview::ui::CollectionRevision{};
        };
        checkedOperations = ketupaview::ui::withWorkerThreadChecks(std::move(checkedOperations));
        QThreadPool pool;
        pool.start([&checkedOperations] {
            (void)checkedOperations.getRevision({}, ketupaview::CollectionKind::Archive, {});
        });
        pool.waitForDone();
        const int afterWorkerCall = violations.load();
        (void)checkedOperations.getRevision({}, ketupaview::CollectionKind::Archive, {});
        (void)ketupaview::ui::setWorkerThreadViolationHandler(previous);
        if (ketupaview::ui::workerThreadChecksEnabled()) {
            ok &= check(afterWorkerCall == 0 && violations.load() == 1,
                        "debug builds report a file operation on the GUI thread, not on workers");
        } else {
            std::cout << "SKIP: worker-thread checks are compiled out of this build\n";
        }
    }

    // No source revision is taken on the GUI thread. A cached page is shown at
    // once; a worker then checks its revision, and a changed source is loaded
    // again and reported a second time.
    {
        std::atomic<int> guiRevisions{0};
        std::atomic<int> archiveRevision{1};
        std::atomic<int> decodes{0};
        ketupaview::ui::ImageLoadingFileOperations revisionOperations;
        revisionOperations.getRevision = [&](const QString &, ketupaview::CollectionKind,
                                             const QStringList &) {
            if (QThread::currentThread() == QCoreApplication::instance()->thread()) {
                guiRevisions.fetch_add(1);
            }
            return ketupaview::ui::CollectionRevision{100, archiveRevision.load(), true};
        };
        revisionOperations.decode = [&](const ketupaview::ImageReference &, bool, std::int64_t) {
            decodes.fetch_add(1);
            ketupaview::ui::ImageDecodeResult result;
            result.image = QImage(4, 4, QImage::Format_ARGB32);
            result.image.fill(Qt::blue);
            return result;
        };
        ketupaview::ui::ImageLoadingController revisionLoader(nullptr,
                                                              std::move(revisionOperations));
        const ketupaview::ImageReference member{"/books/a.cbz", "01.png"};
        const ketupaview::ImageReference neighbor{"/books/a.cbz", "02.png"};
        int delivered = 0;
        std::int64_t deliveredRevision = -1;
        const auto request = [&] {
            revisionLoader.requestImage(
                member, false, false,
                [&](const ketupaview::ImageReference &source, ketupaview::ui::ImageDecodeResult result,
                    bool, bool current) {
                    if (current && !result.image.isNull()) {
                        ++delivered;
                        deliveredRevision = source.sourceModifiedTimeMs;
                    }
                });
        };
        request();
        ok &= check(revisionLoader.waitForPendingLoads(5000) && delivered == 1 &&
                        decodes.load() == 1 && deliveredRevision == 1,
                    "a cache miss decodes once and reports the revision taken on the worker");
        request();
        const bool shownAtOnce = delivered == 2;
        ok &= check(shownAtOnce && revisionLoader.waitForPendingLoads(5000) && delivered == 2 &&
                        decodes.load() == 1,
                    "an unchanged cached page is shown at once and not decoded again");
        archiveRevision.store(2);
        request();
        const bool staleShownAtOnce = delivered == 3;
        ok &= check(staleShownAtOnce && revisionLoader.waitForPendingLoads(5000) &&
                        delivered == 4 && decodes.load() == 2 && deliveredRevision == 2,
                    "a cached page whose source changed is loaded again and reported again");
        ketupaview::ImageSequence sequence;
        sequence.setPages({member, neighbor}, member);
        revisionLoader.prefetchNeighbors(sequence, false);
        ok &= check(revisionLoader.waitForPendingLoads(5000) &&
                        revisionLoader.cachedImage(neighbor, false) != nullptr,
                    "neighbor prefetch still fills the cache");
        ok &= check(guiRevisions.load() == 0,
                    "requests, cache hits and prefetch take no source revision on the GUI thread");
    }

    // Positive prefetch: an idle neighbor is decoded into the shared cache.
    {
        ketupaview::ui::ImageLoadingFileOperations neighborOperations;
        neighborOperations.decode = [](const ketupaview::ImageReference &, bool, std::int64_t) {
            ketupaview::ui::ImageDecodeResult result;
            result.image = QImage(8, 8, QImage::Format_ARGB32);
            result.image.fill(Qt::yellow);
            return result;
        };
        ketupaview::ui::ImageLoadingController neighborLoader(nullptr,
                                                              std::move(neighborOperations));
        ketupaview::ImageSequence sequence;
        sequence.setPages({pageA, pageB}, pageA);
        neighborLoader.prefetchNeighbors(sequence, false);
        ok &= check(neighborLoader.waitForPendingLoads(5000) &&
                        neighborLoader.cachedImage(pageB, false) != nullptr &&
                        neighborLoader.cachedImage(pageA, false) == nullptr,
                    "neighbor prefetch fills the decoded cache for the next page only");
    }

    // Listing workers are capped at two per pool. Requests queued behind them
    // come from independent owners (page sequence, candidate probing, folder
    // open), so a newer request must never silently drop an older owner's
    // callback; same-listing requests share one listing.
    {
        QSemaphore listingsStarted;
        QSemaphore releaseListings;
        auto listedPaths = std::make_shared<QStringList>();
        auto listedMutex = std::make_shared<QMutex>();
        ketupaview::ui::ImageLoadingFileOperations listingOperations;
        listingOperations.getRevision = [](const QString &, ketupaview::CollectionKind, const QStringList &) {
            return ketupaview::ui::CollectionRevision{};
        };
        listingOperations.listArchive = [&listingsStarted, &releaseListings, listedPaths,
                                         listedMutex](const QString &path, const QStringList &) {
            {
                QMutexLocker locker(listedMutex.get());
                listedPaths->append(path);
            }
            if (path.startsWith(QStringLiteral("busy"))) {
                listingsStarted.release();
                releaseListings.acquire();
            }
            ketupaview::archive::ListingResult result;
            result.backendAvailable = true;
            result.images.push_back({path + QStringLiteral("/page.png")});
            return result;
        };
        listingOperations.listFolder = [&listingsStarted, &releaseListings](const QString &path, const QStringList &) {
            if (path.startsWith(QStringLiteral("busy"))) {
                listingsStarted.release();
                releaseListings.acquire();
            }
            return std::vector<ketupaview::ImageReference>{
                {ketupaview::ui::toUtf8Path(path + QStringLiteral("/page.png")), {}}};
        };
        ketupaview::ui::ImageLoadingController listingLoader(nullptr,
                                                             std::move(listingOperations));
        QStringList archiveResults;
        const auto archiveCallback = [&archiveResults](const QString &expected) {
            return [&archiveResults, expected](ketupaview::archive::ListingResult result) {
                if (result.error.isEmpty() && result.images.size() == 1 &&
                    result.images.front().path == expected + QStringLiteral("/page.png")) {
                    archiveResults.append(expected);
                }
            };
        };
        for (const QString &busy : {QStringLiteral("busy-1"), QStringLiteral("busy-2")}) {
            listingLoader.requestArchiveListing(busy,
                                                archiveCallback(busy));
        }
        ok &= check(listingsStarted.tryAcquire(2, 5000),
                    "both archive listing workers are occupied");
        listingLoader.requestArchiveListing(QStringLiteral("owner-a"),
                                            archiveCallback(QStringLiteral("owner-a")));
        listingLoader.requestArchiveListing(QStringLiteral("owner-b"),
                                            archiveCallback(QStringLiteral("owner-b")));
        listingLoader.requestArchiveListing(QStringLiteral("owner-b"),
                                            archiveCallback(QStringLiteral("owner-b")));
        releaseListings.release(2);
        ok &= check(waitUntil([&] { return archiveResults.size() == 5; }) &&
                        archiveResults.count(QStringLiteral("owner-a")) == 1 &&
                        archiveResults.count(QStringLiteral("owner-b")) == 2,
                    "queued archive listings from different owners all complete");
        {
            QMutexLocker locker(listedMutex.get());
            ok &= check(listedPaths->count(QStringLiteral("owner-b")) == 1,
                        "identical queued archive listings share one worker run");
        }

        QStringList folderResults;
        const auto folderCallback = [&folderResults](const QString &expected) {
            return [&folderResults, expected](ketupaview::ui::FolderListingResult result) {
                if (result.stable && result.pages.size() == 1) {
                    folderResults.append(expected);
                }
            };
        };
        for (const QString &busy : {QStringLiteral("busy-1"), QStringLiteral("busy-2")}) {
            listingLoader.requestFolderListing(busy, folderCallback(busy));
        }
        ok &= check(listingsStarted.tryAcquire(2, 5000),
                    "both folder listing workers are occupied");
        listingLoader.requestFolderListing(QStringLiteral("owner-a"),
                                           folderCallback(QStringLiteral("owner-a")));
        listingLoader.requestFolderListing(QStringLiteral("owner-b"),
                                           folderCallback(QStringLiteral("owner-b")));
        releaseListings.release(2);
        ok &= check(waitUntil([&] { return folderResults.size() == 4; }) &&
                        folderResults.contains(QStringLiteral("owner-a")) &&
                        folderResults.contains(QStringLiteral("owner-b")),
                    "queued folder listings from different owners all complete");
        ok &= check(listingLoader.waitForPendingLoads(5000),
                    "listing queues drain after independent owners complete");
    }

    // Shutdown: queued work is dropped, waiting is bounded by a deadline, and
    // a process whose reads are blocked still ends (APP-7).
    {
        QSemaphore revisionsStarted;
        QSemaphore releaseRevisions;
        std::atomic<int> revisionCalls{0};
        std::thread releaser;
        {
            ketupaview::ui::ImageLoadingFileOperations blockingOperations;
            blockingOperations.getRevision = [&](const QString &, ketupaview::CollectionKind,
                                                 const QStringList &) {
                revisionCalls.fetch_add(1);
                revisionsStarted.release();
                releaseRevisions.acquire();
                return ketupaview::ui::CollectionRevision{};
            };
            ketupaview::ui::ImageLoadingController blockedLoader(nullptr,
                                                                 std::move(blockingOperations));
            // The general pool runs three at once; the fourth waits in its queue.
            for (int index = 0; index < 4; ++index) {
                blockedLoader.requestCollectionRevision(
                    QStringLiteral("/blocked"), ketupaview::CollectionKind::Directory,
                    [](ketupaview::ui::CollectionRevision) {});
            }
            ok &= check(revisionsStarted.tryAcquire(3, 5000),
                        "three blocked revision reads are running");
            // Released while the destructor waits for the three running reads.
            releaser = std::thread([&releaseRevisions] {
                QThread::msleep(200);
                releaseRevisions.release(3);
            });
        }
        releaser.join();
        ok &= check(revisionCalls.load() == 3,
                    "destroying the loader drops queued work instead of running it");

        QSemaphore listingStarted;
        QSemaphore releaseListing;
        ketupaview::ui::ImageLoadingFileOperations slowListing;
        slowListing.listFolder = [&](const QString &, const QStringList &) {
            listingStarted.release();
            releaseListing.acquire();
            return std::vector<ketupaview::ImageReference>{};
        };
        ketupaview::ui::ImageLoadingController shutdownLoader(nullptr, std::move(slowListing));
        shutdownLoader.requestFolderListing(QStringLiteral("/slow"),
                                            [](ketupaview::ui::FolderListingResult) {});
        ok &= check(listingStarted.tryAcquire(1, 5000), "the blocked listing is running");
        QElapsedTimer shutdownTimer;
        shutdownTimer.start();
        const bool stopped = shutdownLoader.shutdown(200);
        const qint64 waited = shutdownTimer.elapsed();
        ok &= check(!stopped && waited >= 150 && waited < 2000,
                    "shutdown reports a blocked task when its deadline passes");
        releaseListing.release();
        ok &= check(shutdownLoader.shutdown(5000), "shutdown succeeds once the task returns");

        QProcess probe;
        QElapsedTimer probeTimer;
        probeTimer.start();
        probe.start(QCoreApplication::applicationFilePath(),
                    {QStringLiteral("--blocked-shutdown-probe")});
        const bool finished = probe.waitForFinished(15000);
        ok &= check(finished && probe.exitStatus() == QProcess::NormalExit &&
                        probe.exitCode() == 0 && probeTimer.elapsed() < 10000,
                    "a process with a read blocked for 30 s ends soon after the deadline");
        if (!finished) {
            probe.kill();
            probe.waitForFinished(5000);
        }
    }

    return ok ? 0 : 1;
}
