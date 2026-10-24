#include "slideshow_controller.h"

#include <utility>

namespace ketupaview::ui {

SlideshowController::SlideshowController(Callbacks callbacks, QObject *parent)
    : QObject(parent)
    , callbacks_(std::move(callbacks))
{
    timer_.setSingleShot(false);
    connect(&timer_, &QTimer::timeout, this, [this] { advance(); });
}

bool SlideshowController::start(int intervalSeconds)
{
    if (intervalSeconds <= 0 || intervalSeconds > 3600 || !callbacks_.sequenceState) {
        return false;
    }
    const SequenceState state = callbacks_.sequenceState();
    if (!state.hasCurrent || state.pageCount == 0) {
        return false;
    }
    sequence_.reset();
    intervalSeconds_ = intervalSeconds;
    timer_.start(intervalSeconds_ * 1000);
    if (callbacks_.intervalChanged) {
        callbacks_.intervalChanged(intervalSeconds_);
    }
    return true;
}

void SlideshowController::stop()
{
    if (!timer_.isActive()) {
        return;
    }
    timer_.stop();
    intervalSeconds_ = 0;
    if (callbacks_.intervalChanged) {
        callbacks_.intervalChanged(0);
    }
}

void SlideshowController::setRepeat(bool repeat) noexcept
{
    sequence_.setRepeat(repeat);
}

void SlideshowController::setRandom(bool random) noexcept
{
    sequence_.setRandom(random);
}

bool SlideshowController::isRunning() const noexcept
{
    return timer_.isActive();
}

int SlideshowController::intervalSeconds() const noexcept
{
    return intervalSeconds_;
}

void SlideshowController::advance()
{
    if (callbacks_.canAdvance && !callbacks_.canAdvance()) {
        return;
    }
    if (!callbacks_.sequenceState) {
        stop();
        return;
    }
    const SequenceState state = callbacks_.sequenceState();
    const ketupaview::SlideshowAdvance next =
        sequence_.next(state.pageCount, state.currentIndex);
    if (next.finished) {
        stop();
        if (callbacks_.finished) {
            callbacks_.finished();
        }
        return;
    }
    if (next.targetIndex && *next.targetIndex != state.currentIndex &&
        callbacks_.navigateToIndex) {
        callbacks_.navigateToIndex(*next.targetIndex);
    }
}

} // namespace ketupaview::ui
