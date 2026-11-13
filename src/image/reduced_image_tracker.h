#pragma once

#include <QImage>
#include <QSize>

#include <functional>
#include <optional>
#include <vector>

namespace ketupaview::ui {

// The image canvas's view of an image decoded smaller for display: the full
// image's size (which zoom and "actual size" refer to), when the view needs
// more pixels than are shown, and who waits for the full image.
class ReducedImageTracker final {
public:
    using FullImageUse = std::function<void(const QImage &)>;

    // A new image: `fullSize` is valid when `pixels` is reduced.
    void reset(QSize pixels, QSize fullSize);
    // A sharper decode replaced the pixels. Returns the waiters to call when
    // it is the full image.
    [[nodiscard]] std::vector<FullImageUse> sharpened(QSize pixels);

    [[nodiscard]] QSize fullSize() const noexcept { return fullSize_; }
    [[nodiscard]] bool reduced() const noexcept { return pixels_ != fullSize_; }

    // The size to ask for when the view shows the full image at
    // `devicePixelsPerPixel` (an empty size: the full image), or nothing when
    // the pixels shown suffice or that much was asked for already.
    [[nodiscard]] std::optional<QSize> sharperSizeNeeded(double devicePixelsPerPixel);
    // Queues `use` for the full image; true when the full image still has to
    // be asked for.
    [[nodiscard]] bool waitForFullImage(FullImageUse use);

private:
    QSize pixels_;
    QSize fullSize_;
    // The largest size asked for since the image was set, so each zoom step
    // does not ask again.
    QSize requested_;
    std::vector<FullImageUse> waiters_;
};

} // namespace ketupaview::ui
