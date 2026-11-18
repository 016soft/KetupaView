#pragma once

#include <ketupaview/core/viewer_preferences.h>

#include <QByteArray>
#include <QImage>
#include <QSize>

#include <optional>

class QImageReader;

namespace ketupaview::ui {

// What a decode for display may reduce to: the device-pixel size of the view
// and the ReducedDecoding preference. An empty view size or Off decodes at
// full resolution.
struct DisplayDecodeTarget final {
    QSize viewSize;
    ketupaview::ReducedDecoding mode = ketupaview::ReducedDecoding::Off;

    [[nodiscard]] bool active() const noexcept
    {
        return mode != ketupaview::ReducedDecoding::Off && !viewSize.isEmpty();
    }
};

// The size an image of `fullSize` pixels (as displayed, after EXIF rotation)
// is reduced to so that it still has a pixel per device pixel when it is
// fitted to the window or to the window's width: the larger of the two fit
// scales. Empty when reducing would not save at least half of the pixels,
// since the full image is then barely larger.
[[nodiscard]] std::optional<QSize> reducedDisplaySize(QSize fullSize, QSize viewSize);

// Reduces one QImageReader read. Created after the reader is set up and
// before read(): it records the image's full size and, when the format's
// plugin can decode a smaller image directly (JPEG's DCT scaling, for
// example), asks it for one. finish() then shrinks the decoded image itself
// when the plugin could not and the mode reduces all formats.
class ReducedImageRead final {
public:
    ReducedImageRead(QImageReader &reader, const QByteArray &format,
                     const DisplayDecodeTarget &target, bool autoOrientation);

    // Shrinks `image` when that was left to finish(); returns it unchanged
    // otherwise.
    [[nodiscard]] QImage finish(QImage image);
    // The full displayed size, if the reader reported it before decoding.
    [[nodiscard]] QSize sourceSize() const noexcept { return sourceSize_; }
    // True once the decoded image is smaller than the full image.
    [[nodiscard]] bool reduced() const noexcept { return reduced_; }

private:
    DisplayDecodeTarget target_;
    QSize sourceSize_;
    bool shrinkAfterRead_ = false;
    bool reduced_ = false;
};

} // namespace ketupaview::ui
