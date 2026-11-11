#include "loading_indicator_clock.h"

#include <QElapsedTimer>
#include <QTimer>

#include <utility>

QtLoadingIndicatorClock::QtLoadingIndicatorClock(QObject *owner)
{
    for (std::size_t index = 0; index < timers_.size(); ++index) {
        auto *timer = new QTimer(owner);
        timer->setSingleShot(true);
        QObject::connect(timer, &QTimer::timeout, owner, [this, index] {
            if (callbacks_[index]) {
                const Callback callback = callbacks_[index];
                callback();
            }
        });
        timers_[index] = timer;
    }
    // A minimum visible duration must never be shortened by Qt's coarse
    // timer early-wakeup tolerance on Windows CI or under load.
    timers_[static_cast<std::size_t>(Timer::Hide)]->setTimerType(Qt::PreciseTimer);
}

qint64 QtLoadingIndicatorClock::nowMilliseconds() const
{
    static QElapsedTimer clock = [] {
        QElapsedTimer started;
        started.start();
        return started;
    }();
    return clock.elapsed();
}

void QtLoadingIndicatorClock::start(Timer timer, int delayMilliseconds, Callback callback)
{
    const auto index = static_cast<std::size_t>(timer);
    callbacks_[index] = std::move(callback);
    timers_[index]->start(delayMilliseconds);
}

void QtLoadingIndicatorClock::stop(Timer timer)
{
    timers_[static_cast<std::size_t>(timer)]->stop();
}
