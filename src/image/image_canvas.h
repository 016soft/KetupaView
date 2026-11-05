#pragma once

#include <QByteArray>
#include <QCache>
#include <QImage>
#include <QWidget>

#include <ketupaview/core/image_cache_budget.h>
#include <ketupaview/core/view_transform.h>
#include <ketupaview/core/viewer_preferences.h>
#include <ketupaview/core/viewer_command.h>
#include "../performance/navigation_performance.h"

#include <QColor>
#include <QMap>
#include <functional>
#include <optional>

class QPainter;
class QTimer;

class QMouseEvent;
class QResizeEvent;
class QWheelEvent;
class ImageAnimationPlayer;

class ImageCanvas final : public QWidget {
    Q_OBJECT

public:
    explicit ImageCanvas(QWidget *parent = nullptr);
    ~ImageCanvas() override;

    void setImage(QImage image, ketupaview::ui::NavigationOperationId operationId = 0,
                  QString scaledCacheIdentity = {});
    void stopAnimation();
    void setPlaceholderMessage(QString message);
    [[nodiscard]] bool startAnimation(const QString &filePath, const QByteArray &format);
    [[nodiscard]] bool startAnimation(QByteArray imageData, const QByteArray &format);
#ifdef KETUPAVIEW_HAS_WEBP
    [[nodiscard]] bool startWebPAnimation(QByteArray imageData);
#endif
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
    void setWarningOverlayMessage(QString message);
    [[nodiscard]] QString warningOverlayMessage() const;
    void setScalingMode(ketupaview::ImageScalingMode mode) noexcept;
    void setAppearanceMode(ketupaview::AppearanceMode mode) noexcept;
    void setBackgroundColor(const QColor &color);

    [[nodiscard]] bool hasImage() const noexcept;
    [[nodiscard]] QSize imageSize() const noexcept;
    [[nodiscard]] QSize displaySize() const noexcept;
    [[nodiscard]] double zoomScale() const noexcept;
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
    [[nodiscard]] bool performMouseAction(ketupaview::MouseInput input,
                                          const QPointF &position);
    [[nodiscard]] bool startSystemWindowMove();
    void setImageFrame(QImage image);
    void paintWarningOverlay(QPainter &painter) const;
    [[nodiscard]] QSize highQualityTargetSize() const;
    [[nodiscard]] QString scaledImageCacheKey(const QSize &targetSize) const;
    [[nodiscard]] bool takeCachedScaledImage(const QSize &targetSize);
    void renderHighQualityImage(const QSize &targetSize);
    void refineHighQualityImage();

    // Quiet period after the last zoom/resize step before the exact rescale.
    static constexpr int HighQualityRescaleSettleMs = 120;
    QImage image_;
    QImage scaledImageCache_;
    QSize scaledImageCacheSize_;
    QCache<QString, QImage> scaledImagesBySource_{ketupaview::DefaultScaledImageCacheBudgetKiB};
    QString scaledCacheIdentity_;
    bool scaledImageCacheEnabled_ = true;
    QTimer *highQualityRescaleTimer_ = nullptr;
    QSize pendingHighQualitySize_;
    int highQualityRescaleCount_ = 0;
    QSize lastHighQualityRescaleSize_;
    ketupaview::ui::NavigationOperationId firstPaintOperationId_ = 0;
    qint64 imageSetTimestampNs_ = 0;
    ImageAnimationPlayer *animationPlayer_ = nullptr;
    ketupaview::ViewTransform transform_;
    QPointF lastMousePosition_;
    QPointF dragStartGlobalPosition_;
    QPoint dragStartWindowPosition_;
    int rotationDegrees_ = 0;
    bool flippedHorizontal_ = false;
    bool flippedVertical_ = false;
    std::function<void(ketupaview::ViewerCommand, std::optional<QPointF>)> commandDispatcher_;
    std::function<bool()> systemMoveHandler_;
    QMap<int, ketupaview::MouseAction> mouseActions_;
    QColor backgroundColor_;
    ketupaview::AppearanceMode appearanceMode_ = ketupaview::AppearanceMode::Dark;
    Qt::MouseButton draggingButton_ = Qt::LeftButton;
    ketupaview::ImageScalingMode scalingMode_ = ketupaview::ImageScalingMode::HighQuality;
    bool dragging_ = false;
    bool movingWindow_ = false;
    bool moveWindowByDraggingImage_ = false;
    bool enableImagePanningAfterZoom_ = true;
    bool zoomUsed_ = false;
    QString imageInformationText_;
    ketupaview::ImageInformationPosition imageInformationPosition_ =
        ketupaview::ImageInformationPosition::TopLeft;
    bool showImageInformationOverlay_ = false;
    int imageInformationOverlayOpacityPercent_ = 70;
    int imageInformationOverlayTopInset_ = 0;
    QString placeholderMessage_;
    QString warningOverlayMessage_;
};
