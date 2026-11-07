#include "image_canvas.h"

#include "canvas_mouse_mapping.h"
#include "image_animation.h"
#include "image_information_overlay.h"
#include "image_warning_overlay.h"
#include "scaled_image_provider.h"

#include <QFontMetrics>
#include <QMouseEvent>
#include <QPainter>
#include <QResizeEvent>
#include <QWheelEvent>
#include <QWindow>

#include <algorithm>
#include <cmath>
#include <utility>

ImageCanvas::ImageCanvas(QWidget *parent)
    : QWidget(parent)
{
    setMinimumSize(160, 120);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setAutoFillBackground(true);
    backgroundColor_ = palette().color(QPalette::Window);
    placeholderMessage_ = tr("Open an image to begin");
    mouseActions_ = ketupaview::ViewerPreferences::defaults().mouseActions;
    scaledImages_ = new ketupaview::ui::ScaledImageProvider(
        [this] { return highQualityTargetSize(); }, [this] { update(); }, this);
    animationPlayer_ = new ImageAnimationPlayer(this);
    // The parented player emits frames on the canvas thread and cannot outlive this widget.
    animationPlayer_->setFrameHandler([this](QImage frame) { setImageFrame(std::move(frame)); });
}

ImageCanvas::~ImageCanvas()
{
    animationPlayer_->stop();
}

void ImageCanvas::setImage(QImage image,
                           ketupaview::ui::NavigationOperationId operationId,
                           QString scaledCacheIdentity)
{
    animationPlayer_->stop();
    zoomUsed_ = false;
    image_ = std::move(image);
    scaledImages_->setCacheIdentity(std::move(scaledCacheIdentity));
    firstPaintOperationId_ = !image_.isNull() ? operationId : 0;
    imageSetTimestampNs_ = firstPaintOperationId_ != 0 &&
                                   ketupaview::ui::NavigationPerformance::enabled()
                               ? ketupaview::ui::NavigationPerformance::nowNs()
                               : 0;
    if (operationId != 0) {
        ketupaview::ui::NavigationPerformance::instant(
            operationId, ketupaview::ui::NavigationPerfStage::CanvasImageSet,
            image_.sizeInBytes(), !image_.isNull());
    }
    scaledImages_->setSource(image_);
    rotationDegrees_ = 0;
    flippedHorizontal_ = false;
    flippedVertical_ = false;
    const QSize displayed = displaySize();
    transform_.setImageSize({static_cast<double>(displayed.width()),
                             static_cast<double>(displayed.height())});
    transform_.setViewportSize({static_cast<double>(width()), static_cast<double>(height())});
    transform_.fitToViewport();
    setCursor(Qt::ArrowCursor);
    update();
}

void ImageCanvas::stopAnimation()
{
    animationPlayer_->stop();
}

bool ImageCanvas::startAnimation(const QString &filePath, const QByteArray &format)
{
    zoomUsed_ = false;
    scaledImages_->setCacheIdentity({});
    return animationPlayer_->startFromFile(filePath, format);
}

bool ImageCanvas::startAnimation(QByteArray imageData, const QByteArray &format)
{
    zoomUsed_ = false;
    scaledImages_->setCacheIdentity({});
    return animationPlayer_->startFromData(std::move(imageData), format);
}

#ifdef KETUPAVIEW_HAS_WEBP
bool ImageCanvas::startWebPAnimation(QByteArray imageData)
{
    zoomUsed_ = false;
    scaledImages_->setCacheIdentity({});
    return animationPlayer_->startWebP(std::move(imageData));
}
#endif

void ImageCanvas::setImageFrame(QImage image)
{
    if (image.isNull()) {
        return;
    }
    if (image.size() != image_.size()) {
        image_ = std::move(image);
        const QSize displayed = displaySize();
        transform_.setImageSize({static_cast<double>(displayed.width()),
                                 static_cast<double>(displayed.height())});
    } else {
        image_ = std::move(image);
    }
    scaledImages_->setSource(image_);
    update();
}

void ImageCanvas::fitToWindow()
{
    zoomUsed_ = false;
    transform_.fitToViewport();
    update();
}

void ImageCanvas::fitToWidth()
{
    transform_.fitToWidth();
    update();
}

void ImageCanvas::showActualSize()
{
    transform_.showActualSize();
    update();
}

void ImageCanvas::zoomIn()
{
    zoomUsed_ = true;
    transform_.zoomAt({width() / 2.0, height() / 2.0}, 1.2);
    update();
}

void ImageCanvas::zoomOut()
{
    zoomUsed_ = true;
    transform_.zoomAt({width() / 2.0, height() / 2.0}, 1.0 / 1.2);
    update();
}

void ImageCanvas::zoomAt(const QPointF &position, double factor)
{
    if (factor > 0.0 && factor != 1.0) {
        zoomUsed_ = true;
    }
    transform_.zoomAt({position.x(), position.y()}, factor);
    update();
}

void ImageCanvas::rotateBy(int degrees)
{
    rotationDegrees_ = (rotationDegrees_ + degrees) % 360;
    if (rotationDegrees_ < 0) {
        rotationDegrees_ += 360;
    }
    const QSize displayed = displaySize();
    transform_.setImageSize({static_cast<double>(displayed.width()),
                             static_cast<double>(displayed.height())});
    update();
}

void ImageCanvas::flipHorizontal()
{
    flippedHorizontal_ = !flippedHorizontal_;
    update();
}

void ImageCanvas::flipVertical()
{
    flippedVertical_ = !flippedVertical_;
    update();
}

void ImageCanvas::setCommandDispatcher(
    std::function<void(ketupaview::ViewerCommand, std::optional<QPointF>)> dispatcher)
{
    commandDispatcher_ = std::move(dispatcher);
}

void ImageCanvas::setSystemMoveHandler(std::function<bool()> handler)
{
    systemMoveHandler_ = std::move(handler);
}

void ImageCanvas::setMouseActions(QMap<int, ketupaview::MouseAction> actions)
{
    mouseActions_ = std::move(actions);
}

void ImageCanvas::setMoveWindowByDraggingImage(bool enabled) noexcept
{
    moveWindowByDraggingImage_ = enabled;
}

void ImageCanvas::setEnableImagePanningAfterZoom(bool enabled) noexcept
{
    enableImagePanningAfterZoom_ = enabled;
}

void ImageCanvas::setImageInformationOverlay(
    QString text, bool visible, ketupaview::ImageInformationPosition position,
    int backgroundOpacityPercent, int topInset)
{
    backgroundOpacityPercent = std::clamp(backgroundOpacityPercent, 0, 100);
    topInset = std::max(0, topInset);
    if (imageInformationText_ == text && showImageInformationOverlay_ == visible &&
        imageInformationPosition_ == position &&
        imageInformationOverlayOpacityPercent_ == backgroundOpacityPercent &&
        imageInformationOverlayTopInset_ == topInset) {
        return;
    }
    imageInformationText_ = std::move(text);
    showImageInformationOverlay_ = visible;
    imageInformationPosition_ = position;
    imageInformationOverlayOpacityPercent_ = backgroundOpacityPercent;
    imageInformationOverlayTopInset_ = topInset;
    update();
}

void ImageCanvas::setImageInformationTheme(const ketupaview::ui::themes::OverlayBoxTheme &theme)
{
    if (theme == imageInformationTheme_) {
        return;
    }
    imageInformationTheme_ = theme;
    if (showImageInformationOverlay_) {
        update();
    }
}

void ImageCanvas::setScalingMode(ketupaview::ImageScalingMode mode) noexcept
{
    scalingMode_ = mode;
    scaledImages_->invalidate();
    update();
}

void ImageCanvas::setPlaceholderMessage(QString message)
{
    if (placeholderMessage_ == message) {
        return;
    }
    placeholderMessage_ = std::move(message);
    update();
}

void ImageCanvas::setWarningOverlayMessage(QString message)
{
    if (warningOverlayMessage_ == message) {
        return;
    }
    warningOverlayMessage_ = std::move(message);
    update();
}

QString ImageCanvas::warningOverlayMessage() const
{
    return warningOverlayMessage_;
}

void ImageCanvas::setAppearanceMode(ketupaview::AppearanceMode mode) noexcept
{
    if (appearanceMode_ == mode) {
        return;
    }
    appearanceMode_ = mode;
    update();
}

void ImageCanvas::setBackgroundColor(const QColor &color)
{
    if (color.isValid()) {
        backgroundColor_ = color;
        update();
    }
}

bool ImageCanvas::hasImage() const noexcept
{
    return !image_.isNull();
}

QSize ImageCanvas::imageSize() const noexcept
{
    return image_.size();
}

QSize ImageCanvas::displaySize() const noexcept
{
    if (rotationDegrees_ % 180 == 0) {
        return image_.size();
    }
    return QSize(image_.height(), image_.width());
}

double ImageCanvas::zoomScale() const noexcept
{
    return transform_.scale();
}

QImage ImageCanvas::currentImage() const
{
    return image_;
}

int ImageCanvas::scaledImageCacheCostKiB() const noexcept
{
    return scaledImages_->cacheCostKiB();
}

int ImageCanvas::highQualityRescaleCount() const noexcept
{
    return scaledImages_->rescaleCount();
}

QSize ImageCanvas::lastHighQualityRescaleSize() const noexcept
{
    return scaledImages_->lastRescaleSize();
}

void ImageCanvas::setScaledImageCacheMaximumCostKiB(int costKiB)
{
    scaledImages_->setMaximumCostKiB(costKiB);
}

QSize ImageCanvas::highQualityTargetSize() const
{
    // Animation frames replace the pixels many times per second; an exact
    // full-resolution smooth downscale per frame would block the GUI thread,
    // so playback uses painter smoothing instead.
    if (image_.isNull() || scalingMode_ != ketupaview::ImageScalingMode::HighQuality ||
        animationPlayer_->isPlaying()) {
        return {};
    }
    const double deviceScale = transform_.scale() * devicePixelRatioF();
    if (deviceScale >= 1.0) {
        return {};
    }
    return {std::max(1, qRound(image_.width() * deviceScale)),
            std::max(1, qRound(image_.height() * deviceScale))};
}

void ImageCanvas::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)
    const bool tracePaint = ketupaview::ui::NavigationPerformance::enabled();
    const qint64 paintStartedNs = tracePaint
                                      ? ketupaview::ui::NavigationPerformance::nowNs()
                                      : 0;
    QPainter painter(this);
    painter.fillRect(rect(), backgroundColor_);
    if (image_.isNull()) {
        painter.setPen(palette().color(QPalette::WindowText));
        painter.drawText(rect(), Qt::AlignCenter, placeholderMessage_);
    } else {
        const ketupaview::Point origin = transform_.origin();
        const double scale = transform_.scale();
        const QSize displayed = displaySize();
        // Work in device pixels: at 150% or 200% display scaling a logical-size
        // result would be upscaled again by Qt and look soft.
        const double deviceScale = scale * devicePixelRatioF();
        const QSize targetSize = highQualityTargetSize();
        const bool highQualityDownscale = targetSize.isValid();
        const QImage *drawImage = &image_;
        if (highQualityDownscale) {
            drawImage = &scaledImages_->imageFor(targetSize, firstPaintOperationId_);
        }
        // Scale from the drawn image's pixels to logical widget pixels. For an
        // exact high-quality image this maps one image pixel to one device pixel.
        const double drawScale = highQualityDownscale
            ? scale * static_cast<double>(image_.width()) / drawImage->width()
            : scale;
        const bool exactDevicePixels =
            std::abs(drawScale * devicePixelRatioF() - 1.0) < 1e-6;
        painter.setRenderHint(
            QPainter::SmoothPixmapTransform,
            highQualityDownscale ? !exactDevicePixels
                                 : scalingMode_ != ketupaview::ImageScalingMode::Fast &&
                                       std::abs(deviceScale - 1.0) > 1e-6);
        painter.save();
        // Transform around the displayed image center so quarter turns keep the same origin geometry.
        painter.translate(origin.x + displayed.width() * scale / 2.0,
                          origin.y + displayed.height() * scale / 2.0);
        painter.rotate(rotationDegrees_);
        painter.scale(drawScale * (flippedHorizontal_ ? -1.0 : 1.0),
                      drawScale * (flippedVertical_ ? -1.0 : 1.0));
        painter.drawImage(QPointF(-drawImage->width() / 2.0, -drawImage->height() / 2.0),
                          *drawImage);
        painter.restore();

        if (showImageInformationOverlay_) {
            ketupaview::ui::detail::paintImageInformationOverlay(
                painter, rect(), font(), imageInformationText_, imageInformationPosition_,
                imageInformationOverlayOpacityPercent_, imageInformationOverlayTopInset_,
                appearanceMode_, imageInformationTheme_);
        }
    }
    ketupaview::ui::detail::paintImageWarningOverlay(painter, rect(), font(),
                                                     warningOverlayMessage_, appearanceMode_);
    if (!image_.isNull() && firstPaintOperationId_ != 0) {
        ketupaview::ui::NavigationPerformance::instant(
            firstPaintOperationId_, ketupaview::ui::NavigationPerfStage::CanvasViewportWidth,
            width());
        ketupaview::ui::NavigationPerformance::instant(
            firstPaintOperationId_, ketupaview::ui::NavigationPerfStage::CanvasViewportHeight,
            height());
        ketupaview::ui::NavigationPerformance::record(
            firstPaintOperationId_, ketupaview::ui::NavigationPerfStage::CanvasPaint,
            paintStartedNs, image_.sizeInBytes(), true);
        ketupaview::ui::NavigationPerformance::record(
            firstPaintOperationId_, ketupaview::ui::NavigationPerfStage::FirstPaint,
            imageSetTimestampNs_);
        firstPaintOperationId_ = 0;
        imageSetTimestampNs_ = 0;
    }
}

void ImageCanvas::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    transform_.setViewportSize({static_cast<double>(event->size().width()),
                                static_cast<double>(event->size().height())});
    update();
}

void ImageCanvas::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::BackButton || event->button() == Qt::ForwardButton) {
        (void)performMouseAction(event->button() == Qt::BackButton
                                     ? ketupaview::MouseInput::BackButton
                                     : ketupaview::MouseInput::ForwardButton,
                                 event->position());
        event->accept();
        return;
    }

    if (event->button() == Qt::LeftButton) {
        dragStartGlobalPosition_ = event->globalPosition();
        dragStartWindowPosition_ = window()->pos();
        const ketupaview::MouseInput sideInput =
            ketupaview::ui::leftClickInput(event->position().x(), width());
        if (performMouseAction(sideInput, event->position())) {
            event->accept();
            return;
        }
    } else if (event->button() == Qt::MiddleButton) {
        if (performMouseAction(ketupaview::MouseInput::MiddleButton, event->position())) {
            event->accept();
            return;
        }
    } else if (event->button() == Qt::RightButton) {
        if (performMouseAction(ketupaview::MouseInput::RightButton, event->position())) {
            event->accept();
            return;
        }
    }
    if (image_.isNull() || event->button() != Qt::LeftButton) {
        if (image_.isNull() && event->button() == Qt::LeftButton &&
            moveWindowByDraggingImage_) {
            if (startSystemWindowMove()) {
                event->accept();
                return;
            }
            draggingButton_ = Qt::LeftButton;
            dragging_ = true;
            movingWindow_ = true;
            setCursor(Qt::ClosedHandCursor);
            event->accept();
            return;
        }
        QWidget::mousePressEvent(event);
        return;
    }
    if (performMouseAction(ketupaview::MouseInput::LeftButton, event->position())) {
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void ImageCanvas::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() == Qt::BackButton || event->button() == Qt::ForwardButton) {
        (void)performMouseAction(event->button() == Qt::BackButton
                                     ? ketupaview::MouseInput::BackButton
                                     : ketupaview::MouseInput::ForwardButton,
                                 event->position());
        event->accept();
        return;
    }

    dragging_ = false;
    movingWindow_ = false;
    // OpenHandCursor could persist over child controls and fail to return to the arrow.
    // Keep the normal cursor until those cursor transitions are handled explicitly.
    setCursor(Qt::ArrowCursor);
    if (performMouseAction(ketupaview::MouseInput::DoubleClick, event->position())) {
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}

void ImageCanvas::mouseMoveEvent(QMouseEvent *event)
{
    if (!dragging_) {
        QWidget::mouseMoveEvent(event);
        return;
    }
    if (movingWindow_) {
        window()->move(dragStartWindowPosition_ +
                       (event->globalPosition() - dragStartGlobalPosition_).toPoint());
        event->accept();
        return;
    }
    const QPointF delta = event->position() - lastMousePosition_;
    transform_.panBy({delta.x(), delta.y()});
    lastMousePosition_ = event->position();
    update();
    event->accept();
}

void ImageCanvas::mouseReleaseEvent(QMouseEvent *event)
{
    if (dragging_ && event->button() == draggingButton_) {
        dragging_ = false;
        movingWindow_ = false;
        setCursor(Qt::ArrowCursor);
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void ImageCanvas::wheelEvent(QWheelEvent *event)
{
    if (image_.isNull() || event->angleDelta().y() == 0) {
        QWidget::wheelEvent(event);
        return;
    }
    const QPointF position = event->position();
    const ketupaview::MouseInput input = event->angleDelta().y() > 0
                                            ? ketupaview::MouseInput::WheelUp
                                            : ketupaview::MouseInput::WheelDown;
    if (performMouseAction(input, position)) {
        event->accept();
        return;
    }
    QWidget::wheelEvent(event);
}

bool ImageCanvas::performMouseAction(ketupaview::MouseInput input, const QPointF &position)
{
    const auto mapping = mouseActions_.constFind(static_cast<int>(input));
    const ketupaview::MouseAction action = mapping == mouseActions_.cend()
                                              ? ketupaview::MouseAction::None
                                              : mapping.value();
    if (action == ketupaview::MouseAction::None) {
        return false;
    }
    if (action == ketupaview::MouseAction::Pan) {
        if (image_.isNull()) {
            return false;
        }
        const std::optional<Qt::MouseButton> dragButton = ketupaview::ui::panDragButton(input);
        if (!dragButton) {
            return false;
        }
        draggingButton_ = *dragButton;
        movingWindow_ = moveWindowByDraggingImage_ && draggingButton_ == Qt::LeftButton &&
                        !(enableImagePanningAfterZoom_ && zoomUsed_);
        if (movingWindow_ && startSystemWindowMove()) {
            movingWindow_ = false;
            dragging_ = false;
            return true;
        }
        dragging_ = true;
        lastMousePosition_ = position;
        setCursor(Qt::ClosedHandCursor);
        return true;
    }

    if (!commandDispatcher_) {
        return false;
    }
    const std::optional<ketupaview::ViewerCommand> command =
        ketupaview::ui::viewerCommandForMouseAction(action);
    if (!command) {
        return false;
    }
    commandDispatcher_(*command, position);
    return true;
}

bool ImageCanvas::startSystemWindowMove()
{
    if (systemMoveHandler_) {
        return systemMoveHandler_();
    }
    QWidget *topLevel = window();
    QWindow *handle = topLevel != nullptr ? topLevel->windowHandle() : nullptr;
    return handle != nullptr && handle->startSystemMove();
}
