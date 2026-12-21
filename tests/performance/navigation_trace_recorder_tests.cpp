// NavigationTraceRecorder (operation bookkeeping of a trace session) and
// CanvasFirstPaintTrace (the image view's trace stages).
#include "image/canvas_first_paint_trace.h"
#include "performance/navigation_trace_recorder.h"

#include <QCoreApplication>

#include <iostream>
#include <memory>
#include <mutex>
#include <vector>

namespace {

using ketupaview::ui::NavigationPerfEvent;
using ketupaview::ui::NavigationPerformance;
using ketupaview::ui::NavigationPerfStage;
using ketupaview::ui::NavigationTraceRecord;
using ketupaview::ui::NavigationTraceRecorder;

bool check(bool condition, const char *description)
{
    if (!condition) {
        std::cerr << "FAIL: " << description << '\n';
        return false;
    }
    std::cout << "PASS: " << description << '\n';
    return true;
}

class MemorySink final : public ketupaview::ui::NavigationTraceSink {
public:
    void accept(NavigationTraceRecord record, bool) noexcept override
    {
        records.push_back(std::move(record));
    }
    void close(qint64) noexcept override { ++closes; }

    [[nodiscard]] std::vector<NavigationTraceRecord> ofType(NavigationTraceRecord::Type type) const
    {
        std::vector<NavigationTraceRecord> result;
        for (const NavigationTraceRecord &record : records) {
            if (record.type == type) {
                result.push_back(record);
            }
        }
        return result;
    }

    std::vector<NavigationTraceRecord> records;
    int closes = 0;
};

NavigationPerfEvent event(quint64 operationId, NavigationPerfStage stage, qint64 timestampNs,
                          qint64 amount = 0)
{
    NavigationPerfEvent result;
    result.operationId = operationId;
    result.stage = stage;
    result.timestampNs = timestampNs;
    result.amount = amount;
    return result;
}

bool recorderTracksOperations()
{
    auto sink = std::make_shared<MemorySink>();
    NavigationTraceRecorder recorder(QStringLiteral("session"), QStringLiteral("scenario"), 1000,
                                     sink);
    bool ok = true;
    recorder.recordSessionStart(QStringLiteral("manual"));
    ok &= check(sink->records.size() == 1 &&
                    sink->records.front().type == NavigationTraceRecord::Type::SessionStart &&
                    sink->records.front().scenario == QStringLiteral("scenario") &&
                    sink->records.front().kind == QStringLiteral("manual") &&
                    !sink->records.front().platform.isEmpty(),
                "session_start names the scenario, mode and platform");

    recorder.addCommand(7, QStringLiteral("next_page"), QStringLiteral("keyboard"), 2000);
    recorder.consume(event(7, NavigationPerfStage::ImageCacheHit, 2500));
    recorder.consume(event(7, NavigationPerfStage::CanvasImageSet, 3000));
    recorder.consume(event(7, NavigationPerfStage::FirstPaint, 5000));
    auto ends = sink->ofType(NavigationTraceRecord::Type::OperationEnd);
    ok &= check(ends.size() == 1 && ends.front().operationId == 7 &&
                    ends.front().outcome == QStringLiteral("success"),
                "the first paint completes an operation as success");
    if (!ends.empty()) {
        const NavigationTraceRecord &end = ends.front();
        ok &= check(end.direction == QStringLiteral("next"), "a next_page command goes forward");
        ok &= check(end.commandToImageSetNs == 1000 && end.commandToFirstPaintNs == 3000 &&
                        end.imageSetToFirstPaintNs == 2000,
                    "stage durations are measured from the command");
        ok &= check(end.imageCacheHit &&
                        end.inProcessCacheState == QStringLiteral("warm_hit_observed"),
                    "cache hits are reported");
    }

    recorder.finish(7, QStringLiteral("boundary"));
    ok &= check(sink->ofType(NavigationTraceRecord::Type::OperationEnd).size() == 1,
                "an operation ends once");

    recorder.addCommand(8, QStringLiteral("previous_page"), QStringLiteral("keyboard"), 6000);
    recorder.addCommand(0, QStringLiteral("ignored"), QStringLiteral("keyboard"), 6000);
    recorder.shutdown();
    ends = sink->ofType(NavigationTraceRecord::Type::OperationEnd);
    ok &= check(ends.size() == 2 && ends.back().operationId == 8 &&
                    ends.back().outcome == QStringLiteral("incomplete"),
                "shutdown ends open operations as incomplete");
    const auto sessionEnds = sink->ofType(NavigationTraceRecord::Type::SessionEnd);
    ok &= check(sessionEnds.size() == 1 && sessionEnds.front().incompleteOperations == 1 &&
                    sessionEnds.front().duplicateCompletions == 1,
                "session_end counts incomplete and duplicate completions");
    ok &= check(sink->closes == 1, "shutdown closes the sink");
    const std::size_t recordsAtShutdown = sink->records.size();
    recorder.addCommand(9, QStringLiteral("next_page"), QStringLiteral("keyboard"), 7000);
    recorder.shutdown();
    ok &= check(sink->records.size() == recordsAtShutdown && sink->closes == 1,
                "nothing is recorded after shutdown");
    return ok;
}

bool firstPaintIsRecordedOnce()
{
    std::vector<NavigationPerfEvent> events;
    std::mutex mutex;
    const quint64 subscription =
        NavigationPerformance::subscribeObserver([&](const NavigationPerfEvent &event) {
            std::lock_guard lock(mutex);
            events.push_back(event);
        });
    const auto count = [&](NavigationPerfStage stage) {
        std::lock_guard lock(mutex);
        int result = 0;
        for (const NavigationPerfEvent &event : events) {
            result += event.stage == stage ? 1 : 0;
        }
        return result;
    };
    bool ok = true;
    ketupaview::ui::CanvasFirstPaintTrace trace;
    trace.imageSet(0, 100, true);
    trace.painted(ketupaview::ui::CanvasFirstPaintTrace::paintStartedNs(), QSize(10, 10), 100);
    ok &= check(trace.pendingOperation() == 0 && count(NavigationPerfStage::FirstPaint) == 0,
                "an untraced image records no first paint");

    const quint64 operation = NavigationPerformance::beginOperation(false);
    trace.imageSet(operation, 100, true);
    ok &= check(trace.pendingOperation() == operation &&
                    count(NavigationPerfStage::CanvasImageSet) == 1,
                "a traced image is set and awaits its first paint");
    trace.painted(ketupaview::ui::CanvasFirstPaintTrace::paintStartedNs(), QSize(10, 10), 100);
    trace.painted(ketupaview::ui::CanvasFirstPaintTrace::paintStartedNs(), QSize(10, 10), 100);
    ok &= check(trace.pendingOperation() == 0 && count(NavigationPerfStage::FirstPaint) == 1 &&
                    count(NavigationPerfStage::CanvasViewportWidth) == 1,
                "only the first paint of an image is recorded");

    trace.imageSet(NavigationPerformance::beginOperation(false), 0, false);
    ok &= check(trace.pendingOperation() == 0, "a null image awaits no paint");
    NavigationPerformance::unsubscribeObserver(subscription);
    return ok;
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    bool ok = true;
    ok &= recorderTracksOperations();
    ok &= firstPaintIsRecordedOnce();
    return ok ? 0 : 1;
}
