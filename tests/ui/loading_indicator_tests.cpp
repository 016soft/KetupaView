#include "image/image_collection_state.h"
#include "image/image_loading_controller.h"
#include "image/loading_activity.h"
#include "navigation/image_page_sequence_controller.h"
#include "video/video_formats.h"
#include "overlays/loading_indicator.h"
#include "overlays/toast_notification.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QEvent>
#include <QObject>
#include <QEventLoop>
#include <QImage>
#include <QSemaphore>
#include <QTemporaryDir>
#include <QThread>
#include <QWidget>

#include <array>
#include <memory>
#include <functional>
#include <iostream>
#include <vector>

namespace {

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

void pumpEvents(int milliseconds, const std::function<void()> &sample = {})
{
    QElapsedTimer timer;
    timer.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
        if (sample) {
            sample();
        }
        QThread::msleep(1);
    } while (timer.elapsed() < milliseconds);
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

constexpr LoadingIndicatorTiming TestTiming{150, 300, 400};

// Time that only moves when the test says so: the indicator's delays are
// checked exactly, however loaded the machine is.
class ManualClock final : public LoadingIndicatorClock {
public:
    [[nodiscard]] qint64 nowMilliseconds() const override { return now_; }
    void start(Timer timer, int delayMilliseconds, Callback callback) override
    {
        pending_[static_cast<std::size_t>(timer)] = {now_ + delayMilliseconds,
                                                     std::move(callback)};
    }
    void stop(Timer timer) override { pending_[static_cast<std::size_t>(timer)] = {}; }

    // Moves time forward, running each timer that falls due on the way.
    void advance(qint64 milliseconds)
    {
        const qint64 target = now_ + milliseconds;
        for (;;) {
            Pending *next = nullptr;
            for (Pending &pending : pending_) {
                if (pending.callback && pending.due <= target &&
                    (next == nullptr || pending.due < next->due)) {
                    next = &pending;
                }
            }
            if (next == nullptr) {
                break;
            }
            now_ = next->due;
            const Callback callback = std::move(next->callback);
            *next = {};
            callback();
        }
        now_ = target;
    }

private:
    struct Pending final {
        qint64 due = -1;
        Callback callback;
    };
    qint64 now_ = 0;
    std::array<Pending, 3> pending_;
};

struct ClockedIndicator final {
    ClockedIndicator(QWidget *canvas, QWidget *stackBelow, LoadingIndicatorTiming timing)
    {
        auto manual = std::make_unique<ManualClock>();
        clock = manual.get();
        indicator = std::make_unique<LoadingIndicator>(canvas, stackBelow, timing,
                                                       std::move(manual));
    }
    ManualClock *clock = nullptr;
    std::unique_ptr<LoadingIndicator> indicator;
};

bool indicatorTimingTests()
{
    bool ok = true;
    QWidget canvas;
    canvas.resize(640, 420);
    canvas.show();

    {
        ClockedIndicator clocked(&canvas, nullptr, TestTiming);
        LoadingIndicator &indicator = *clocked.indicator;
        indicator.setBusy(QStringLiteral("Loading image…"));
        clocked.clock->advance(TestTiming.showDelayMilliseconds - 1);
        const bool hiddenBeforeDelay = indicator.isHidden();
        indicator.setIdle();
        clocked.clock->advance(1000);
        ok &= check(hiddenBeforeDelay && indicator.isHidden(),
                    "a busy period shorter than the delay never shows the indicator");
    }

    {
        ClockedIndicator clocked(&canvas, nullptr, TestTiming);
        LoadingIndicator &indicator = *clocked.indicator;
        indicator.setBusy(QStringLiteral("Loading image…"), QStringLiteral("page-07.png"));
        clocked.clock->advance(TestTiming.showDelayMilliseconds - 1);
        ok &= check(indicator.isHidden(), "the indicator stays hidden during the show delay");
        clocked.clock->advance(1);
        ok &= check(!indicator.isHidden(), "a long busy period shows the indicator after the delay");
        ok &= check(indicator.titleText() == QStringLiteral("Loading image…") &&
                        indicator.detailText().contains(QStringLiteral("page-07.png")),
                    "the indicator shows the activity title and the file name");
        const QRect geometry = indicator.geometry();
        ok &= check(geometry.right() >= canvas.width() - 40 && geometry.top() < 40,
                    "the indicator sits in the canvas's top-right corner like the toast");

        clocked.clock->advance(100);
        indicator.setIdle();
        ok &= check(!indicator.isHidden(),
                    "the indicator does not vanish before its minimum visible time");
        clocked.clock->advance(TestTiming.minimumVisibleMilliseconds - 100 - 1);
        const bool stillShown = !indicator.isHidden();
        clocked.clock->advance(1);
        ok &= check(stillShown && indicator.isHidden(),
                    "the indicator hides after its minimum visible time");

        indicator.setBusy(QStringLiteral("Loading image…"));
        clocked.clock->advance(TestTiming.showDelayMilliseconds);
        indicator.setIdle();
        indicator.setBusy(QStringLiteral("Loading image…"));
        clocked.clock->advance(1000);
        ok &= check(!indicator.isHidden(),
                    "becoming busy again while lingering keeps the indicator up");
    }

    {
        ClockedIndicator clocked(&canvas, nullptr, TestTiming);
        LoadingIndicator &indicator = *clocked.indicator;
        indicator.setBusy(QStringLiteral("Loading image…"));
        clocked.clock->advance(TestTiming.showDelayMilliseconds);
        ok &= check(!indicator.isHidden() &&
                        indicator.titleText() == QStringLiteral("Loading image…"),
                    "no elapsed time is shown at first");
        clocked.clock->advance(TestTiming.elapsedTimeAfterMilliseconds);
        ok &= check(indicator.titleText().startsWith(QStringLiteral("Loading image…")) &&
                        indicator.titleText() != QStringLiteral("Loading image…"),
                    "a long load also shows the elapsed seconds");
        indicator.setBusy(QStringLiteral("Opening collection…"));
        ok &= check(indicator.titleText().startsWith(QStringLiteral("Opening collection…")),
                    "a busy update while shown replaces the title");
    }

    {
        ToastNotification toast(&canvas);
        toast.setPreferences(true, 90);
        ClockedIndicator clocked(&canvas, &toast, TestTiming);
        LoadingIndicator &indicator = *clocked.indicator;
        toast.showToast(QStringLiteral("Opened folder: holiday"));
        indicator.setBusy(QStringLiteral("Loading image…"));
        clocked.clock->advance(TestTiming.showDelayMilliseconds);
        pumpEvents(20);
        ok &= check(!indicator.isHidden() &&
                        indicator.geometry().top() > toast.geometry().bottom(),
                    "the indicator stacks below a visible toast");
        const int stackedTop = indicator.geometry().top();
        toast.hide();
        pumpEvents(20);
        ok &= check(indicator.geometry().top() < stackedTop,
                    "the indicator moves up when the toast hides");
    }

    {
        // The real clock still drives the indicator.
        LoadingIndicator indicator(&canvas, nullptr, TestTiming);
        indicator.setBusy(QStringLiteral("Loading image…"));
        ok &= check(waitUntil([&] { return !indicator.isHidden(); }, 5000),
                    "with the real clock a long busy period shows the indicator");
        indicator.setIdle();
        ok &= check(waitUntil([&] { return indicator.isHidden(); }, 5000),
                    "with the real clock the indicator hides again when idle");
    }
    return ok;
}

ketupaview::ImageReference page(const QString &path)
{
    return ketupaview::ImageReference{ketupaview::ui::toUtf8Path(path), {}, 1, 1};
}

ketupaview::ui::ImageDecodeResult greenImage()
{
    ketupaview::ui::ImageDecodeResult result;
    result.image = QImage(8, 6, QImage::Format_ARGB32);
    result.image.fill(Qt::green);
    return result;
}

// A video read from an archive is reported as "Extracting video…".
bool videoExtractionActivity()
{
    if (!ketupaview::ui::videoPlaybackAvailable()) {
        return check(true, "video extraction activity skipped: build without video");
    }
    QSemaphore loadStarted;
    QSemaphore releaseLoad;
    ketupaview::ui::ImageLoadingFileOperations operations;
    operations.getRevision = [](const QString &, ketupaview::CollectionKind, const QStringList &) {
        return ketupaview::ui::CollectionRevision{};
    };
    operations.loadVideo = [&](const ketupaview::ImageReference &, std::int64_t) {
        loadStarted.release();
        releaseLoad.acquire();
        return greenImage();
    };
    ketupaview::ui::ImageLoadingController loader(nullptr, std::move(operations));
    loader.setPageFormats(ketupaview::ui::pageFormatsFor(true));
    bool delivered = false;
    loader.requestImage({"/books/videos.cbz", "clip.mp4"}, false, false,
                        [&delivered](const ketupaview::ImageReference &,
                                     ketupaview::ui::ImageDecodeResult, bool, bool current) {
                            delivered = current;
                        });
    bool ok = check(loadStarted.tryAcquire(1, 5000) &&
                        loader.loadingActivity().kind() == LoadingActivityKind::VideoExtraction,
                    "an archive video member shows the video extraction wait");
    releaseLoad.release();
    ok &= check(loader.waitForPendingLoads(5000) && delivered &&
                    loader.loadingActivity().kind() == LoadingActivityKind::None,
                "the wait ends when the video member is ready");
    return ok;
}

bool activityTests(const QTemporaryDir &temporary)
{
    bool ok = true;
    const QString pathA = temporary.filePath(QStringLiteral("a.png"));
    const QString pathB = temporary.filePath(QStringLiteral("b.png"));

    QSemaphore decodeStarted;
    QSemaphore releaseDecode;
    ketupaview::ui::ImageLoadingFileOperations operations;
    operations.getRevision = [](const QString &, ketupaview::CollectionKind, const QStringList &) {
        return ketupaview::ui::CollectionRevision{};
    };
    operations.decode = [&](const ketupaview::ImageReference &, bool, std::int64_t) {
        decodeStarted.release();
        releaseDecode.acquire();
        return greenImage();
    };
    ketupaview::ui::ImageLoadingController loader(nullptr, std::move(operations));
    std::vector<LoadingActivityKind> published;
    loader.loadingActivity().setChangedCallback(
        [&published](LoadingActivityKind kind) { published.push_back(kind); });

    bool delivered = false;
    LoadingActivityKind kindDuringDelivery = LoadingActivityKind::Image;
    loader.requestImage(page(pathA), false, false,
                        [&](const ketupaview::ImageReference &,
                            ketupaview::ui::ImageDecodeResult, bool, bool current) {
                            delivered = current;
                            kindDuringDelivery = loader.loadingActivity().kind();
                        });
    ok &= check(loader.loadingActivity().kind() == LoadingActivityKind::Image,
                "a foreground image request is reported as an image wait");
    ok &= check(published == std::vector<LoadingActivityKind>{LoadingActivityKind::Image},
                "the observer hears about the image wait once");
    ok &= check(decodeStarted.tryAcquire(1, 5000), "precondition: decode worker started");
    releaseDecode.release();
    ok &= check(waitUntil([&] { return delivered; }) &&
                    loader.loadingActivity().kind() == LoadingActivityKind::None,
                "delivering the current image ends the wait");
    ok &= check(published.size() == 2 && published.back() == LoadingActivityKind::None,
                "the observer hears that the wait ended");
    // The callback may block on a modal dialog (archive password prompt); the
    // app then waits for the user, not for loading.
    ok &= check(kindDuringDelivery == LoadingActivityKind::None,
                "the wait has ended while the delivery callback runs");

    loader.requestImage(page(pathB), false, false,
                        [](const ketupaview::ImageReference &, ketupaview::ui::ImageDecodeResult,
                           bool, bool) {});
    ok &= check(decodeStarted.tryAcquire(1, 5000), "precondition: second decode started");
    loader.cancelCurrentImageRequest();
    ok &= check(loader.loadingActivity().kind() == LoadingActivityKind::None,
                "a cancelled request stops counting even while its worker still runs");
    releaseDecode.release();
    ok &= check(loader.waitForPendingLoads(5000), "cancelled worker drains");

    loader.setCollectionNavigationBusy(true);
    ok &= check(loader.loadingActivity().kind() == LoadingActivityKind::Collection,
                "collection navigation is reported as a collection wait");
    loader.requestImage(page(pathA), false, false,
                        [](const ketupaview::ImageReference &, ketupaview::ui::ImageDecodeResult,
                           bool, bool) {});
    ok &= check(loader.loadingActivity().kind() == LoadingActivityKind::Collection,
                "a collection wait takes precedence over its image request");
    loader.setCollectionNavigationBusy(false);
    ok &= check(loader.loadingActivity().kind() == LoadingActivityKind::Image,
                "the image wait remains after collection navigation finishes");
    ok &= check(decodeStarted.tryAcquire(1, 5000), "precondition: third decode started");
    releaseDecode.release();
    ok &= check(waitUntil([&] {
                    return loader.loadingActivity().kind() == LoadingActivityKind::None;
                }),
                "the image wait ends when its image is delivered");
    ok &= check(loader.waitForPendingLoads(5000), "image loads drain");

    // Speculative neighbour decodes are not something the user waits for.
    ketupaview::ImageSequence sequence;
    sequence.setPages({page(pathA), page(pathB)}, page(pathA));
    loader.prefetchNeighbors(sequence, false);
    ok &= check(decodeStarted.tryAcquire(1, 5000), "precondition: prefetch decode started");
    ok &= check(loader.loadingActivity().kind() == LoadingActivityKind::None,
                "prefetching alone is not reported as a wait");
    releaseDecode.release();
    ok &= check(loader.waitForPendingLoads(5000), "prefetch drains");
    return ok;
}

bool pageListTests(const QTemporaryDir &temporary)
{
    bool ok = true;
    const QString pathA = temporary.filePath(QStringLiteral("a.png"));
    const QString pathB = temporary.filePath(QStringLiteral("b.png"));

    QSemaphore listingStarted;
    QSemaphore releaseListing;
    // waitUntil re-evaluates its predicate, so latch the acquired permit.
    const auto listingHasStarted = [&listingStarted, started = false]() mutable {
        started = started || listingStarted.tryAcquire();
        return started;
    };
    ketupaview::ui::ImageLoadingFileOperations operations;
    operations.getRevision = [](const QString &, ketupaview::CollectionKind, const QStringList &) {
        return ketupaview::ui::CollectionRevision{};
    };
    operations.listFolder = [&](const QString &, const QStringList &) {
        listingStarted.release();
        releaseListing.acquire();
        return std::vector<ketupaview::ImageReference>{page(pathA), page(pathB)};
    };
    ketupaview::ui::ImageLoadingController loader(nullptr, std::move(operations));
    ketupaview::ui::ImageCollectionState collectionState;
    std::vector<ketupaview::ImageReference> requested;
    ketupaview::ui::ImagePageSequenceController pages(
        &loader, &collectionState,
        [&requested](const ketupaview::ImageReference &source, bool,
                     ketupaview::ui::NavigationOperationId) { requested.push_back(source); },
        [](const QString &, int) {});

    pages.setCurrentSource(page(pathA), 0);
    // The revision callback that queues the listing runs on this thread.
    ok &= check(waitUntil(listingHasStarted), "precondition: folder listing started");
    ok &= check(loader.loadingActivity().kind() == LoadingActivityKind::None,
                "a background page listing alone is not a wait");
    pages.navigatePage(true, ketupaview::NavigationBoundary::Stop);
    ok &= check(loader.loadingActivity().kind() == LoadingActivityKind::PageList,
                "a page step queued behind the listing is reported as a page-list wait");
    releaseListing.release();
    ok &= check(waitUntil([&] { return !requested.empty(); }) &&
                    loader.loadingActivity().kind() != LoadingActivityKind::PageList,
                "the page-list wait ends when the queued step is replayed");

    pages.setCurrentSource(page(pathB), 0);
    const auto secondListingHasStarted = [&listingStarted, started = false]() mutable {
        started = started || listingStarted.tryAcquire();
        return started;
    };
    ok &= check(waitUntil(secondListingHasStarted), "precondition: second listing started");
    pages.navigatePage(false, ketupaview::NavigationBoundary::Stop);
    pages.cancelPendingListing();
    ok &= check(loader.loadingActivity().kind() == LoadingActivityKind::None,
                "cancelling the listing ends the page-list wait");
    releaseListing.release();
    ok &= check(loader.waitForPendingLoads(5000), "page listings drain");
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
    bool ok = indicatorTimingTests();
    ok &= activityTests(temporary);
    ok &= videoExtractionActivity();
    ok &= pageListTests(temporary);
    return ok ? 0 : 1;
}
