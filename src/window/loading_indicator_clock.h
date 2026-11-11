#pragma once

#include <QtGlobal>

#include <array>
#include <functional>

class QObject;
class QTimer;

// Time for LoadingIndicator: a monotonic clock and three one-shot timers.
// The default uses QElapsedTimer and QTimer; a test passes a clock it steps by
// hand, so the indicator's delays are checked exactly instead of against
// the load of the machine running the test.
class LoadingIndicatorClock {
public:
    enum class Timer {
        Show,
        Hide,
        Refresh,
    };
    using Callback = std::function<void()>;

    virtual ~LoadingIndicatorClock() = default;
    [[nodiscard]] virtual qint64 nowMilliseconds() const = 0;
    // Runs `callback` once after the delay; replaces a pending one of the
    // same timer.
    virtual void start(Timer timer, int delayMilliseconds, Callback callback) = 0;
    virtual void stop(Timer timer) = 0;
};

// The real clock. Timers are children of `owner`.
class QtLoadingIndicatorClock final : public LoadingIndicatorClock {
public:
    explicit QtLoadingIndicatorClock(QObject *owner);

    [[nodiscard]] qint64 nowMilliseconds() const override;
    void start(Timer timer, int delayMilliseconds, Callback callback) override;
    void stop(Timer timer) override;

private:
    std::array<QTimer *, 3> timers_{};
    std::array<Callback, 3> callbacks_;
};
