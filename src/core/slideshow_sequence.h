#pragma once

#include <cstddef>
#include <optional>
#include <random>
#include <vector>

namespace ketupaview {

struct SlideshowAdvance final {
    std::optional<std::size_t> targetIndex;
    bool finished = false;
};

// Determines slideshow page order independently of the timer and UI.
class SlideshowSequence final {
public:
    void reset() noexcept;
    void setRepeat(bool repeat) noexcept;
    void setRandom(bool random) noexcept;
    [[nodiscard]] bool repeat() const noexcept;
    [[nodiscard]] bool random() const noexcept;
    [[nodiscard]] SlideshowAdvance next(std::size_t pageCount,
                                        std::size_t currentIndex);

private:
    void refillRandomPass(std::size_t pageCount, std::size_t currentIndex);

    bool repeat_ = false;
    bool random_ = false;
    bool randomPassStarted_ = false;
    bool expectedCurrentIndexValid_ = false;
    std::size_t expectedCurrentIndex_ = 0;
    std::size_t randomPageCount_ = 0;
    std::vector<std::size_t> randomRemaining_;
    std::mt19937 randomEngine_{std::random_device{}()};
};

} // namespace ketupaview
