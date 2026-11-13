#include "navigation_trace_session.h"

#include "navigation_trace_writer.h"

#include <QCoreApplication>
#include <QUuid>

#include <algorithm>
#include <atomic>
#include <deque>
#include <map>
#include <mutex>
#include <set>
#include <utility>

namespace ketupaview::ui {
namespace {


QString platformName()
{
#if defined(Q_OS_WIN)
    return QStringLiteral("windows");
#elif defined(Q_OS_LINUX)
    return QStringLiteral("linux");
#elif defined(Q_OS_MACOS)
    return QStringLiteral("macos");
#else
    return QStringLiteral("other");
#endif
}

QString scalingModeName(int mode)
{
    switch (mode) {
    case 0: return QStringLiteral("fast");
    case 1: return QStringLiteral("smooth");
    case 2: return QStringLiteral("high_quality");
    default: return QStringLiteral("unknown");
    }
}

QString reducedDecodingName(int mode)
{
    switch (mode) {
    case 0: return QStringLiteral("off");
    case 1: return QStringLiteral("fast_formats");
    case 2: return QStringLiteral("all_formats");
    default: return QStringLiteral("unknown");
    }
}

// The CollectionFormat event codes (see sourceFormatTraceCode and
// collectionFormatTraceCode).
QString collectionFormatName(qint64 code)
{
    switch (code) {
    case 0: return QStringLiteral("folder");
    case 1: return QStringLiteral("zip");
    case 2: return QStringLiteral("cbz");
    case 3: return QStringLiteral("7z");
    case 4: return QStringLiteral("image");
    case 6: return QStringLiteral("rar");
    case 7: return QStringLiteral("cbr");
    default: return QStringLiteral("other");
    }
}

} // namespace

struct NavigationTraceSession::Core final {
    struct Operation final {
        QString kind;
        QString input;
        qint64 receivedNs = 0;
        qint64 imageSetNs = -1;
        qint64 firstPaintNs = -1;
        QString direction;
        QString collectionFormat;
        bool imageCacheHit = false;
        bool listingCacheHit = false;
        bool imageCacheMiss = false;
        bool listingCacheMiss = false;
        qint64 archiveBytes = -1;
        QString containerFormat;
        qint64 imageFormat = -1;
        qint64 imageWidth = -1;
        qint64 imageHeight = -1;
    };

    explicit Core(QString session, QString scenarioValue, qint64 epochValue,
                  std::shared_ptr<NavigationTraceSink> traceSink)
        : sessionId(std::move(session))
        , scenario(std::move(scenarioValue))
        , epochNs(epochValue)
        , sink(std::move(traceSink))
    {
    }

    // The terminal operation_end record, for a completed operation or one
    // still open at shutdown.
    [[nodiscard]] NavigationTraceRecord operationEnd(NavigationOperationId operationId,
                                                     const Operation &operation,
                                                     const QString &outcome,
                                                     qint64 endNs) const
    {
        NavigationTraceRecord record;
        record.type = NavigationTraceRecord::Type::OperationEnd;
        record.operationId = operationId;
        record.timestampNs = relativeTime(endNs);
        record.sessionId = sessionId;
        record.kind = operation.kind;
        record.input = operation.input;
        record.outcome = outcome;
        record.direction = operation.direction;
        record.collectionFormat = operation.collectionFormat;
        record.operationAgeNs =
            std::max<qint64>(0, relativeTime(endNs) - operation.receivedNs);
        record.imageCacheHit = operation.imageCacheHit;
        record.listingCacheHit = operation.listingCacheHit;
        record.imageCacheMiss = operation.imageCacheMiss;
        record.listingCacheMiss = operation.listingCacheMiss;
        record.archiveBytes = operation.archiveBytes;
        record.containerFormat = operation.containerFormat;
        record.imageFormat = operation.imageFormat;
        record.imageWidth = operation.imageWidth;
        record.imageHeight = operation.imageHeight;
        const bool anyHit = operation.imageCacheHit || operation.listingCacheHit;
        const bool anyMiss = operation.imageCacheMiss || operation.listingCacheMiss;
        record.inProcessCacheState = anyHit && anyMiss
                                         ? QStringLiteral("mixed_hits_and_misses")
                                     : anyHit ? QStringLiteral("warm_hit_observed")
                                     : anyMiss ? QStringLiteral("cold_or_miss_observed")
                                               : QStringLiteral("not_observed");
        if (operation.imageSetNs >= operation.receivedNs) {
            record.commandToImageSetNs = operation.imageSetNs - operation.receivedNs;
        }
        if (operation.firstPaintNs >= operation.receivedNs) {
            record.commandToFirstPaintNs = operation.firstPaintNs - operation.receivedNs;
        }
        if (operation.firstPaintNs >= operation.imageSetNs && operation.imageSetNs >= 0) {
            record.imageSetToFirstPaintNs = operation.firstPaintNs - operation.imageSetNs;
        }
        return record;
    }

    [[nodiscard]] qint64 relativeTime(qint64 monotonicNs) const noexcept
    {
        return std::max<qint64>(0, monotonicNs - epochNs);
    }

    void consume(const NavigationPerfEvent &event) noexcept
    {
        try {
            bool shouldComplete = false;
            {
                // This lock only protects operation bookkeeping and a bounded
                // in-memory enqueue. It is never held across serialization or
                // file writes, so transient worker contention is not a reason
                // to discard diagnostic stages.
                std::lock_guard lock(mutex);
                if (closing || !sink) {
                    return;
                }
                const qint64 timestamp = relativeTime(event.timestampNs);
                NavigationTraceRecord record;
                record.type = NavigationTraceRecord::Type::Event;
                record.operationId = event.operationId;
                record.timestampNs = timestamp;
                record.stage = event.stage;
                record.thread = event.thread;
                record.threadIndex = event.threadIndex;
                record.durationNs = event.durationNs;
                record.amount = event.amount;
                record.flag = event.flag;
                record.sessionId = sessionId;
                if (event.operationId != 0) {
                    const auto operation = operations.find(event.operationId);
                    if (operation != operations.end()) {
                        if (event.stage == NavigationPerfStage::CollectionIntent) {
                            operation->second.direction = event.amount > 0
                                                              ? QStringLiteral("next")
                                                              : QStringLiteral("previous");
                        } else if (event.stage == NavigationPerfStage::CollectionFormat) {
                            operation->second.collectionFormat =
                                collectionFormatName(event.amount);
                        }
                        switch (event.stage) {
                        case NavigationPerfStage::ArchiveTotalBytes:
                            operation->second.archiveBytes =
                                std::max(operation->second.archiveBytes, event.amount);
                            break;
                        case NavigationPerfStage::DisplayedContainerFormat:
                            operation->second.containerFormat =
                                collectionFormatName(event.amount);
                            break;
                        case NavigationPerfStage::DisplayedImageFormat:
                            operation->second.imageFormat = event.amount;
                            break;
                        case NavigationPerfStage::ImagePixelWidth:
                            operation->second.imageWidth = event.amount;
                            break;
                        case NavigationPerfStage::ImagePixelHeight:
                            operation->second.imageHeight = event.amount;
                            break;
                        default:
                            break;
                        }
                        if (event.stage == NavigationPerfStage::ImageCacheHit) {
                            operation->second.imageCacheHit = true;
                        } else if (event.stage == NavigationPerfStage::ImageCacheMiss) {
                            operation->second.imageCacheMiss = true;
                        } else if (event.stage == NavigationPerfStage::ListingCacheHit) {
                            operation->second.listingCacheHit = true;
                        } else if (event.stage == NavigationPerfStage::ListingCacheMiss) {
                            operation->second.listingCacheMiss = true;
                        }
                        if (event.stage == NavigationPerfStage::CanvasImageSet &&
                            operation->second.imageSetNs < 0) {
                            operation->second.imageSetNs = timestamp;
                        } else if (event.stage == NavigationPerfStage::FirstPaint &&
                                   operation->second.firstPaintNs < 0) {
                            operation->second.firstPaintNs = timestamp;
                            shouldComplete = true;
                        }
                    }
                }
                sink->accept(std::move(record), false);
            }
            if (shouldComplete) {
                finish(event.operationId, QStringLiteral("success"));
            }
        } catch (...) {
            callbackFailures.fetch_add(1, std::memory_order_relaxed);
        }
    }

    void finish(NavigationOperationId operationId, const QString &outcome) noexcept
    {
        if (operationId == 0) {
            return;
        }
        try {
            std::lock_guard lock(mutex);
            if (closing || !sink) {
                return;
            }
            if (completed.contains(operationId)) {
                duplicateCompletions.fetch_add(1, std::memory_order_relaxed);
                if (outcome == traceOutcomeName(TraceOutcome::CancelledStale) && sink) {
                    NavigationTraceRecord late;
                    late.type = NavigationTraceRecord::Type::Event;
                    late.operationId = operationId;
                    late.timestampNs = relativeTime(NavigationPerformance::nowNs());
                    late.stage = NavigationPerfStage::LateStaleCallback;
                    late.thread = NavigationPerfThread::Gui;
                    late.outcome = outcome;
                    late.sessionId = sessionId;
                    sink->accept(std::move(late), false);
                }
                return;
            }
            const auto found = operations.find(operationId);
            if (found == operations.end()) {
                return;
            }
            completed.insert(operationId);
            completedOrder.push_back(operationId);
            if (completedOrder.size() > MaxRememberedCompletions) {
                completed.erase(completedOrder.front());
                completedOrder.pop_front();
            }
            const Operation operation = found->second;
            operations.erase(found);
            const qint64 endNs = NavigationPerformance::nowNs();
            NavigationTraceRecord marker;
            marker.type = NavigationTraceRecord::Type::Event;
            marker.operationId = operationId;
            marker.timestampNs = relativeTime(endNs);
            marker.stage = NavigationPerfStage::OperationCompleted;
            marker.thread = NavigationPerfThread::Gui;
            marker.sessionId = sessionId;
            marker.outcome = outcome;
            sink->accept(std::move(marker), true);

            sink->accept(operationEnd(operationId, operation, outcome, endNs), true);
            if (outcome == QStringLiteral("incomplete")) {
                incompleteOperations.fetch_add(1, std::memory_order_relaxed);
            }
        } catch (...) {
            callbackFailures.fetch_add(1, std::memory_order_relaxed);
        }
    }

    void addCommand(NavigationOperationId operationId, const QString &kindValue,
                    const QString &inputValue, qint64 receivedNs)
    {
        std::lock_guard lock(mutex);
        if (closing || !sink || operationId == 0) {
            return;
        }
        operations.emplace(operationId,
                           Operation{kindValue, inputValue, relativeTime(receivedNs), -1, -1});
        Operation &operation = operations.at(operationId);
        if (kindValue.startsWith(QStringLiteral("next")) ||
            kindValue == QStringLiteral("last_page")) {
            operation.direction = QStringLiteral("next");
        } else if (kindValue.startsWith(QStringLiteral("previous")) ||
                   kindValue == QStringLiteral("first_page")) {
            operation.direction = QStringLiteral("previous");
        }
        NavigationTraceRecord record;
        record.type = NavigationTraceRecord::Type::Event;
        record.operationId = operationId;
        record.timestampNs = relativeTime(receivedNs);
        record.stage = NavigationPerfStage::CommandReceived;
        record.thread = NavigationPerfThread::Gui;
        record.sessionId = sessionId;
        record.kind = kindValue;
        record.input = inputValue;
        sink->accept(std::move(record), true);
    }

    void setContext(const TraceRunContext &context)
    {
        std::lock_guard lock(mutex);
        if (closing || !sink) {
            return;
        }
        NavigationTraceRecord record;
        record.type = NavigationTraceRecord::Type::Context;
        record.timestampNs = relativeTime(NavigationPerformance::nowNs());
        record.sessionId = sessionId;
        record.autoOrientation = context.autoOrientation;
        record.scalingMode = scalingModeName(context.scalingMode);
        record.imageCacheEnabled = true;
        record.scaledImageCacheEnabled =
            qEnvironmentVariableIntValue("KETUPAVIEW_PERF_DISABLE_SCALED_IMAGE_CACHE") != 1;
        record.archiveEntryLimitBytes = context.archiveEntryLimitBytes;
        record.decodedCacheCostKiB = context.decodedCacheCostKiB;
        record.scaledCacheCostKiB = context.scaledCacheCostKiB;
        record.decodedCacheBudgetKiB = context.decodedCacheBudgetKiB;
        record.scaledCacheBudgetKiB = context.scaledCacheBudgetKiB;
        record.reducedDecoding = reducedDecodingName(context.reducedDecoding);
        record.prefetchPagesAhead = context.prefetchPagesAhead;
        record.prefetchThreads = context.prefetchThreads;
        record.prefetchMemoryPercent = context.prefetchMemoryPercent;
        sink->accept(std::move(record), true);
    }

    void shutdown() noexcept
    {
        std::unique_lock lock(mutex);
        if (closing) {
            return;
        }
        closing = true;
        if (!sink) {
            return;
        }
        for (const auto &[operationId, operation] : operations) {
            sink->accept(operationEnd(operationId, operation, QStringLiteral("incomplete"),
                                        NavigationPerformance::nowNs()),
                           true);
            incompleteOperations.fetch_add(1, std::memory_order_relaxed);
        }
        const qint64 incomplete = incompleteOperations.load(std::memory_order_relaxed);
        const qint64 duplicate = duplicateCompletions.load(std::memory_order_relaxed);
        const qint64 callbackErrors = callbackFailures.load(std::memory_order_relaxed);
        NavigationTraceRecord end;
        end.type = NavigationTraceRecord::Type::SessionEnd;
        end.timestampNs = relativeTime(NavigationPerformance::nowNs());
        end.sessionId = sessionId;
        end.droppedEvents = sink->droppedRecords();
        end.incompleteOperations = incomplete;
        end.duplicateCompletions = duplicate;
        end.queueWatermark = sink->queueWatermark();
        end.writerErrors = sink->writerErrors() + callbackErrors;
        sink->accept(std::move(end), true);
        operations.clear();
        const std::shared_ptr<NavigationTraceSink> toClose = sink;
        lock.unlock();
        toClose->close(2000);
    }

    QString sessionId;
    QString scenario;
    qint64 epochNs = 0;
    std::shared_ptr<NavigationTraceSink> sink;
    std::mutex mutex;
    std::map<NavigationOperationId, Operation> operations;
    std::set<NavigationOperationId> completed;
    std::deque<NavigationOperationId> completedOrder;
    std::atomic<qint64> incompleteOperations{0};
    std::atomic<qint64> duplicateCompletions{0};
    std::atomic<qint64> callbackFailures{0};
    bool closing = false;

    static constexpr std::size_t MaxRememberedCompletions = 4096;
};

namespace {

// The session that receives commands. Diagnostics can be switched on and off
// while the app runs, so the static entry points take a shared reference
// under a lock instead of reading a raw session pointer.
std::mutex activeCoreMutex;
std::shared_ptr<NavigationTraceSession::Core> activeCore;

std::shared_ptr<NavigationTraceSession::Core> currentCore()
{
    std::lock_guard lock(activeCoreMutex);
    return activeCore;
}

} // namespace

NavigationTraceSession::NavigationTraceSession(const QString &absolutePath,
                                               const QString &scenario,
                                               QString *errorMessage, QObject *parent)
    : QObject(parent)
{
    auto writer = std::make_shared<NavigationTraceWriter>(absolutePath, errorMessage);
    if (writer->isOpen()) {
        start(std::move(writer), scenario, QStringLiteral("manual"));
    }
}

NavigationTraceSession::NavigationTraceSession(std::shared_ptr<NavigationTraceSink> sink,
                                               const QString &scenario, const QString &mode,
                                               QObject *parent)
    : QObject(parent)
{
    if (sink) {
        start(std::move(sink), scenario, mode);
    }
}

void NavigationTraceSession::start(std::shared_ptr<NavigationTraceSink> sink,
                                   const QString &scenario, const QString &mode)
{
    {
        std::lock_guard lock(activeCoreMutex);
        if (activeCore) {
            // One recorder at a time: operation IDs and completions are
            // routed to a single session.
            return;
        }
        const qint64 epoch = NavigationPerformance::nowNs();
        const QString sessionId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        core_ = std::make_shared<Core>(sessionId, scenario, epoch, std::move(sink));
        NavigationTraceRecord start;
        start.type = NavigationTraceRecord::Type::SessionStart;
        start.sessionId = sessionId;
        start.scenario = scenario;
        start.kind = mode;
#if defined(KETUPAVIEW_BUILD_ID)
        start.build = QStringLiteral(KETUPAVIEW_BUILD_ID);
#else
        start.build = QStringLiteral("source-build");
#endif
        start.platform = platformName();
        core_->sink->accept(std::move(start), true);
        activeCore = core_;
    }

    std::weak_ptr<Core> weakCore = core_;
    observerSubscription_ = NavigationPerformance::subscribeObserver(
        [weakCore](const NavigationPerfEvent &event) {
            if (const auto core = weakCore.lock()) {
                core->consume(event);
            }
        });
    active_ = true;

    lastEventLoopTickNs_ = NavigationPerformance::nowNs();
    eventLoopTimer_.setInterval(50);
    connect(&eventLoopTimer_, &QTimer::timeout, this, [this] {
        const qint64 now = NavigationPerformance::nowNs();
        const qint64 elapsed = now - lastEventLoopTickNs_;
        lastEventLoopTickNs_ = now;
        if (elapsed >= 100'000'000) {
            NavigationPerformance::globalDuration(NavigationPerfStage::GuiEventLoopGap,
                                                  elapsed, elapsed / 1'000'000, true);
        }
    });
    eventLoopTimer_.start();
}

NavigationTraceSession::~NavigationTraceSession()
{
    eventLoopTimer_.stop();
    if (!core_) {
        return;
    }
    {
        std::lock_guard lock(activeCoreMutex);
        if (activeCore == core_) {
            activeCore.reset();
        }
    }
    NavigationPerformance::unsubscribeObserver(observerSubscription_);
    core_->shutdown();
}

bool NavigationTraceSession::isActive() const noexcept
{
    return active_;
}

bool NavigationTraceSession::isRecording()
{
    return currentCore() != nullptr;
}

NavigationOperationId NavigationTraceSession::beginCommand(const QString &kind,
                                                           const QString &input)
{
    const std::shared_ptr<Core> core = currentCore();
    if (!core) {
        return 0;
    }
    const qint64 receivedNs = NavigationPerformance::nowNs();
    const NavigationOperationId operationId = NavigationPerformance::beginOperation(false);
    core->addCommand(operationId, kind, input, receivedNs);
    NavigationPerformance::instant(operationId, NavigationPerfStage::OperationStart);
    return operationId;
}

void NavigationTraceSession::completeOperation(NavigationOperationId operationId,
                                               TraceOutcome outcome) noexcept
{
    if (operationId == 0) {
        return;
    }
    try {
        if (const std::shared_ptr<Core> core = currentCore()) {
            core->finish(operationId, traceOutcomeName(outcome));
        }
    } catch (...) {
    }
}

void NavigationTraceSession::setRunContext(const TraceRunContext &context)
{
    if (const std::shared_ptr<Core> core = currentCore()) {
        core->setContext(context);
    }
}

void NavigationTraceSession::setRunContext(bool autoOrientation, int scalingMode,
                                           std::int64_t archiveEntryLimitBytes,
                                           int decodedCacheCostKiB,
                                           int scaledCacheCostKiB)
{
    TraceRunContext context;
    context.autoOrientation = autoOrientation;
    context.scalingMode = scalingMode;
    context.archiveEntryLimitBytes = archiveEntryLimitBytes;
    context.decodedCacheCostKiB = decodedCacheCostKiB;
    context.scaledCacheCostKiB = scaledCacheCostKiB;
    setRunContext(context);
}

bool isValidNavigationPerfScenario(const QString &scenario) noexcept
{
    if (scenario.isEmpty() || scenario.size() > 48) {
        return false;
    }
    for (const QChar character : scenario) {
        const ushort value = character.unicode();
        if (!((value >= 'A' && value <= 'Z') || (value >= 'a' && value <= 'z') ||
              (value >= '0' && value <= '9') || value == '_' || value == '-')) {
            return false;
        }
    }
    return true;
}

} // namespace ketupaview::ui
