// ForegroundImageLoader on its own, with an injected decode and archive
// revision: decode and cache, a verified cache hit, the bounded queue and
// cancelling. The end-to-end cases through ImageLoadingController live in
// image_loading_generation_tests.cpp.

#include "image/foreground_image_loader.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QImage>
#include <QSemaphore>
#include <QThread>

#include <atomic>
#include <functional>
#include <iostream>
#include <memory>
#include <vector>

using namespace ketupaview;
using namespace ketupaview::ui;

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

ImageReference page(const char *entry)
{
    ImageReference source;
    source.containerPath = "/fake/book.cbz";
    source.entryPath = entry;
    return source;
}

struct Delivery final {
    std::string entry;
    bool hasImage = false;
    bool current = false;
};

// Everything the loader uses, with a decode that may be held at a gate and
// an archive revision the test can change.
struct Fixture final {
    std::shared_ptr<std::atomic<std::int64_t>> revisionSize =
        std::make_shared<std::atomic<std::int64_t>>(100);
    std::shared_ptr<std::atomic<int>> decodes = std::make_shared<std::atomic<int>>(0);
    std::shared_ptr<std::atomic<bool>> gated = std::make_shared<std::atomic<bool>>(false);
    std::shared_ptr<QSemaphore> gate = std::make_shared<QSemaphore>(0);
    std::shared_ptr<QSemaphore> decodeStarted = std::make_shared<QSemaphore>(0);

    QObject context;
    CancellationFlag shutdown = makeCancellationFlag();
    DecodedImageCache cache;
    LoadingActivity activity;
    QThreadPool decodePool;
    QThreadPool revisionPool;
    ImagePrefetcher prefetcher{cache, revision(), decode()};
    SharperImageLoader sharper{&context, decodePool, cache, shutdown};
    std::vector<Delivery> deliveries;
    std::unique_ptr<ForegroundImageLoader> loader;

    explicit Fixture(int decodeThreads)
    {
        decodePool.setMaxThreadCount(decodeThreads);
        loader = std::make_unique<ForegroundImageLoader>(
            cache, prefetcher, sharper, activity, decodePool, revisionPool, shutdown,
            PageDecodeOperations{revision(), decode(), {}},
            [](const ImageReference &) { return false; });
    }

    ~Fixture()
    {
        shutdown->store(true);
        gate->release(100);
        decodePool.waitForDone();
        revisionPool.waitForDone();
    }

    std::function<CollectionRevision(const QString &, CollectionKind)> revision() const
    {
        return [size = revisionSize](const QString &, CollectionKind) {
            return CollectionRevision{size->load(), 1000, true, {}};
        };
    }

    ImagePrefetcher::Decode decode() const
    {
        return [decodes = decodes, gated = gated, gate = gate, started = decodeStarted](
                   const ImageReference &, bool, std::int64_t, const DisplayDecodeTarget &) {
            ++*decodes;
            started->release();
            if (gated->load()) {
                gate->acquire();
            }
            ImageDecodeResult result;
            result.image = QImage(4, 4, QImage::Format_RGB32);
            result.image.fill(Qt::red);
            return result;
        };
    }

    void request(const char *entry)
    {
        loader->request(page(entry), false, false,
                        [this](const ImageReference &source, ImageDecodeResult result, bool,
                               bool current) {
                            deliveries.push_back(
                                {source.entryPath, !result.image.isNull(), current});
                        },
                        0, archive::MaxImageEntryBytes, {});
    }

    [[nodiscard]] bool idle() const
    {
        return !loader->requestPending() && loader->pendingTaskCount() == 0;
    }
};

bool decodesAndCaches()
{
    Fixture fixture(2);
    fixture.request("1.jpg");
    bool ok = check(fixture.activity.kind() == LoadingActivityKind::Image,
                    "a decoding request is reported as an image wait");
    ok &= check(waitUntil([&] { return fixture.idle(); }), "the decode completes");
    ok &= check(fixture.deliveries.size() == 1 && fixture.deliveries[0].hasImage &&
                    fixture.deliveries[0].current,
                "the owner gets the decoded page as current");
    ok &= check(fixture.cache.object(DecodedImageCache::key(page("1.jpg"), false,
                                                            archive::MaxImageEntryBytes)) !=
                    nullptr,
                "the decoded page is cached");
    ok &= check(fixture.activity.kind() == LoadingActivityKind::None,
                "the image wait ends with the delivery");
    return ok;
}

bool verifiesCacheHits()
{
    Fixture fixture(2);
    fixture.request("1.jpg");
    bool ok = check(waitUntil([&] { return fixture.idle(); }), "the first decode completes");
    fixture.deliveries.clear();

    fixture.request("1.jpg");
    ok &= check(fixture.deliveries.size() == 1 && fixture.deliveries[0].current &&
                    fixture.deliveries[0].hasImage,
                "a cache hit is delivered at once");
    ok &= check(waitUntil([&] { return fixture.idle(); }), "the hit's verification completes");
    ok &= check(fixture.deliveries.size() == 1 && fixture.decodes->load() == 1,
                "an unchanged source is not loaded again");

    fixture.deliveries.clear();
    fixture.revisionSize->store(200);
    fixture.request("1.jpg");
    ok &= check(waitUntil([&] { return fixture.idle(); }), "the stale hit is loaded again");
    ok &= check(fixture.deliveries.size() == 2 && fixture.deliveries[1].current &&
                    fixture.deliveries[1].hasImage && fixture.decodes->load() == 2,
                "a changed source is decoded again and its owner hears back twice");
    return ok;
}

bool keepsOnlyTheNewestQueuedRequest()
{
    Fixture fixture(1);
    fixture.gated->store(true);
    fixture.request("1.jpg");
    bool ok = check(fixture.decodeStarted->tryAcquire(1, 5000), "the first decode runs");
    fixture.request("2.jpg"); // Queued behind the running decode.
    fixture.request("3.jpg"); // Supersedes the queued one.
    ok &= check(fixture.deliveries.size() == 1 && fixture.deliveries[0].entry == "2.jpg" &&
                    !fixture.deliveries[0].current,
                "the superseded queued request is reported as not current at once");
    fixture.gate->release(10);
    ok &= check(waitUntil([&] { return fixture.idle(); }), "the remaining decodes complete");
    ok &= check(fixture.deliveries.size() == 3 && fixture.deliveries[1].entry == "1.jpg" &&
                    !fixture.deliveries[1].current && fixture.deliveries[2].entry == "3.jpg" &&
                    fixture.deliveries[2].current && fixture.deliveries[2].hasImage,
                "the stale running decode reports not current, the newest page as current");
    ok &= check(fixture.decodes->load() == 2, "the superseded request is never decoded");
    return ok;
}

bool cancelsTheQueuedRequest()
{
    Fixture fixture(1);
    fixture.gated->store(true);
    fixture.request("1.jpg");
    bool ok = check(fixture.decodeStarted->tryAcquire(1, 5000), "the first decode runs");
    fixture.request("2.jpg");
    fixture.loader->cancelCurrent();
    ok &= check(fixture.deliveries.size() == 1 && fixture.deliveries[0].entry == "2.jpg" &&
                    !fixture.deliveries[0].current,
                "cancelling reports the queued request as not current");
    ok &= check(fixture.activity.kind() == LoadingActivityKind::None,
                "cancelling ends the image wait");
    fixture.gate->release(10);
    ok &= check(waitUntil([&] { return fixture.idle(); }), "the running decode drains");
    ok &= check(fixture.deliveries.size() == 2 && !fixture.deliveries[1].current,
                "the cancelled running decode reports not current");
    return ok;
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    bool ok = decodesAndCaches();
    ok &= verifiesCacheHits();
    ok &= keepsOnlyTheNewestQueuedRequest();
    ok &= cancelsTheQueuedRequest();
    return ok ? 0 : 1;
}
