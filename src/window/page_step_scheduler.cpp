#include "page_step_scheduler.h"

#include "../performance/navigation_trace_session.h"

#include <QTimer>

#include <algorithm>
#include <utility>

namespace ketupaview::ui {

PageStepScheduler::PageStepScheduler(Callbacks callbacks, QObject *parent)
    : QObject(parent)
    , callbacks_(std::move(callbacks))
    , settleTimer_(new QTimer(this))
{
    settleTimer_->setSingleShot(true);
    connect(settleTimer_, &QTimer::timeout, this, [this] { startPending(); });
}

void PageStepScheduler::setSettleMilliseconds(int milliseconds)
{
    settleMilliseconds_ = std::max(0, milliseconds);
    if (settleMilliseconds_ == 0 && pending_) {
        settleTimer_->stop();
        startPending();
    }
}

void PageStepScheduler::request(const ImageReference &page, NavigationOperationId operationId)
{
    const qint64 sinceLastStep = sinceLastStep_.isValid() ? sinceLastStep_.elapsed() : -1;
    const bool rapid = sinceLastStep >= 0 && sinceLastStep < RapidStepMilliseconds;
    sinceLastStep_.restart();
    if (operationId != 0 && sinceLastStep >= 0) {
        NavigationPerformance::duration(operationId, NavigationPerfStage::PageStepInterval,
                                        sinceLastStep * 1'000'000);
    }
    if (pending_) {
        NavigationTraceSession::completeOperation(pending_->operationId,
                                                  TraceOutcome::ReplacedByNewer);
        pending_.reset();
    }
    const bool wait = settleMilliseconds_ > 0 && rapid && !callbacks_.pageDecoded(page);
    if (!wait) {
        settleTimer_->stop();
        callbacks_.start(page, operationId);
        return;
    }
    // The page being loaded is stale, and prefetches (also ones a decoded
    // page shown during the burst started) would compete with the page the
    // user stops on.
    callbacks_.stopLoading();
    if (operationId != 0) {
        NavigationPerformance::instant(operationId, NavigationPerfStage::PageStepDeferred);
    }
    pending_ = PendingStep{page, operationId,
                           NavigationPerformance::enabled() ? NavigationPerformance::nowNs() : 0};
    settleTimer_->start(settleMilliseconds_);
}

void PageStepScheduler::cancel()
{
    settleTimer_->stop();
    if (pending_) {
        NavigationTraceSession::completeOperation(pending_->operationId,
                                                  TraceOutcome::ReplacedByNewer);
        pending_.reset();
    }
}

void PageStepScheduler::startPending()
{
    if (!pending_) {
        return;
    }
    const PendingStep step = std::move(*pending_);
    pending_.reset();
    if (step.deferredAtNs > 0 && step.operationId != 0) {
        NavigationPerformance::record(step.operationId, NavigationPerfStage::PageStepSettled,
                                      step.deferredAtNs);
    }
    callbacks_.start(step.page, step.operationId);
}

} // namespace ketupaview::ui
