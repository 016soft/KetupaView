#include <ketupaview/core/slideshow_sequence.h>

#include <algorithm>
#include <numeric>

namespace ketupaview {

void SlideshowSequence::reset() noexcept
{
    randomPassStarted_ = false;
    expectedCurrentIndexValid_ = false;
    randomPageCount_ = 0;
    randomRemaining_.clear();
}

void SlideshowSequence::setRepeat(bool repeat) noexcept
{
    repeat_ = repeat;
}

void SlideshowSequence::setRandom(bool random) noexcept
{
    if (random_ != random) {
        random_ = random;
        reset();
    }
}

bool SlideshowSequence::repeat() const noexcept
{
    return repeat_;
}

bool SlideshowSequence::random() const noexcept
{
    return random_;
}

SlideshowAdvance SlideshowSequence::next(std::size_t pageCount,
                                         std::size_t currentIndex)
{
    if (pageCount == 0 || currentIndex >= pageCount) {
        return {{}, true};
    }
    if (!random_) {
        if (currentIndex + 1 < pageCount) {
            return {currentIndex + 1, false};
        }
        return repeat_ ? SlideshowAdvance{0, false} : SlideshowAdvance{{}, true};
    }

    if (randomPageCount_ != pageCount ||
        (expectedCurrentIndexValid_ && expectedCurrentIndex_ != currentIndex)) {
        randomPageCount_ = pageCount;
        randomPassStarted_ = false;
        randomRemaining_.clear();
    }

    if (randomRemaining_.empty()) {
        if (randomPassStarted_ && !repeat_) {
            return {{}, true};
        }
        refillRandomPass(pageCount, currentIndex);
        randomPassStarted_ = true;
        if (randomRemaining_.empty()) {
            return {{}, false};
        }
    }

    const std::size_t targetIndex = randomRemaining_.back();
    randomRemaining_.pop_back();
    expectedCurrentIndex_ = targetIndex;
    expectedCurrentIndexValid_ = true;
    return {targetIndex, false};
}

void SlideshowSequence::refillRandomPass(std::size_t pageCount,
                                         std::size_t currentIndex)
{
    randomRemaining_.resize(pageCount);
    std::iota(randomRemaining_.begin(), randomRemaining_.end(), std::size_t{0});
    randomRemaining_.erase(
        std::remove(randomRemaining_.begin(), randomRemaining_.end(), currentIndex),
        randomRemaining_.end());
    std::shuffle(randomRemaining_.begin(), randomRemaining_.end(), randomEngine_);
}

} // namespace ketupaview
