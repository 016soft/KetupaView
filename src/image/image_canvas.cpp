#include "image_canvas.h"

#include "image_animation.h"
#include "image_information_overlay.h"
#include "ui/application_theme.h"

#include <QFontMetrics>
#include <QMouseEvent>
#include <QPainter>
#include <QTimer>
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
    scaledImageCacheEnabled_ = qEnvironmentVariableIntValue(
                                   "KETUPAVIEW_PERF_DISABLE_SCALED_IMAGE_CACHE") != 1;
    highQualityRescaleTimer_ = new QTimer(this);
    highQualityRescaleTimer_->setSingleShot(true);
    highQualityRescaleTimer_->setInterval(HighQualityRescaleSettleMs);
    connect(highQualityRescaleTimer_, &QTimer::timeout, this,
            &ImageCanvas::refineHighQualityImage);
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
    scaledCacheIdentity_ = std::move(scaledCacheIdentity);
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
    scaledImageCache_ = {};
    scaledImageCacheSize_ = {};
    highQualityRescaleTimer_->stop();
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
    scaledCacheIdentity_.clear();
    return animationPlayer_->startFromFile(filePath, format);
}

bool ImageCanvas::startAnimation(QByteArray imageData, const QByteArray &format)
{
    zoomUsed_ = false;
    scaledCacheIdentity_.clear();
    return animationPlayer_->startFromData(std::move(imageData), format);
}

#ifdef KETUPAVIEW_HAS_WEBP
bool ImageCanvas::startWebPAnimation(QByteArray imageData)
{
    zoomUsed_ = false;
    scaledCacheIdentity_.clear();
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
    scaledImageCache_ = {};
    scaledImageCacheSize_ = {};
    highQualityRescaleTimer_->stop();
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

void ImageCanvas::setScalingMode(ketupaview::ImageScalingMode mode) noexcept
{
    scalingMode_ = mode;
    scaledImageCache_ = {};
    scaledImageCacheSize_ = {};
    highQualityRescaleTimer_->stop();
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
    return scaledImagesBySource_.totalCost();
}

int ImageCanvas::highQualityRescaleCount() const noexcept
{
    return highQualityRescaleCount_;
}

QSize ImageCanvas::lastHighQualityRescaleSize() const noexcept
{
    return lastHighQualityRescaleSize_;
}

void ImageCanvas::setScaledImageCacheMaximumCostKiB(int costKiB)
{
    scaledImagesBySource_.setMaxCost(std::max(0, costKiB));
}

QSize ImageCanvas::highQualityTargetSize() const
{
    if (image_.isNull() || scalingMode_ != ketupaview::ImageScalingMode::HighQuality) {
        return {};
    }
    const double deviceScale = transform_.scale() * devicePixelRatioF();
    if (deviceScale >= 1.0) {
        return {};
    }
    return {std::max(1, qRound(image_.width() * deviceScale)),
            std::max(1, qRound(image_.height() * deviceScale))};
}

QString ImageCanvas::scaledImageCacheKey(const QSize &targetSize) const
{
    if (!scaledImageCacheEnabled_ || scaledCacheIdentity_.isEmpty()) {
        return {};
    }
    QString cacheKey = scaledCacheIdentity_;
    cacheKey.append(QChar(0));
    cacheKey.append(QString::number(targetSize.width()));
    cacheKey.append(QLatin1Char('x'));
    cacheKey.append(QString::number(targetSize.height()));
    cacheKey.append(QChar(0));
    cacheKey.append(QString::number(static_cast<int>(scalingMode_)));
    return cacheKey;
}

bool ImageCanvas::takeCachedScaledImage(const QSize &targetSize)
{
    const QString cacheKey = scaledImageCacheKey(targetSize);
    if (cacheKey.isEmpty()) {
        return false;
    }
    QImage *cached = scaledImagesBySource_.object(cacheKey);
    if (cached == nullptr) {
        return false;
    }
    if (ketupaview::ui::NavigationPerformance::enabled()) {
        ketupaview::ui::NavigationPerformance::instant(
            firstPaintOperationId_, ketupaview::ui::NavigationPerfStage::ScaledImageCacheHit,
            cached->sizeInBytes());
    }
    scaledImageCache_ = *cached;
    scaledImageCacheSize_ = targetSize;
    return true;
}

void ImageCanvas::renderHighQualityImage(const QSize &targetSize)
{
    const QString cacheKey = scaledImageCacheKey(targetSize);
    const bool trace = ketupaview::ui::NavigationPerformance::enabled();
    const qint64 scaleStarted = trace ? ketupaview::ui::NavigationPerformance::nowNs() : 0;
    if (trace && !cacheKey.isEmpty()) {
        ketupaview::ui::NavigationPerformance::instant(
            firstPaintOperationId_, ketupaview::ui::NavigationPerfStage::ScaledImageCacheMiss);
    }
    scaledImageCache_ = image_.scaled(targetSize, Qt::IgnoreAspectRatio,
                                      Qt::SmoothTransformation);
    scaledImageCacheSize_ = targetSize;
    ++highQualityRescaleCount_;
    lastHighQualityRescaleSize_ = targetSize;
    if (trace) {
        ketupaview::ui::NavigationPerformance::record(
            firstPaintOperationId_, ketupaview::ui::NavigationPerfStage::ScaledImageScale,
            scaleStarted, scaledImageCache_.sizeInBytes());
    }
    if (cacheKey.isEmpty()) {
        return;
    }
    const qint64 costKiB = (scaledImageCache_.sizeInBytes() + 1023) / 1024;
    if (costKiB > 0 && costKiB <= scaledImagesBySource_.maxCost()) {
        scaledImagesBySource_.insert(cacheKey, new QImage(scaledImageCache_),
                                     static_cast<int>(costKiB));
    }
}

void ImageCanvas::refineHighQualityImage()
{
    const QSize targetSize = highQualityTargetSize();
    if (targetSize.isValid() && scaledImageCacheSize_ != targetSize &&
        !takeCachedScaledImage(targetSize)) {
        renderHighQualityImage(targetSize);
    }
    update();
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
            if (scaledImageCache_.isNull() || scaledImageCacheSize_ != targetSize) {
                if (!takeCachedScaledImage(targetSize)) {
                    if (scaledImageCache_.isNull()) {
                        // A newly shown image renders at full quality immediately.
                        renderHighQualityImage(targetSize);
                    } else {
                        // During zoom or resize, keep drawing the previous scaled
                        // image and refine once the size has settled. Only a new
                        // size restarts the quiet period; plain repaints do not.
                        if (pendingHighQualitySize_ != targetSize ||
                            !highQualityRescaleTimer_->isActive()) {
                            pendingHighQualitySize_ = targetSize;
                            highQualityRescaleTimer_->start();
                        }
                    }
                }
            }
            drawImage = &scaledImageCache_;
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
                appearanceMode_);
        }
    }
    paintWarningOverlay(painter);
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

void ImageCanvas::paintWarningOverlay(QPainter &painter) const
{
    if (warningOverlayMessage_.isEmpty() || width() <= 0 || height() <= 0) {
        return;
    }

    const ketupaview::ui::ThemeColors colors = ketupaview::ui::themeColors(appearanceMode_);
    const int panelWidth = std::min(640, std::max(1, width() - 32));
    const int padding = panelWidth < 260 ? 12 : 20;
    const int iconSize = std::min(32, std::max(20, panelWidth / 5));
    const int iconTextGap = 14;
    const int textWidth = std::max(1, panelWidth - 2 * padding - iconSize - iconTextGap);
    const QFontMetrics metrics(font());
    const QRect measuredText = metrics.boundingRect(
        QRect(0, 0, textWidth, std::max(1, height() - 2 * padding)),
        Qt::TextWordWrap | Qt::AlignLeft, warningOverlayMessage_);
    const int contentHeight = std::max(iconSize, measuredText.height());
    const int panelHeight = std::min(height() - 16, contentHeight + 2 * padding);
    const QRect panelRect((width() - panelWidth) / 2, (height() - panelHeight) / 2,
                          panelWidth, panelHeight);

    QColor panelColor = colors.surface;
    panelColor.setAlpha(248);
    painter.save();
    painter.setPen(QPen(colors.border, 1));
    painter.setBrush(panelColor);
    painter.drawRoundedRect(panelRect, 10, 10);

    const int iconX = panelRect.left() + padding;
    const int iconY = panelRect.center().y() - iconSize / 2;
    const QPointF top(iconX + iconSize / 2.0, iconY + 1.0);
    const QPointF bottomLeft(iconX + 1.0, iconY + iconSize - 1.0);
    const QPointF bottomRight(iconX + iconSize - 1.0, iconY + iconSize - 1.0);
    QPolygonF warningTriangle;
    warningTriangle << top << bottomRight << bottomLeft;
    painter.setPen(QPen(QColor(QStringLiteral("#B87900")), 1.2));
    painter.setBrush(QColor(QStringLiteral("#F5C451")));
    painter.drawPolygon(warningTriangle);
    painter.setPen(QPen(QColor(QStringLiteral("#29251C")), 2.2, Qt::SolidLine,
                        Qt::RoundCap));
    painter.drawLine(QPointF(iconX + iconSize / 2.0, iconY + iconSize * 0.34),
                     QPointF(iconX + iconSize / 2.0, iconY + iconSize * 0.59));
    painter.setBrush(QColor(QStringLiteral("#29251C")));
    painter.setPen(Qt::NoPen);
    painter.drawEllipse(QPointF(iconX + iconSize / 2.0, iconY + iconSize * 0.73), 1.5, 1.5);

    const QRect textRect(panelRect.left() + padding + iconSize + iconTextGap,
                         panelRect.top() + padding,
                         textWidth, std::max(1, panelRect.height() - 2 * padding));
    painter.setPen(colors.text);
    painter.drawText(textRect, Qt::AlignVCenter | Qt::TextWordWrap,
                     warningOverlayMessage_);
    painter.restore();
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
        const double sideWidth = width() * 0.12;
        const ketupaview::MouseInput sideInput = event->position().x() < sideWidth
                                                   ? ketupaview::MouseInput::LeftSideClick
                                                   : (event->position().x() >= width() - sideWidth
                                                          ? ketupaview::MouseInput::RightSideClick
                                                          : ketupaview::MouseInput::LeftButton);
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
        switch (input) {
        case ketupaview::MouseInput::LeftButton:
        case ketupaview::MouseInput::LeftSideClick:
        case ketupaview::MouseInput::RightSideClick: draggingButton_ = Qt::LeftButton; break;
        case ketupaview::MouseInput::MiddleButton: draggingButton_ = Qt::MiddleButton; break;
        case ketupaview::MouseInput::RightButton: draggingButton_ = Qt::RightButton; break;
        case ketupaview::MouseInput::BackButton: draggingButton_ = Qt::BackButton; break;
        case ketupaview::MouseInput::ForwardButton: draggingButton_ = Qt::ForwardButton; break;
        case ketupaview::MouseInput::WheelUp:
        case ketupaview::MouseInput::WheelDown:
        case ketupaview::MouseInput::DoubleClick: return false;
        }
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
    ketupaview::ViewerCommand command;
    switch (action) {
    case ketupaview::MouseAction::OpenImage: command = ketupaview::ViewerCommand::OpenImage; break;
    case ketupaview::MouseAction::OpenFolder: command = ketupaview::ViewerCommand::OpenFolder; break;
    case ketupaview::MouseAction::PreviousPage: command = ketupaview::ViewerCommand::PreviousPage; break;
    case ketupaview::MouseAction::NextPage: command = ketupaview::ViewerCommand::NextPage; break;
    case ketupaview::MouseAction::PreviousCollection: command = ketupaview::ViewerCommand::PreviousCollection; break;
    case ketupaview::MouseAction::NextCollection: command = ketupaview::ViewerCommand::NextCollection; break;
    case ketupaview::MouseAction::ZoomIn: command = ketupaview::ViewerCommand::ZoomIn; break;
    case ketupaview::MouseAction::ZoomOut: command = ketupaview::ViewerCommand::ZoomOut; break;
    case ketupaview::MouseAction::FitToWindow: command = ketupaview::ViewerCommand::FitToWindow; break;
    case ketupaview::MouseAction::FitToWidth: command = ketupaview::ViewerCommand::FitToWidth; break;
    case ketupaview::MouseAction::ActualSize: command = ketupaview::ViewerCommand::ActualSize; break;
    case ketupaview::MouseAction::ToggleFullscreen: command = ketupaview::ViewerCommand::ToggleFullscreen; break;
    case ketupaview::MouseAction::RotateClockwise: command = ketupaview::ViewerCommand::RotateClockwise; break;
    case ketupaview::MouseAction::RotateCounterClockwise: command = ketupaview::ViewerCommand::RotateCounterClockwise; break;
    case ketupaview::MouseAction::FlipHorizontal: command = ketupaview::ViewerCommand::FlipHorizontal; break;
    case ketupaview::MouseAction::FlipVertical: command = ketupaview::ViewerCommand::FlipVertical; break;
    case ketupaview::MouseAction::None:
    case ketupaview::MouseAction::Pan:
        return false;
    }
    commandDispatcher_(command, position);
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
