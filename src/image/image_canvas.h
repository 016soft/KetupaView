#pragma once

#include <QByteArray>
#include <QImage>
#include <QWidget>

#include <ketupaview/core/image_cache_budget.h>
#include <ketupaview/core/view_transform.h>
#include <ketupaview/core/viewer_preferences.h>
#include <ketupaview/core/viewer_command.h>
#include "../performance/navigation_performance.h"
#include "../theme/viewer_theme.h"
#include "canvas_mouse_controller.h"
#include "canvas_overlays.h"
#include "reduced_image_tracker.h"

#include <QColor>
#include <QMap>
#include <functional>
#include <optional>

class QPainter;

class QMouseEvent;
class QResizeEvent;
class QWheelEvent;
class ImageAnimationPlayer;

namespace ketupaview::ui {
class ScaledImageProvider;
}

// The image view: shows a still image, animation frames or video frames with
// the current zoom, fit, rotation and flip, using an exact high-quality
// downscale for still images (ScaledImageProvider). Mouse interaction is
// delegated to CanvasMouseController and the information and warning boxes
// to CanvasOverlays.
class ImageCanvas final : public QWidget {
    Q_OBJECT

public:
    explicit ImageCanvas(QWidget *parent = nullptr);
    ~ImageCanvas() override;

    // The canvas's preferences: appearance, mouse actions, scaling, the
    // scaled-image cache share and the background (the custom color, or
    // `themeBackground`).
    void applyPreferences(const ketupaview::ViewerPreferences &preferences,
                          const QColor &themeBackground);

    // `fullSize` is the size of the whole image when `image` was decoded
    // smaller for display (see DisplayDecodeTarget); zoom, actual size and
    // imageSize() then refer to the full image, and the canvas asks for more
    // pixels (setSharperImageHandler) when the view needs them.
    void setImage(QImage image, ketupaview::ui::NavigationOperationId operationId = 0,
                  QString scaledCacheIdentity = {}, QSize fullSize = {});
    // Called, from the event loop, when the view needs more pixels than a
    // reduced image has: zoomed in, a larger window, or withFullImage().
    // `requiredSize` is the device-pixel size wanted for the whole image; an
    // empty size asks for the full image. The answer is setSharperImage().
    void setSharperImageHandler(std::function<void(QSize requiredSize)> handler);
    // Replaces the current image's pixels with a sharper decode of the same
    // image, keeping zoom, rotation and flip.
    void setSharperImage(QImage image);
    [[nodiscard]] bool showsReducedImage() const noexcept
    {
        return !image_.isNull() && reducedImage_.reduced();
    }
    // Calls `use` with the full-resolution image: at once, or after it has
    // been decoded when a reduced image is shown. Dropped if another image
    // is set first.
    void withFullImage(std::function<void(const QImage &)> use);
    void stopAnimation();
    void setPlaceholderMessage(QString message);
    [[nodiscard]] bool startAnimation(const QString &filePath, const QByteArray &format);
    [[nodiscard]] bool startAnimation(QByteArray imageData, const QByteArray &format);
#ifdef KETUPAVIEW_HAS_WEBP
    [[nodiscard]] bool startWebPAnimation(QByteArray imageData);
#endif
    // Shows a decoded video frame (Qt Multimedia playback). Like an
    // animation frame it keeps the current zoom, rotation and flip, and it is
    // drawn with painter smoothing instead of an exact per-frame rescale.
    void setVideoFrame(QImage frame);
    // Ends video frame playback; the last frame stays until the next image.
    void stopVideoFrames();
    // A video page is shown but has no frame yet: paint only the background
    // (and overlays) instead of the page's placeholder image, until the first
    // setVideoFrame() or the next setImage().
    void awaitVideoFrame();
    [[nodiscard]] bool awaitingVideoFrame() const noexcept;
    // Called for a left click (press and release without dragging) on video
    // frames when the clicked input is bound to Pan or to nothing, so a click
    // pauses or resumes while dragging still pans or moves the window. See
    // CanvasMouseController for the timing details.
    void setVideoClickHandler(std::function<void()> handler);
    // The "pause on click" preference; off, clicks never reach the handler.
    void setPauseVideoOnClick(bool enabled) noexcept;
    void fitToWindow();
    void fitToWidth();
    void showActualSize();
    void zoomIn();
    void zoomOut();
    void zoomAt(const QPointF &position, double factor);
    void rotateBy(int degrees);
    void flipHorizontal();
    void flipVertical();
    void setCommandDispatcher(
        std::function<void(ketupaview::ViewerCommand, std::optional<QPointF>)> dispatcher);
    // Override Qt's native top-level move request when testing or embedding.
    void setSystemMoveHandler(std::function<bool()> handler);
    void setMouseActions(QMap<int, ketupaview::MouseAction> actions);
    void setMoveWindowByDraggingImage(bool enabled) noexcept;
    void setEnableImagePanningAfterZoom(bool enabled) noexcept;
    void setImageInformationOverlay(QString text, bool visible,
                                    ketupaview::ImageInformationPosition position,
                                    int backgroundOpacityPercent = 70, int topInset = 0);
    // Colors, corners, padding and margin of the information box.
    void setImageInformationTheme(const ketupaview::ui::themes::OverlayBoxTheme &theme);
    void setWarningOverlayMessage(QString message);
    [[nodiscard]] QString warningOverlayMessage() const;
    void setScalingMode(ketupaview::ImageScalingMode mode) noexcept;
    void setAppearanceMode(ketupaview::AppearanceMode mode) noexcept;
    void setBackgroundColor(const QColor &color);

    [[nodiscard]] bool hasImage() const noexcept;
    [[nodiscard]] QSize imageSize() const noexcept;
    [[nodiscard]] QSize displaySize() const noexcept;
    [[nodiscard]] double zoomScale() const noexcept;
    // The pixels shown, which may be reduced (see withFullImage).
    [[nodiscard]] QImage currentImage() const;
    [[nodiscard]] int scaledImageCacheCostKiB() const noexcept;
    // Diagnostics for the high-quality downscale path: the number of full
    // smooth rescales performed and the device-pixel size of the last one.
    [[nodiscard]] int highQualityRescaleCount() const noexcept;
    [[nodiscard]] QSize lastHighQualityRescaleSize() const noexcept;
    void setScaledImageCacheMaximumCostKiB(int costKiB);

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    void setImageFrame(QImage image);
    // Tells the transform the displayed (rotated) image size.
    void updateDisplayedImageSize();
    // Device-pixel size for a high-quality downscale, or an invalid size when
    // the current mode/zoom draws the source image directly.
    [[nodiscard]] QSize highQualityTargetSize() const;
    void paintImage(QPainter &painter);
    // Records the navigation trace stages of the first paint of an image.
    void recordFirstPaint(qint64 paintStartedNs);
    // Asks for a sharper image when the view needs more pixels than shown.
    void requestSharperImageIfNeeded();
    void queueSharperImageRequest(QSize requiredSize);
    void setScaledCacheIdentityForPixels();
    [[nodiscard]] QSize logicalSize() const noexcept { return reducedImage_.fullSize(); }

    QImage image_;
    // The full image's size; larger than image_ for a reduced image.
    ketupaview::ui::ReducedImageTracker reducedImage_;
    QString scaledCacheIdentity_;
    std::function<void(QSize)> sharperImageHandler_;
    ketupaview::ui::ScaledImageProvider *scaledImages_ = nullptr;
    ImageAnimationPlayer *animationPlayer_ = nullptr;
    ketupaview::ViewTransform transform_;
    int rotationDegrees_ = 0;
    bool flippedHorizontal_ = false;
    bool flippedVertical_ = false;
    // Zoomed since the image was set: a left drag then pans (see
    // CanvasMouseController::Host::zoomUsed).
    bool zoomUsed_ = false;
    bool videoFramesActive_ = false;
    bool awaitingVideoFrame_ = false;
    ketupaview::ImageScalingMode scalingMode_ = ketupaview::ImageScalingMode::HighQuality;
    QColor backgroundColor_;
    QString placeholderMessage_;
    ketupaview::ui::NavigationOperationId firstPaintOperationId_ = 0;
    qint64 imageSetTimestampNs_ = 0;
    ketupaview::ui::CanvasOverlays overlays_;
    ketupaview::ui::CanvasMouseController mouse_;
};
