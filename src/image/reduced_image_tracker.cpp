#include "reduced_image_tracker.h"

#include <QtMath>

#include <algorithm>
#include <utility>

namespace ketupaview::ui {
namespace {

// Pixels already shown count as enough within this margin.
constexpr double Tolerance = 1.02;
// Asked-for sizes get this headroom so the next zoom steps do not each
// decode again; near the full size the decoder decodes the full image.
constexpr double Headroom = 1.5;

} // namespace

void ReducedImageTracker::reset(QSize pixels, QSize fullSize)
{
    pixels_ = pixels;
    fullSize_ = fullSize.isValid() && !pixels.isEmpty() ? fullSize : pixels;
    requested_ = {};
    waiters_.clear();
}

std::vector<ReducedImageTracker::FullImageUse> ReducedImageTracker::sharpened(QSize pixels)
{
    pixels_ = pixels;
    if (pixels_.width() >= fullSize_.width()) {
        // The full image: its own size is exact.
        fullSize_ = pixels_;
    }
    if (reduced()) {
        return {};
    }
    return std::exchange(waiters_, {});
}

std::optional<QSize> ReducedImageTracker::sharperSizeNeeded(double devicePixelsPerPixel)
{
    if (!reduced()) {
        return std::nullopt;
    }
    const double requiredWidth = fullSize_.width() * devicePixelsPerPixel;
    if (requiredWidth <= pixels_.width() * Tolerance ||
        requiredWidth <= requested_.width() * Tolerance) {
        return std::nullopt;
    }
    const double factor = std::min(1.0, devicePixelsPerPixel * Headroom);
    requested_ = QSize(std::max(1, qCeil(fullSize_.width() * factor)),
                       std::max(1, qCeil(fullSize_.height() * factor)));
    return factor >= 1.0 ? QSize() : requested_;
}

bool ReducedImageTracker::waitForFullImage(FullImageUse use)
{
    waiters_.push_back(std::move(use));
    if (requested_ == fullSize_) {
        return false;
    }
    requested_ = fullSize_;
    return true;
}

} // namespace ketupaview::ui
