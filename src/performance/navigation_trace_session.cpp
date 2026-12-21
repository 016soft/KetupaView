#include "navigation_trace_session.h"

#include "navigation_trace_recorder.h"
#include "navigation_trace_writer.h"

#include <QUuid>

#include <mutex>
#include <utility>

namespace ketupaview::ui {
namespace {

// The session that receives commands. Diagnostics can be switched on and off
// while the app runs, so the static entry points take a shared reference
// under a lock instead of reading a raw session pointer.
std::mutex activeCoreMutex;
std::shared_ptr<NavigationTraceRecorder> activeCore;

std::shared_ptr<NavigationTraceRecorder> currentCore()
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
        core_ = std::make_shared<NavigationTraceRecorder>(
            QUuid::createUuid().toString(QUuid::WithoutBraces), scenario, epoch,
            std::move(sink));
        core_->recordSessionStart(mode);
        activeCore = core_;
    }

    std::weak_ptr<NavigationTraceRecorder> weakCore = core_;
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
    const std::shared_ptr<NavigationTraceRecorder> core = currentCore();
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
        if (const std::shared_ptr<NavigationTraceRecorder> core = currentCore()) {
            core->finish(operationId, traceOutcomeName(outcome));
        }
    } catch (...) {
    }
}

void NavigationTraceSession::setRunContext(const TraceRunContext &context)
{
    if (const std::shared_ptr<NavigationTraceRecorder> core = currentCore()) {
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
