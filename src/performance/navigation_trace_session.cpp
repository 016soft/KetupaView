#include "navigation_trace_session.h"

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

std::atomic<NavigationTraceSession *> activeSession{nullptr};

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
    };

    explicit Core(QString session, QString scenarioValue, qint64 epochValue,
                  std::unique_ptr<NavigationTraceWriter> traceWriter)
        : sessionId(std::move(session))
        , scenario(std::move(scenarioValue))
        , epochNs(epochValue)
        , writer(std::move(traceWriter))
    {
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
                if (closing || !writer) {
                    return;
                }
                const qint64 timestamp = relativeTime(event.timestampNs);
                NavigationTraceRecord record;
                record.type = NavigationTraceRecord::Type::Event;
                record.operationId = event.operationId;
                record.timestampNs = timestamp;
                record.stage = event.stage;
                record.thread = event.thread;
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
                            switch (event.amount) {
                            case 0: operation->second.collectionFormat = QStringLiteral("folder"); break;
                            case 1: operation->second.collectionFormat = QStringLiteral("zip"); break;
                            case 2: operation->second.collectionFormat = QStringLiteral("cbz"); break;
                            case 3: operation->second.collectionFormat = QStringLiteral("7z"); break;
                            case 6: operation->second.collectionFormat = QStringLiteral("rar"); break;
                            case 7: operation->second.collectionFormat = QStringLiteral("cbr"); break;
                            case 4: operation->second.collectionFormat = QStringLiteral("image"); break;
                            default: operation->second.collectionFormat = QStringLiteral("other"); break;
                            }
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
                writer->enqueue(std::move(record), false);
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
            if (closing || !writer) {
                return;
            }
            if (completed.contains(operationId)) {
                duplicateCompletions.fetch_add(1, std::memory_order_relaxed);
                if (outcome == traceOutcomeName(TraceOutcome::CancelledStale) && writer) {
                    NavigationTraceRecord late;
                    late.type = NavigationTraceRecord::Type::Event;
                    late.operationId = operationId;
                    late.timestampNs = relativeTime(NavigationPerformance::nowNs());
                    late.stage = NavigationPerfStage::LateStaleCallback;
                    late.thread = NavigationPerfThread::Gui;
                    late.outcome = outcome;
                    late.sessionId = sessionId;
                    writer->enqueue(std::move(late), false);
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
            writer->enqueue(std::move(marker), true);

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
            record.operationAgeNs = std::max<qint64>(0, relativeTime(endNs) -
                                                            operation.receivedNs);
            record.imageCacheHit = operation.imageCacheHit;
            record.listingCacheHit = operation.listingCacheHit;
            record.imageCacheMiss = operation.imageCacheMiss;
            record.listingCacheMiss = operation.listingCacheMiss;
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
            writer->enqueue(std::move(record), true);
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
        if (closing || !writer || operationId == 0) {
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
        writer->enqueue(std::move(record), true);
    }

    void setContext(bool orientation, int scalingMode, std::int64_t archiveLimit,
                    int decodedCost, int scaledCost)
    {
        std::lock_guard lock(mutex);
        if (closing || !writer) {
            return;
        }
        NavigationTraceRecord record;
        record.type = NavigationTraceRecord::Type::Context;
        record.timestampNs = relativeTime(NavigationPerformance::nowNs());
        record.sessionId = sessionId;
        record.autoOrientation = orientation;
        record.scalingMode = scalingModeName(scalingMode);
        record.imageCacheEnabled = true;
        record.scaledImageCacheEnabled =
            qEnvironmentVariableIntValue("KETUPAVIEW_PERF_DISABLE_SCALED_IMAGE_CACHE") != 1;
        record.archiveEntryLimitBytes = archiveLimit;
        record.decodedCacheCostKiB = decodedCost;
        record.scaledCacheCostKiB = scaledCost;
        writer->enqueue(std::move(record), true);
    }

    void shutdown() noexcept
    {
        std::unique_lock lock(mutex);
        if (closing) {
            return;
        }
        closing = true;
        if (!writer) {
            return;
        }
        for (const auto &[operationId, operation] : operations) {
            NavigationTraceRecord record;
            record.type = NavigationTraceRecord::Type::OperationEnd;
            record.operationId = operationId;
            record.timestampNs = relativeTime(NavigationPerformance::nowNs());
            record.sessionId = sessionId;
            record.kind = operation.kind;
            record.input = operation.input;
            record.outcome = QStringLiteral("incomplete");
            record.direction = operation.direction;
            record.collectionFormat = operation.collectionFormat;
            record.operationAgeNs = std::max<qint64>(
                0, relativeTime(NavigationPerformance::nowNs()) - operation.receivedNs);
            record.imageCacheHit = operation.imageCacheHit;
            record.listingCacheHit = operation.listingCacheHit;
            record.imageCacheMiss = operation.imageCacheMiss;
            record.listingCacheMiss = operation.listingCacheMiss;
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
            writer->enqueue(std::move(record), true);
            incompleteOperations.fetch_add(1, std::memory_order_relaxed);
        }
        const qint64 incomplete = incompleteOperations.load(std::memory_order_relaxed);
        const qint64 duplicate = duplicateCompletions.load(std::memory_order_relaxed);
        const qint64 callbackErrors = callbackFailures.load(std::memory_order_relaxed);
        NavigationTraceRecord end;
        end.type = NavigationTraceRecord::Type::SessionEnd;
        end.timestampNs = relativeTime(NavigationPerformance::nowNs());
        end.sessionId = sessionId;
        end.droppedEvents = writer->droppedRecords();
        end.incompleteOperations = incomplete;
        end.duplicateCompletions = duplicate;
        end.queueWatermark = writer->queueWatermark();
        end.writerErrors = writer->writerErrors() + callbackErrors;
        writer->enqueue(std::move(end), true);
        operations.clear();
        NavigationTraceWriter *toStop = writer.get();
        lock.unlock();
        toStop->stop(2000);
    }

    QString sessionId;
    QString scenario;
    qint64 epochNs = 0;
    std::unique_ptr<NavigationTraceWriter> writer;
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

NavigationTraceSession::NavigationTraceSession(const QString &absolutePath,
                                               const QString &scenario,
                                               QString *errorMessage, QObject *parent)
    : QObject(parent)
{
    auto writer = std::make_unique<NavigationTraceWriter>(absolutePath, errorMessage);
    if (!writer->isOpen()) {
        return;
    }
    const qint64 epoch = NavigationPerformance::nowNs();
    const QString sessionId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    core_ = std::make_shared<Core>(sessionId, scenario, epoch, std::move(writer));
    NavigationTraceRecord start;
    start.type = NavigationTraceRecord::Type::SessionStart;
    start.sessionId = sessionId;
    start.scenario = scenario;
#if defined(KETUPAVIEW_BUILD_ID)
    start.build = QStringLiteral(KETUPAVIEW_BUILD_ID);
#else
    start.build = QStringLiteral("source-build");
#endif
    start.platform = platformName();
    core_->writer->enqueue(std::move(start), true);

    std::weak_ptr<Core> weakCore = core_;
    observerSubscription_ = NavigationPerformance::subscribeObserver(
        [weakCore](const NavigationPerfEvent &event) {
            if (const auto core = weakCore.lock()) {
                core->consume(event);
            }
        });
    activeSession.store(this, std::memory_order_release);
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
    NavigationTraceSession *expected = this;
    (void)activeSession.compare_exchange_strong(expected, nullptr,
                                                 std::memory_order_acq_rel);
    NavigationPerformance::unsubscribeObserver(observerSubscription_);
    if (core_) {
        core_->shutdown();
    }
}

bool NavigationTraceSession::isActive() const noexcept
{
    return active_;
}

NavigationOperationId NavigationTraceSession::beginCommand(const QString &kind,
                                                           const QString &input)
{
    NavigationTraceSession *session = activeSession.load(std::memory_order_acquire);
    if (session == nullptr || !session->active_ || !session->core_) {
        return 0;
    }
    const qint64 receivedNs = NavigationPerformance::nowNs();
    const NavigationOperationId operationId = NavigationPerformance::beginOperation(false);
    session->core_->addCommand(operationId, kind, input, receivedNs);
    NavigationPerformance::instant(operationId, NavigationPerfStage::OperationStart);
    return operationId;
}

void NavigationTraceSession::completeOperation(NavigationOperationId operationId,
                                               TraceOutcome outcome) noexcept
{
    if (operationId == 0) {
        return;
    }
    NavigationTraceSession *session = activeSession.load(std::memory_order_acquire);
    if (session != nullptr && session->core_) {
        session->core_->finish(operationId, traceOutcomeName(outcome));
    }
}

void NavigationTraceSession::setRunContext(bool autoOrientation, int scalingMode,
                                           std::int64_t archiveEntryLimitBytes,
                                           int decodedCacheCostKiB,
                                           int scaledCacheCostKiB)
{
    NavigationTraceSession *session = activeSession.load(std::memory_order_acquire);
    if (session != nullptr && session->core_) {
        session->core_->setContext(autoOrientation, scalingMode, archiveEntryLimitBytes,
                                   decodedCacheCostKiB, scaledCacheCostKiB);
    }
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
