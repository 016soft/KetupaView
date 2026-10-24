#pragma once

namespace ketupaview {

struct Point final {
    double x = 0.0;
    double y = 0.0;
};

struct Size final {
    double width = 0.0;
    double height = 0.0;
};

class ViewTransform final {
public:
    void setImageSize(Size size);
    void setViewportSize(Size size);
    void fitToViewport();
    void fitToWidth();
    void showActualSize();
    void zoomAt(Point widgetPosition, double factor);
    void panBy(Point delta);

    [[nodiscard]] bool hasImage() const noexcept;
    [[nodiscard]] double scale() const noexcept;
    [[nodiscard]] Point origin() const noexcept;
    [[nodiscard]] Point mapWidgetToImage(Point position) const noexcept;
    [[nodiscard]] Point mapImageToWidget(Point position) const noexcept;

private:
    void centerImage();

    Size imageSize_;
    Size viewportSize_;
    Point origin_;
    double scale_ = 1.0;
    bool fitMode_ = true;
    bool fitWidthMode_ = false;
};

} // namespace ketupaview
