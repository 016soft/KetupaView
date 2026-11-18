#include "display_size_decoding.h"

#include <QImageIOHandler>
#include <QImageReader>

#include <algorithm>
#include <cmath>

namespace ketupaview::ui {
namespace {

// Vector images render at any size; their "full" size is only a default.
bool isVectorFormat(const QByteArray &format)
{
    return format == "svg" || format == "svgz";
}

int ceilDivide(int value, int divisor)
{
    return (value + divisor - 1) / divisor;
}

// libjpeg decodes at 1/2, 1/4 or 1/8 size almost for free (it skips most of
// the inverse DCT). Asking Qt for exactly such a size avoids a second,
// smooth resample of the decoded image; the canvas resamples it to the
// window anyway. Returns the stored size divided by the largest factor that
// keeps it at least `needed`.
QSize jpegScaledSize(QSize stored, QSize needed)
{
    for (const int factor : {8, 4, 2}) {
        const QSize scaled(ceilDivide(stored.width(), factor),
                           ceilDivide(stored.height(), factor));
        if (scaled.width() >= needed.width() && scaled.height() >= needed.height()) {
            return scaled;
        }
    }
    return stored;
}

} // namespace

std::optional<QSize> reducedDisplaySize(QSize fullSize, QSize viewSize)
{
    if (fullSize.isEmpty() || viewSize.isEmpty()) {
        return std::nullopt;
    }
    const double scale =
        std::max(static_cast<double>(viewSize.width()) / fullSize.width(),
                 static_cast<double>(viewSize.height()) / fullSize.height());
    // Below half of the pixels (scale² < 0.5) reducing is worth its cost.
    if (scale * scale >= 0.5) {
        return std::nullopt;
    }
    return QSize(std::max(1, static_cast<int>(std::ceil(fullSize.width() * scale))),
                 std::max(1, static_cast<int>(std::ceil(fullSize.height() * scale))));
}

ReducedImageRead::ReducedImageRead(QImageReader &reader, const QByteArray &format,
                                   const DisplayDecodeTarget &target, bool autoOrientation)
    : target_(target)
{
    if (!target.active() || isVectorFormat(format)) {
        return;
    }
    const QSize stored = reader.size();
    if (stored.isEmpty()) {
        // Unknown before decoding: only a shrink afterwards can reduce it.
        shrinkAfterRead_ = target.mode == ketupaview::ReducedDecoding::AllFormats;
        return;
    }
    // A scaled size applies to the image as stored; EXIF rotation follows.
    const bool rotated = autoOrientation &&
        (reader.transformation() & QImageIOHandler::TransformationRotate90) != 0;
    sourceSize_ = rotated ? stored.transposed() : stored;
    const std::optional<QSize> displayed = reducedDisplaySize(sourceSize_, target.viewSize);
    if (!displayed) {
        return;
    }
    if (reader.supportsOption(QImageIOHandler::ScaledSize)) {
        const QSize needed = rotated ? displayed->transposed() : *displayed;
        const QSize scaled = format == "jpeg" || format == "jpg"
                                 ? jpegScaledSize(stored, needed)
                                 : needed;
        if (scaled != stored) {
            reader.setScaledSize(scaled);
            reduced_ = true;
        }
        return;
    }
    shrinkAfterRead_ = target.mode == ketupaview::ReducedDecoding::AllFormats;
}

QImage ReducedImageRead::finish(QImage image)
{
    if (image.isNull()) {
        reduced_ = false;
        return image;
    }
    if (!shrinkAfterRead_) {
        return image;
    }
    if (!sourceSize_.isValid()) {
        sourceSize_ = image.size();
    }
    const std::optional<QSize> displayed = reducedDisplaySize(image.size(), target_.viewSize);
    if (!displayed) {
        return image;
    }
    reduced_ = true;
    return image.scaled(*displayed, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}

} // namespace ketupaview::ui
