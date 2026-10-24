#pragma once

#include <ketupaview/core/slideshow_sequence.h>

#include <QObject>
#include <QTimer>

#include <cstddef>
#include <functional>

namespace ketupaview::ui {

class SlideshowController final : public QObject {
public:
    struct SequenceState final {
        bool hasCurrent = false;
        std::size_t pageCount = 0;
        std::size_t currentIndex = 0;
    };

    struct Callbacks final {
        std::function<SequenceState()> sequenceState;
        std::function<bool()> canAdvance;
        std::function<void(std::size_t)> navigateToIndex;
        std::function<void()> finished;
        std::function<void(int)> intervalChanged;
    };

    explicit SlideshowController(Callbacks callbacks, QObject *parent = nullptr);

    [[nodiscard]] bool start(int intervalSeconds);
    void stop();
    void setRepeat(bool repeat) noexcept;
    void setRandom(bool random) noexcept;
    [[nodiscard]] bool isRunning() const noexcept;
    [[nodiscard]] int intervalSeconds() const noexcept;

private:
    void advance();

    Callbacks callbacks_;
    QTimer timer_;
    ketupaview::SlideshowSequence sequence_;
    int intervalSeconds_ = 0;
};

} // namespace ketupaview::ui
