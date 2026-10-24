#include <ketupaview/core/view_transform.h>

#include <algorithm>
#include <cmath>

namespace ketupaview {

void ViewTransform::setImageSize(Size size)
{
    const Point oldCenter{origin_.x + imageSize_.width * scale_ / 2.0,
                          origin_.y + imageSize_.height * scale_ / 2.0};
    imageSize_ = size;
    if (fitMode_) {
        fitToViewport();
    } else if (fitWidthMode_) {
        fitToWidth();
    } else {
        origin_ = {oldCenter.x - imageSize_.width * scale_ / 2.0,
                   oldCenter.y - imageSize_.height * scale_ / 2.0};
    }
}

void ViewTransform::setViewportSize(Size size)
{
    viewportSize_ = size;
    if (fitMode_) {
        fitToViewport();
    } else if (fitWidthMode_) {
        fitToWidth();
    }
}

void ViewTransform::fitToViewport()
{
    if (!hasImage() || viewportSize_.width <= 0.0 || viewportSize_.height <= 0.0) {
        scale_ = 1.0;
        origin_ = {};
        fitMode_ = true;
        fitWidthMode_ = false;
        return;
    }

    scale_ = std::min(viewportSize_.width / imageSize_.width,
                      viewportSize_.height / imageSize_.height);
    fitMode_ = true;
    fitWidthMode_ = false;
    centerImage();
}

void ViewTransform::fitToWidth()
{
    if (!hasImage() || viewportSize_.width <= 0.0) {
        scale_ = 1.0;
        origin_ = {};
        fitMode_ = false;
        fitWidthMode_ = true;
        return;
    }
    scale_ = viewportSize_.width / imageSize_.width;
    fitMode_ = false;
    fitWidthMode_ = true;
    centerImage();
}

void ViewTransform::showActualSize()
{
    scale_ = 1.0;
    fitMode_ = false;
    fitWidthMode_ = false;
    centerImage();
}

void ViewTransform::zoomAt(Point widgetPosition, double factor)
{
    if (!hasImage() || !std::isfinite(factor) || factor <= 0.0) {
        return;
    }

    const Point imagePosition = mapWidgetToImage(widgetPosition);
    scale_ = std::clamp(scale_ * factor, 0.05, 64.0);
    origin_ = {widgetPosition.x - imagePosition.x * scale_,
               widgetPosition.y - imagePosition.y * scale_};
    fitMode_ = false;
    fitWidthMode_ = false;
}

void ViewTransform::panBy(Point delta)
{
    if (!hasImage()) {
        return;
    }
    origin_.x += delta.x;
    origin_.y += delta.y;
    fitMode_ = false;
    fitWidthMode_ = false;
}

bool ViewTransform::hasImage() const noexcept
{
    return imageSize_.width > 0.0 && imageSize_.height > 0.0;
}

double ViewTransform::scale() const noexcept
{
    return scale_;
}

Point ViewTransform::origin() const noexcept
{
    return origin_;
}

Point ViewTransform::mapWidgetToImage(Point position) const noexcept
{
    if (scale_ <= 0.0) {
        return {};
    }
    return {(position.x - origin_.x) / scale_, (position.y - origin_.y) / scale_};
}

Point ViewTransform::mapImageToWidget(Point position) const noexcept
{
    return {origin_.x + position.x * scale_, origin_.y + position.y * scale_};
}

void ViewTransform::centerImage()
{
    origin_ = {(viewportSize_.width - imageSize_.width * scale_) / 2.0,
               (viewportSize_.height - imageSize_.height * scale_) / 2.0};
}

} // namespace ketupaview
