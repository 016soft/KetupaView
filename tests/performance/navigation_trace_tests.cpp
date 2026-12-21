#include "image/image_loading_controller.h"
#include "performance/navigation_trace_session.h"
#include "performance/navigation_trace_writer.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QThread>

#include <algorithm>
#include <functional>
#include <iostream>
#include <thread>
#include <vector>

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

QJsonArray readJsonLines(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    QJsonArray records;
    while (!file.atEnd()) {
        const QByteArray line = file.readLine().trimmed();
        if (line.isEmpty()) {
            continue;
        }
        const QJsonDocument document = QJsonDocument::fromJson(line);
        if (!document.isObject()) {
            return {};
        }
        records.append(document.object());
    }
    return records;
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QTemporaryDir temporary;
    if (!temporary.isValid()) {
        return 2;
    }
    bool ok = true;
    ok &= check(!ketupaview::ui::isValidNavigationPerfScenario(QStringLiteral("bad label")) &&
                    !ketupaview::ui::isValidNavigationPerfScenario(QStringLiteral("x" ).repeated(49)) &&
                    ketupaview::ui::isValidNavigationPerfScenario(QStringLiteral("local_zip-cold_1")),
                "scenario labels enforce the documented ASCII allowlist and length");

    const QString disabledPath = temporary.filePath(QStringLiteral("disabled.jsonl"));
    ok &= check(ketupaview::ui::NavigationTraceSession::beginCommand(
                    QStringLiteral("next_collection"), QStringLiteral("keyboard")) == 0 &&
                    !QFileInfo::exists(disabledPath),
                "manual logging is opt-in and creates no file when disabled");

    const QString requestedOutput = qEnvironmentVariable("KETUPAVIEW_TRACE_TEST_OUTPUT");
    const QString tracePath = requestedOutput.isEmpty()
                                  ? temporary.filePath(QString::fromUtf8("trace-測試.jsonl"))
                                  : requestedOutput;
    if (QFileInfo::exists(tracePath)) {
        std::cerr << "Refusing to overwrite requested synthetic trace output\n";
        return 2;
    }
    int legacyObserverCalls = 0;
    ketupaview::ui::NavigationPerformance::setObserver(
        [&legacyObserverCalls](const ketupaview::ui::NavigationPerfEvent &) {
            ++legacyObserverCalls;
        });
    quint64 successOperation = 0;
    quint64 rarFormatOperation = 0;
    quint64 cbrFormatOperation = 0;
    quint64 ignoredOperation = 0;
    quint64 incompleteOperation = 0;
    {
        QString error;
        ketupaview::ui::NavigationTraceSession session(
            tracePath, QStringLiteral("local_fixture_cold"), &error);
        ok &= check(session.isActive() && error.isEmpty(),
                    "trace session opens a fresh non-ASCII local log path");
        if (!session.isActive()) {
            ketupaview::ui::NavigationPerformance::clearObserver();
            return 1;
        }
        successOperation = ketupaview::ui::NavigationTraceSession::beginCommand(
            QStringLiteral("next_collection"), QStringLiteral("keyboard"));
        ketupaview::ui::NavigationPerformance::duration(
            successOperation, ketupaview::ui::NavigationPerfStage::GuiSourceRevision,
            125'000'000, 1, true);
        ketupaview::ui::NavigationPerformance::instant(
            successOperation, ketupaview::ui::NavigationPerfStage::ImageCacheHit,
            4096, true);
        ketupaview::ui::NavigationPerformance::instant(
            successOperation, ketupaview::ui::NavigationPerfStage::CanvasImageSet,
            64, true);
        ketupaview::ui::NavigationPerformance::duration(
            successOperation, ketupaview::ui::NavigationPerfStage::FirstPaint,
            2'000'000, 0, true);
        ketupaview::ui::NavigationTraceSession::completeOperation(
            successOperation, ketupaview::ui::TraceOutcome::Success);

        rarFormatOperation = ketupaview::ui::NavigationTraceSession::beginCommand(
            QStringLiteral("open_source"), QStringLiteral("programmatic"));
        ketupaview::ui::NavigationPerformance::instant(
            rarFormatOperation, ketupaview::ui::NavigationPerfStage::CollectionFormat, 6);
        ketupaview::ui::NavigationTraceSession::completeOperation(
            rarFormatOperation, ketupaview::ui::TraceOutcome::Success);
        cbrFormatOperation = ketupaview::ui::NavigationTraceSession::beginCommand(
            QStringLiteral("open_source"), QStringLiteral("programmatic"));
        ketupaview::ui::NavigationPerformance::instant(
            cbrFormatOperation, ketupaview::ui::NavigationPerfStage::CollectionFormat, 7);
        ketupaview::ui::NavigationTraceSession::completeOperation(
            cbrFormatOperation, ketupaview::ui::TraceOutcome::Success);

        ignoredOperation = ketupaview::ui::NavigationTraceSession::beginCommand(
            QStringLiteral("next_collection"), QStringLiteral("context_menu"));
        ketupaview::ui::NavigationTraceSession::completeOperation(
            ignoredOperation, ketupaview::ui::TraceOutcome::IgnoredBusy);

        incompleteOperation = ketupaview::ui::NavigationTraceSession::beginCommand(
            QStringLiteral("next_page"), QStringLiteral("mouse"));
        ketupaview::ui::NavigationTraceSession::setRunContext(true, 0, 256 * 1024 * 1024,
                                                             4096, 2048);
        std::vector<std::thread> eventProducers;
        for (int producer = 0; producer < 4; ++producer) {
            eventProducers.emplace_back([successOperation, producer] {
                ketupaview::ui::NavigationPerformance::OperationScope scope(
                    successOperation, ketupaview::ui::NavigationPerfThread::Other);
                for (int event = 0; event < 100; ++event) {
                    ketupaview::ui::NavigationPerformance::instant(
                        successOperation,
                        ketupaview::ui::NavigationPerfStage::WorkerQueueWait,
                        producer * 100 + event);
                }
            });
        }
        for (std::thread &producer : eventProducers) {
            producer.join();
        }
        ok &= check(legacyObserverCalls > 0,
                    "persistent recorder subscription does not replace setObserver tests");
    }
    ketupaview::ui::NavigationPerformance::clearObserver();

    const QJsonArray records = readJsonLines(tracePath);
    int successEnds = 0;
    int ignoredEnds = 0;
    int incompleteEnds = 0;
    bool measuredGuiRevision = false;
    bool serializedRarFormat = false;
    bool serializedCbrFormat = false;
    bool sawSessionEnd = false;
    for (const QJsonValue &value : records) {
        const QJsonObject object = value.toObject();
        if (object.value(QStringLiteral("record")) == QStringLiteral("operation_end")) {
            const qint64 id = object.value(QStringLiteral("op")).toInteger();
            const QString outcome = object.value(QStringLiteral("outcome")).toString();
            if (id == static_cast<qint64>(successOperation) && outcome == QStringLiteral("success")) {
                ++successEnds;
                ok &= check(object.value(QStringLiteral("command_to_first_qt_paint_ns")).isDouble() &&
                                object.value(QStringLiteral("image_set_to_first_qt_paint_ns")).isDouble() &&
                                object.value(QStringLiteral("native_presentation")) ==
                                    QStringLiteral("unmeasured"),
                            "command-to-paint, image-set-to-paint, and presentation are distinguished");
                ok &= check(object.value(QStringLiteral("in_process_cache_state")) ==
                                QStringLiteral("warm_hit_observed"),
                            "operation records in-process cache warmth without claiming storage warmth");
            } else if (id == static_cast<qint64>(rarFormatOperation)) {
                serializedRarFormat =
                    object.value(QStringLiteral("collection_format")).toString() ==
                    QStringLiteral("rar");
            } else if (id == static_cast<qint64>(cbrFormatOperation)) {
                serializedCbrFormat =
                    object.value(QStringLiteral("collection_format")).toString() ==
                    QStringLiteral("cbr");
            } else if (id == static_cast<qint64>(ignoredOperation) &&
                       outcome == QStringLiteral("ignored_busy")) {
                ++ignoredEnds;
            } else if (id == static_cast<qint64>(incompleteOperation) &&
                       outcome == QStringLiteral("incomplete")) {
                ++incompleteEnds;
            }
        } else if (object.value(QStringLiteral("record")) == QStringLiteral("event")) {
            if (object.value(QStringLiteral("stage")) == QStringLiteral("gui_source_revision")) {
                measuredGuiRevision = object.value(QStringLiteral("duration_ns")).toInteger() ==
                                      125'000'000;
            }
        } else if (object.value(QStringLiteral("record")) == QStringLiteral("session_end")) {
            sawSessionEnd = true;
            ok &= check(object.value(QStringLiteral("incomplete_operations")).toInteger() == 1,
                        "session end reports an operation interrupted by shutdown");
            ok &= check(object.value(QStringLiteral("dropped_events")).toInteger() == 0,
                        "concurrent detail producers do not lose events below the queue bound");
        }
    }
    ok &= check(successEnds == 1 && ignoredEnds == 1 && incompleteEnds == 1 && sawSessionEnd,
                "success, ignored, incomplete, and session-end records are each emitted once");
    ok &= check(measuredGuiRevision,
                "simulated synchronous metadata latency is represented");
    ok &= check(serializedRarFormat && serializedCbrFormat,
                "RAR and CBR trace format IDs serialize to distinct stable names");

    QFile privacyCheck(tracePath);
    if (privacyCheck.open(QIODevice::ReadOnly)) {
        const QByteArray content = privacyCheck.readAll();
        ok &= check(!content.contains("trace-測試") && !content.contains("source-a.png") &&
                        !content.contains("member-secret"),
                    "JSONL excludes the selected output path and synthetic source/member names");
    } else {
        ok = false;
    }

    QFile original(tracePath);
    const qint64 originalSize = original.size();
    QString overwriteError;
    ketupaview::ui::NavigationTraceWriter overwrite(tracePath, &overwriteError);
    ok &= check(!overwrite.isOpen() && original.size() == originalSize &&
                    !overwriteError.isEmpty(),
                "writer refuses to overwrite an existing trace");
    QString missingParentError;
    ketupaview::ui::NavigationTraceWriter missingParent(
        temporary.filePath(QStringLiteral("missing-parent/out.jsonl")),
        &missingParentError);
    ok &= check(!missingParent.isOpen() && !missingParentError.isEmpty(),
                "writer reports an unavailable output directory without creating another destination");

    const QString pressurePath = temporary.filePath(QStringLiteral("pressure.jsonl"));
    {
        ketupaview::ui::NavigationTraceWriter writer(pressurePath);
        ok &= check(writer.isOpen(), "bounded writer opens a second fresh local test file");
        for (int index = 0; index < 20000; ++index) {
            ketupaview::ui::NavigationTraceRecord record;
            record.type = ketupaview::ui::NavigationTraceRecord::Type::Event;
            record.sessionId = QStringLiteral("test-session");
            record.operationId = 7;
            record.stage = ketupaview::ui::NavigationPerfStage::WorkerQueueWait;
            record.timestampNs = index;
            writer.accept(std::move(record), false);
        }
        ok &= check(writer.queueWatermark() <= 8192,
                    "trace queue memory remains within its fixed record bound");
        writer.close(5000);
    }

    ketupaview::ui::ImageLoadingFileOperations fakeOperations;
    fakeOperations.getRevision = [](const QString &, ketupaview::CollectionKind,
                                    const QStringList &) {
        QThread::msleep(125); // Inject bounded latency only in this synthetic fake operation.
        return ketupaview::ui::CollectionRevision{64, 1234, true};
    };
    fakeOperations.decode = [](const ketupaview::ImageReference &, bool, std::int64_t) {
        ketupaview::ui::ImageDecodeResult result;
        result.image = QImage(8, 6, QImage::Format_ARGB32);
        result.image.fill(Qt::green);
        return result;
    };
    const QString fakeArchivePath = temporary.filePath(QStringLiteral("generated-fake.zip"));
    QFile fakeArchive(fakeArchivePath);
    if (!fakeArchive.open(QIODevice::WriteOnly) ||
        fakeArchive.write("generated-local-fake-archive") < 0) {
        return 2;
    }
    fakeArchive.close();
    const QString fakeTracePath = temporary.filePath(QStringLiteral("fake-ops.jsonl"));
    {
        ketupaview::ui::NavigationTraceSession session(
            fakeTracePath, QStringLiteral("fake_latency"));
        ketupaview::ui::ImageLoadingController loader(nullptr, std::move(fakeOperations));
        const auto operationId = ketupaview::ui::NavigationTraceSession::beginCommand(
            QStringLiteral("next_page"), QStringLiteral("programmatic"));
        bool ready = false;
        loader.requestImage(
            {ketupaview::ui::toUtf8Path(fakeArchivePath),
             ketupaview::ui::toUtf8Path(QStringLiteral("private-member-name.png"))},
            false, false,
            [&ready, operationId](const ketupaview::ImageReference &,
                                  ketupaview::ui::ImageDecodeResult result, bool, bool current) {
                ready = current && !result.image.isNull();
                QThread::msleep(125); // A synthetic GUI stall for the event-loop gap probe.
                ketupaview::ui::NavigationPerformance::instant(
                    operationId, ketupaview::ui::NavigationPerfStage::CanvasImageSet);
                ketupaview::ui::NavigationPerformance::instant(
                    operationId, ketupaview::ui::NavigationPerfStage::FirstPaint);
            }, operationId);
        ok &= check(waitUntil([&] { return ready; }),
                    "fake archive operations complete through the real asynchronous image loader");
        (void)waitUntil([] { return false; }, 300); // Let the event-loop probe tick.
    }
    const QJsonArray fakeRecords = readJsonLines(fakeTracePath);
    bool guiRevisionRecorded = false;
    bool workerRevisionAtLeast100ms = false;
    bool workerQueueObserved = false;
    bool measuredEventLoopGap = false;
    for (const QJsonValue &value : fakeRecords) {
        const QJsonObject object = value.toObject();
        if (object.value(QStringLiteral("stage")) == QStringLiteral("gui_source_revision")) {
            guiRevisionRecorded = true;
        }
        if (object.value(QStringLiteral("record")) == QStringLiteral("event") &&
            object.value(QStringLiteral("stage")) == QStringLiteral("worker_source_revision") &&
            object.value(QStringLiteral("duration_ns")).toInteger() >= 100'000'000) {
            workerRevisionAtLeast100ms = true;
        }
        if (object.value(QStringLiteral("stage")) == QStringLiteral("worker_queue_wait")) {
            workerQueueObserved = true;
        }
        if (object.value(QStringLiteral("stage")) == QStringLiteral("gui_event_loop_gap")) {
            measuredEventLoopGap = true;
        }
    }
    ok &= check(workerRevisionAtLeast100ms && workerQueueObserved && measuredEventLoopGap,
                "fake revision wait, async queue, and event-loop lag are captured end-to-end");
    ok &= check(!guiRevisionRecorded,
                "the source revision is no longer taken on the GUI thread");
    QFile fakeLogPrivacy(fakeTracePath);
    if (fakeLogPrivacy.open(QIODevice::ReadOnly)) {
        const QByteArray content = fakeLogPrivacy.readAll();
        ok &= check(!content.contains("generated-fake.zip") &&
                        !content.contains("private-member-name.png") &&
                        !content.contains("generated-local-fake-archive"),
                    "fake archive log contains no fixture path, member name, or content");
    } else {
        ok = false;
    }

    // Outcome names are part of the trace file schema read by
    // tools/summarize_navigation_trace.py; pin every one.
    {
        using ketupaview::ui::TraceOutcome;
        using ketupaview::ui::traceOutcomeName;
        ok &= check(traceOutcomeName(TraceOutcome::Success) == QStringLiteral("success") &&
                        traceOutcomeName(TraceOutcome::Error) == QStringLiteral("error") &&
                        traceOutcomeName(TraceOutcome::Cancelled) == QStringLiteral("cancelled") &&
                        traceOutcomeName(TraceOutcome::CancelledStale) ==
                            QStringLiteral("cancelled_stale") &&
                        traceOutcomeName(TraceOutcome::ReplacedByNewer) ==
                            QStringLiteral("replaced_by_newer") &&
                        traceOutcomeName(TraceOutcome::Unavailable) ==
                            QStringLiteral("unavailable") &&
                        traceOutcomeName(TraceOutcome::IgnoredBusy) ==
                            QStringLiteral("ignored_busy") &&
                        traceOutcomeName(TraceOutcome::Boundary) == QStringLiteral("boundary") &&
                        traceOutcomeName(TraceOutcome::Unchanged) == QStringLiteral("unchanged") &&
                        traceOutcomeName(TraceOutcome::Coalesced) == QStringLiteral("coalesced") &&
                        traceOutcomeName(TraceOutcome::SkippedOrFailedCandidate) ==
                            QStringLiteral("skipped_or_failed_candidate"),
                    "trace outcome names keep the trace schema spelling");
    }
    return ok ? 0 : 1;
}
