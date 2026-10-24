#include "viewer_canvas_transform_smoke_support.h"

#include "image/image_canvas.h"

#include <QImage>

int verifyCanvasTransformRendering(ImageCanvas &canvas)
{
    canvas.resize(160, 120);
    QImage quadrants(40, 20, QImage::Format_ARGB32);
    for (int y = 0; y < quadrants.height(); ++y) {
        for (int x = 0; x < quadrants.width(); ++x) {
            const QColor color = y < 10 ? (x < 20 ? Qt::red : Qt::green)
                                        : (x < 20 ? Qt::blue : Qt::yellow);
            quadrants.setPixelColor(x, y, color);
        }
    }
    canvas.setImage(quadrants);
    canvas.showActualSize();
    const auto renderCanvas = [&canvas] {
        QImage image(canvas.size(), QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        canvas.render(&image);
        return image;
    };

    QImage transformed = renderCanvas();
    if (transformed.pixelColor(70, 55) != QColor(Qt::red) ||
        transformed.pixelColor(90, 55) != QColor(Qt::green) ||
        transformed.pixelColor(70, 65) != QColor(Qt::blue) ||
        transformed.pixelColor(90, 65) != QColor(Qt::yellow)) {
        return 32;
    }
    canvas.rotateBy(90);
    transformed = renderCanvas();
    if (transformed.pixelColor(75, 50) != QColor(Qt::blue) ||
        transformed.pixelColor(85, 50) != QColor(Qt::red) ||
        transformed.pixelColor(75, 70) != QColor(Qt::yellow) ||
        transformed.pixelColor(85, 70) != QColor(Qt::green)) {
        return 33;
    }
    canvas.rotateBy(-90);
    canvas.flipHorizontal();
    transformed = renderCanvas();
    if (transformed.pixelColor(70, 55) != QColor(Qt::green) ||
        transformed.pixelColor(90, 55) != QColor(Qt::red)) {
        return 34;
    }
    canvas.flipHorizontal();
    canvas.flipVertical();
    transformed = renderCanvas();
    if (transformed.pixelColor(70, 55) != QColor(Qt::blue) ||
        transformed.pixelColor(90, 55) != QColor(Qt::yellow)) {
        return 35;
    }
    return 0;
}
