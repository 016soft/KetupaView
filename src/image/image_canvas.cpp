#include "image_canvas.h"

#include "image_animation.h"
#include "scaled_image_provider.h"

#include <QMouseEvent>
#include <QPainter>
#include <QResizeEvent>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <utility>

ImageCanvas::ImageCanvas(QWidget *parent)
    : QWidget(parent)
    , mouse_(*this,
             {.hasImage = [this] { return !image_.isNull(); },
              .zoomUsed = [this] { return zoomUsed_; },
              .showingVideoFrames = [this] { return videoFramesActive_; },
              .childWidgetAt =
                  [this](QPointF position) { return childAt(position.toPoint()) != nullptr; },
              .panBy =
                  [this](QPointF delta) {
                      transform_.panBy({delta.x(), delta.y()});
                      update();
                  }})
{
    setMinimumSize(160, 120);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setAutoFillBackground(true);
    backgroundColor_ = palette().color(QPalette::Window);
    placeholderMessage_ = tr("Open an image to begin");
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

void ImageCanvas::applyPreferences(const ketupaview::ViewerPreferences &preferences,
                                   const QColor &themeBackground)
{
    setAppearanceMode(preferences.appearanceMode);
    setScaledImageCacheMaximumCostKiB(ketupaview::splitCacheBudget(preferences).scaledImagesKiB);
    setMouseActions(preferences.mouseActions);
    setMoveWindowByDraggingImage(preferences.moveWindowByDraggingImage);
    setPauseVideoOnClick(preferences.pauseVideoOnClick);
    setEnableImagePanningAfterZoom(preferences.enableImagePanningAfterZoom);
    setScalingMode(preferences.imageScalingMode);
    const QColor customBackground(preferences.backgroundColor);
    setBackgroundColor(preferences.useCustomCanvasBackgroundColor && customBackground.isValid()
                           ? customBackground
                           : themeBackground);
}

void ImageCanvas::setImage(QImage image,
                           ketupaview::ui::NavigationOperationId operationId,
                           QString scaledCacheIdentity, QSize fullSize)
{
    animationPlayer_->stop();
    videoFramesActive_ = false;
    awaitingVideoFrame_ = false;
    zoomUsed_ = false;
    image_ = std::move(image);
    reducedImage_.reset(image_.size(), fullSize);
    scaledCacheIdentity_ = std::move(scaledCacheIdentity);
    setScaledCacheIdentityForPixels();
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
    updateDisplayedImageSize();
    transform_.setViewportSize({static_cast<double>(width()), static_cast<double>(height())});
    transform_.fitToViewport();
    setCursor(Qt::ArrowCursor);
    update();
}

void ImageCanvas::setScaledCacheIdentityForPixels()
{
    // A reduced and a sharper decode of one image scale to different pixels.
    scaledImages_->setCacheIdentity(
        scaledCacheIdentity_.isEmpty() || !showsReducedImage()
            ? scaledCacheIdentity_
            : scaledCacheIdentity_ + QStringLiteral("@%1x%2").arg(image_.width()).arg(
                                         image_.height()));
}

void ImageCanvas::setSharperImageHandler(std::function<void(QSize)> handler)
{
    sharperImageHandler_ = std::move(handler);
}

void ImageCanvas::setSharperImage(QImage image)
{
    if (image.isNull() || image_.isNull() || videoFramesActive_ ||
        animationPlayer_->isPlaying() || image.width() <= image_.width()) {
        return;
    }
    image_ = std::move(image);
    const auto waiters = reducedImage_.sharpened(image_.size());
    setScaledCacheIdentityForPixels();
    scaledImages_->setSource(image_);
    for (const auto &use : waiters) {
        use(image_);
    }
    update();
}

void ImageCanvas::withFullImage(std::function<void(const QImage &)> use)
{
    if (!showsReducedImage() || !sharperImageHandler_) {
        use(image_);
        return;
    }
    if (reducedImage_.waitForFullImage(std::move(use))) {
        queueSharperImageRequest({});
    }
}

void ImageCanvas::queueSharperImageRequest(QSize requiredSize)
{
    // Not from inside paintEvent: the handler starts a decode and may
    // touch other widgets.
    QMetaObject::invokeMethod(
        this,
        [this, requiredSize] {
            if (sharperImageHandler_ && showsReducedImage()) {
                sharperImageHandler_(requiredSize);
            }
        },
        Qt::QueuedConnection);
}

void ImageCanvas::requestSharperImageIfNeeded()
{
    if (!showsReducedImage() || !sharperImageHandler_ || videoFramesActive_ ||
        animationPlayer_->isPlaying()) {
        return;
    }
    if (const auto required = reducedImage_.sharperSizeNeeded(transform_.scale() *
                                                              devicePixelRatioF())) {
        queueSharperImageRequest(*required);
    }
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
    const bool sizeChanged = image.size() != logicalSize();
    image_ = std::move(image);
    reducedImage_.reset(image_.size(), {});
    if (sizeChanged) {
        updateDisplayedImageSize();
    }
    scaledImages_->setSource(image_);
    update();
}

void ImageCanvas::awaitVideoFrame()
{
    if (!awaitingVideoFrame_) {
        awaitingVideoFrame_ = true;
        update();
    }
}

bool ImageCanvas::awaitingVideoFrame() const noexcept
{
    return awaitingVideoFrame_;
}

void ImageCanvas::setVideoFrame(QImage frame)
{
    awaitingVideoFrame_ = false;
    if (!videoFramesActive_) {
        videoFramesActive_ = true;
        // Frames have no stable identity for the retained scaled-image cache.
        scaledImages_->setCacheIdentity({});
    }
    setImageFrame(std::move(frame));
}

void ImageCanvas::stopVideoFrames()
{
    if (videoFramesActive_) {
        videoFramesActive_ = false;
        // The last frame becomes a still image again and may be rescaled exactly.
        scaledImages_->invalidate();
        update();
    }
}

void ImageCanvas::setVideoClickHandler(std::function<void()> handler)
{
    mouse_.setVideoClickHandler(std::move(handler));
}

void ImageCanvas::setPauseVideoOnClick(bool enabled) noexcept
{
    mouse_.setPauseVideoOnClick(enabled);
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
    updateDisplayedImageSize();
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
    mouse_.setCommandDispatcher(std::move(dispatcher));
}

void ImageCanvas::setSystemMoveHandler(std::function<bool()> handler)
{
    mouse_.setSystemMoveHandler(std::move(handler));
}

void ImageCanvas::setMouseActions(QMap<int, ketupaview::MouseAction> actions)
{
    mouse_.setMouseActions(std::move(actions));
}

void ImageCanvas::setMoveWindowByDraggingImage(bool enabled) noexcept
{
    mouse_.setMoveWindowByDraggingImage(enabled);
}

void ImageCanvas::setEnableImagePanningAfterZoom(bool enabled) noexcept
{
    mouse_.setEnableImagePanningAfterZoom(enabled);
}

void ImageCanvas::setImageInformationOverlay(
    QString text, bool visible, ketupaview::ImageInformationPosition position,
    int backgroundOpacityPercent, int topInset)
{
    if (overlays_.setInformation(std::move(text), visible, position, backgroundOpacityPercent,
                                 topInset)) {
        update();
    }
}

void ImageCanvas::setImageInformationTheme(const ketupaview::ui::themes::OverlayBoxTheme &theme)
{
    if (overlays_.setInformationTheme(theme)) {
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
    if (overlays_.setWarningMessage(std::move(message))) {
        update();
    }
}

QString ImageCanvas::warningOverlayMessage() const
{
    return overlays_.warningMessage();
}

void ImageCanvas::setAppearanceMode(ketupaview::AppearanceMode mode) noexcept
{
    if (overlays_.setAppearanceMode(mode)) {
        update();
    }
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
    return logicalSize();
}

QSize ImageCanvas::displaySize() const noexcept
{
    if (rotationDegrees_ % 180 == 0) {
        return logicalSize();
    }
    return logicalSize().transposed();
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

void ImageCanvas::updateDisplayedImageSize()
{
    const QSize displayed = displaySize();
    transform_.setImageSize({static_cast<double>(displayed.width()),
                             static_cast<double>(displayed.height())});
}

QSize ImageCanvas::highQualityTargetSize() const
{
    // Animation and video frames replace the pixels many times per second; an exact
    // full-resolution smooth downscale per frame would block the GUI thread,
    // so playback uses painter smoothing instead.
    if (image_.isNull() || scalingMode_ != ketupaview::ImageScalingMode::HighQuality ||
        animationPlayer_->isPlaying() || videoFramesActive_) {
        return {};
    }
    // Device pixels per full-image pixel; a reduced image has fewer pixels,
    // so it is downscaled less (or drawn directly when it has too few).
    const double deviceScale = transform_.scale() * devicePixelRatioF();
    if (deviceScale * logicalSize().width() >= image_.width()) {
        return {};
    }
    return {std::max(1, qRound(logicalSize().width() * deviceScale)),
            std::max(1, qRound(logicalSize().height() * deviceScale))};
}

void ImageCanvas::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)
    const qint64 paintStartedNs = ketupaview::ui::NavigationPerformance::enabled()
                                      ? ketupaview::ui::NavigationPerformance::nowNs()
                                      : 0;
    QPainter painter(this);
    painter.fillRect(rect(), backgroundColor_);
    if (image_.isNull()) {
        painter.setPen(palette().color(QPalette::WindowText));
        painter.drawText(rect(), Qt::AlignCenter, placeholderMessage_);
    } else if (!awaitingVideoFrame_) {
        paintImage(painter);
        overlays_.paintInformation(painter, rect(), font());
        requestSharperImageIfNeeded();
    }
    overlays_.paintWarning(painter, rect(), font());
    if (!image_.isNull() && firstPaintOperationId_ != 0) {
        recordFirstPaint(paintStartedNs);
    }
}

void ImageCanvas::paintImage(QPainter &painter)
{
    const ketupaview::Point origin = transform_.origin();
    const double scale = transform_.scale();
    const QSize displayed = displaySize();
    // Work in device pixels: at 150% or 200% display scaling a logical-size
    // result would be upscaled again by Qt and look soft.
    const QSize targetSize = highQualityTargetSize();
    const bool highQualityDownscale = targetSize.isValid();
    const QImage &drawImage = highQualityDownscale
                                  ? scaledImages_->imageFor(targetSize, firstPaintOperationId_)
                                  : image_;
    // Scale from the drawn image's pixels to logical widget pixels. For an
    // exact high-quality image this maps one image pixel to one device pixel.
    // The full image's width, which a reduced image_ is drawn at.
    const double drawScale =
        scale * static_cast<double>(logicalSize().width()) / drawImage.width();
    const bool exactDevicePixels = std::abs(drawScale * devicePixelRatioF() - 1.0) < 1e-6;
    painter.setRenderHint(QPainter::SmoothPixmapTransform,
                          highQualityDownscale
                              ? !exactDevicePixels
                              : scalingMode_ != ketupaview::ImageScalingMode::Fast &&
                                    !exactDevicePixels);
    painter.save();
    // Transform around the displayed image center so quarter turns keep the same origin geometry.
    painter.translate(origin.x + displayed.width() * scale / 2.0,
                      origin.y + displayed.height() * scale / 2.0);
    painter.rotate(rotationDegrees_);
    painter.scale(drawScale * (flippedHorizontal_ ? -1.0 : 1.0),
                  drawScale * (flippedVertical_ ? -1.0 : 1.0));
    painter.drawImage(QPointF(-drawImage.width() / 2.0, -drawImage.height() / 2.0), drawImage);
    painter.restore();
}

void ImageCanvas::recordFirstPaint(qint64 paintStartedNs)
{
    using ketupaview::ui::NavigationPerformance;
    using ketupaview::ui::NavigationPerfStage;
    NavigationPerformance::instant(firstPaintOperationId_,
                                   NavigationPerfStage::CanvasViewportWidth, width());
    NavigationPerformance::instant(firstPaintOperationId_,
                                   NavigationPerfStage::CanvasViewportHeight, height());
    NavigationPerformance::record(firstPaintOperationId_, NavigationPerfStage::CanvasPaint,
                                  paintStartedNs, image_.sizeInBytes(), true);
    NavigationPerformance::record(firstPaintOperationId_, NavigationPerfStage::FirstPaint,
                                  imageSetTimestampNs_);
    firstPaintOperationId_ = 0;
    imageSetTimestampNs_ = 0;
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
    if (mouse_.press(*event)) {
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void ImageCanvas::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (mouse_.doubleClick(*event)) {
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}

void ImageCanvas::mouseMoveEvent(QMouseEvent *event)
{
    if (mouse_.move(*event)) {
        event->accept();
        return;
    }
    QWidget::mouseMoveEvent(event);
}

void ImageCanvas::mouseReleaseEvent(QMouseEvent *event)
{
    if (mouse_.release(*event)) {
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void ImageCanvas::wheelEvent(QWheelEvent *event)
{
    if (mouse_.wheel(*event)) {
        event->accept();
        return;
    }
    QWidget::wheelEvent(event);
}
