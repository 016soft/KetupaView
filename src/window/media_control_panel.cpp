#include "media_control_panel.h"
#include "media_control_style.h"

#include <ketupaview/core/viewer_preferences.h>

#include <QEvent>
#include <QFrame>
#include <QCursor>
#include <QGraphicsOpacityEffect>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QSlider>
#include <QStyle>
#include <QStyleOptionSlider>
#include <QTimer>
#include <QToolButton>
#include <QTransform>
#include <QWidget>
#include <QWheelEvent>
#include <QVBoxLayout>

#include <algorithm>
#include <limits>
#include <utility>

using namespace ketupaview::ui::media_controls;

namespace {

class ImageSequenceSlider final : public QSlider {
public:
    explicit ImageSequenceSlider(QWidget *parent)
        : QSlider(Qt::Horizontal, parent)
    {
    }

protected:
    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton && minimum() < maximum()) {
            QStyleOptionSlider option;
            initStyleOption(&option);
            const QRect handleRect = style()->subControlRect(
                QStyle::CC_Slider, &option, QStyle::SC_SliderHandle, this);
            if (!handleRect.contains(event->pos())) {
                const QRect grooveRect = style()->subControlRect(
                    QStyle::CC_Slider, &option, QStyle::SC_SliderGroove, this);
                const int halfHandle = handleRect.width() / 2;
                const int minimumPosition = grooveRect.left() + halfHandle;
                const int maximumPosition = grooveRect.right() - halfHandle;
                const int positionSpan = maximumPosition - minimumPosition;
                if (positionSpan > 0) {
                    const int position = std::clamp(
                        event->pos().x() - minimumPosition, 0, positionSpan);
                    const int value = QStyle::sliderValueFromPosition(
                        minimum(), maximum(), position, positionSpan, option.upsideDown);
                    setSliderDown(true);
                    setValue(value);
                    setSliderDown(false);
                    event->accept();
                    return;
                }
            }
        }
        QSlider::mousePressEvent(event);
    }

    void wheelEvent(QWheelEvent *event) override
    {
        // Let the canvas handle wheel navigation instead of changing the seek position.
        event->ignore();
    }
};

} // namespace

MediaControlPanel::MediaControlPanel(QWidget *canvas, Callbacks callbacks)
    : QWidget(canvas)
    , canvas_(canvas)
    , callbacks_(std::move(callbacks))
{
    setObjectName(QStringLiteral("mediaControlPanel"));
    setAttribute(Qt::WA_StyledBackground);
    setMouseTracking(true);
    setFixedHeight(MediaControlStyle::PanelHeight);
    setStyleSheet(
        QString::fromLatin1(MediaControlStyle::PanelStyleTemplate)
            .arg(QString::fromLatin1(MediaControlStyle::PanelBackground))
            .arg(QString::fromLatin1(MediaControlStyle::PanelBorder))
            .arg(MediaControlStyle::PanelHeight / 2));
    navigationOpacityEffect_ = new QGraphicsOpacityEffect(this);
    navigationOpacityEffect_->setObjectName(QStringLiteral("mediaNavigationOpacityEffect"));
    setGraphicsEffect(navigationOpacityEffect_);
    navigationOpacityEffect_->setOpacity(opacityPercent_ / 100.0);

    hideTimer_ = new QTimer(this);
    hideTimer_->setObjectName(QStringLiteral("mediaControlHideTimer"));
    hideTimer_->setSingleShot(true);
    hideTimer_->setInterval(hideDelayMilliseconds_);
    connect(hideTimer_, &QTimer::timeout, this, [this] {
        if (!showNavigationControls_ || lockButton_->isChecked()) {
            return;
        }
        const QPoint pointer = canvas_->mapFromGlobal(QCursor::pos());
        if (geometry().contains(pointer)) {
            raiseControls();
        } else {
            hide();
        }
    });

    auto *outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(MediaControlStyle::PanelHorizontalPadding,
                                    MediaControlStyle::PanelVerticalPadding,
                                    MediaControlStyle::PanelHorizontalPadding,
                                    MediaControlStyle::PanelVerticalPadding);
    outerLayout->setSpacing(MediaControlStyle::CenterRowSpacing);
    videoBar_ = new VideoTransportBar(this, callbacks_.video);
    videoBar_->hide();
    outerLayout->addWidget(videoBar_);
    auto *layout = new QHBoxLayout();
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(MediaControlStyle::PanelItemSpacing);
    outerLayout->addLayout(layout);

    auto *centerLayout = new QVBoxLayout();
    centerLayout->setContentsMargins(0, 0, 0, 0);
    centerLayout->setSpacing(MediaControlStyle::CenterRowSpacing);

    scrubber_ = new ImageSequenceSlider(this);
    scrubber_->setObjectName(QStringLiteral("mediaImageScrubber"));
    scrubber_->setRange(0, 0);
    scrubber_->setTracking(true);
    scrubber_->setMinimumWidth(MediaControlStyle::ScrubberMinimumWidth);
    scrubber_->setMaximumWidth(MediaControlStyle::ScrubberMaximumWidth);
    scrubber_->setFixedHeight(MediaControlStyle::ScrubberHeight);
    scrubber_->setToolTip(tr("Click or drag to seek through images"));
    scrubber_->setStyleSheet(QString::fromLatin1(MediaControlStyle::ScrubberStyle));
    centerLayout->addWidget(scrubber_);

    auto *openImageButton = makeGlyphButton(this, QStringLiteral("mediaOpenImageButton"),
                                            tr("Open image"), ControlGlyph::OpenImage,
                                            MediaControlStyle::PrimaryButton);
    auto *openFolderButton = makeGlyphButton(this, QStringLiteral("mediaOpenFolderButton"),
                                             tr("Open folder"), ControlGlyph::OpenFolder,
                                             MediaControlStyle::PrimaryButton);
    auto *zoomOutButton = makeGlyphButton(this, QStringLiteral("mediaZoomOutButton"),
                                          tr("Zoom out"), ControlGlyph::ZoomOut);
    auto *zoomInButton = makeGlyphButton(this, QStringLiteral("mediaZoomInButton"),
                                         tr("Zoom in"), ControlGlyph::ZoomIn);
    auto *rotateLeftButton = makeButton(this, QStringLiteral("mediaRotateLeftButton"),
                                        tr("Rotate left"));
    auto *rotateRightButton = makeButton(this, QStringLiteral("mediaRotateRightButton"),
                                         tr("Rotate right"));
    rotateLeftButton->setIcon(rotationIcon(this, true));
    rotateRightButton->setIcon(rotationIcon(this, false));
    auto *previousButton = makeGlyphButton(this, QStringLiteral("mediaPreviousImageButton"),
                                           tr("Previous image"), ControlGlyph::Previous,
                                           MediaControlStyle::PrimaryButton);
    auto *nextButton = makeGlyphButton(this, QStringLiteral("mediaNextImageButton"),
                                       tr("Next image"), ControlGlyph::Next,
                                       MediaControlStyle::PrimaryButton);

    lockButton_ = makeGlyphButton(this, QStringLiteral("mediaControlLockButton"),
                                  tr("Keep controls visible"), ControlGlyph::Unlocked);
    lockButton_->setCheckable(true);
    connect(lockButton_, &QToolButton::toggled, this, [this](bool locked) {
        updateLockIcon(locked);
        if (locked) {
            hideTimer_->stop();
            show();
            raiseControls();
        } else {
            updatePointerPosition(canvas_->mapFromGlobal(QCursor::pos()));
        }
    });

    connect(openImageButton, &QToolButton::clicked, this,
            [this] { if (callbacks_.openImage) callbacks_.openImage(); });
    connect(openFolderButton, &QToolButton::clicked, this,
            [this] { if (callbacks_.openFolder) callbacks_.openFolder(); });
    connect(zoomInButton, &QToolButton::clicked, this,
            [this] { if (callbacks_.zoom) callbacks_.zoom(true); });
    connect(zoomOutButton, &QToolButton::clicked, this,
            [this] { if (callbacks_.zoom) callbacks_.zoom(false); });
    connect(rotateLeftButton, &QToolButton::clicked, this,
            [this] { if (callbacks_.rotate) callbacks_.rotate(false); });
    connect(rotateRightButton, &QToolButton::clicked, this,
            [this] { if (callbacks_.rotate) callbacks_.rotate(true); });
    connect(previousButton, &QToolButton::clicked, this,
            [this] { if (callbacks_.navigatePage) callbacks_.navigatePage(false); });
    connect(nextButton, &QToolButton::clicked, this,
            [this] { if (callbacks_.navigatePage) callbacks_.navigatePage(true); });

    imageCounter_ = new QLabel(QStringLiteral("0/0"), this);
    imageCounter_->setObjectName(QStringLiteral("mediaImageCounter"));
    imageCounter_->setAlignment(Qt::AlignCenter);
    imageCounter_->setMinimumWidth(MediaControlStyle::ImageCounterMinimumWidth);
    imageCounter_->setAccessibleName(tr("Current image and image count"));

    // Pair the large controls horizontally at either end of the central strip.
    auto *openButtonRow = makeHorizontalButtonRow(openImageButton, openFolderButton);
    auto *navigationButtonRow = makeHorizontalButtonRow(previousButton, nextButton);

    auto *secondaryControlsLayout = new QHBoxLayout();
    secondaryControlsLayout->setContentsMargins(0, 0, 0, 0);
    secondaryControlsLayout->setSpacing(MediaControlStyle::CenterRowSpacing);
    secondaryControlsLayout->addStretch(1);
    secondaryControlsLayout->addWidget(zoomInButton);
    secondaryControlsLayout->addWidget(zoomOutButton);
    secondaryControlsLayout->addWidget(rotateLeftButton);
    secondaryControlsLayout->addWidget(rotateRightButton);
    secondaryControlsLayout->addWidget(lockButton_);
    secondaryControlsLayout->addWidget(imageCounter_);
    secondaryControlsLayout->addStretch(1);
    centerLayout->addLayout(secondaryControlsLayout);

    layout->addLayout(openButtonRow);
    layout->addWidget(makeSeparator(this));
    layout->addLayout(centerLayout, 1);
    layout->addWidget(makeSeparator(this));
    layout->addLayout(navigationButtonRow);

    connect(scrubber_, &QSlider::valueChanged, this, [this](int index) {
        if (scrubber_->isSliderDown() && callbacks_.seek && index >= 0) {
            callbacks_.seek(static_cast<std::size_t>(index));
        }
    });

    canvas_->installEventFilter(this);
    positionControls();
    raiseControls();
}

void MediaControlPanel::updateSequenceState(std::size_t imageCount,
                                            std::size_t currentIndex,
                                            bool hasCurrentImage)
{
    imageCount_ = imageCount;
    currentIndex_ = currentIndex;
    hasCurrentImage_ = hasCurrentImage;
    const bool hasSequence = hasCurrentImage_ && imageCount_ > 0;
    const std::size_t displayedIndex = hasSequence
                                           ? std::min(currentIndex + 1, imageCount_)
                                           : 0;
    imageCounter_->setText(QStringLiteral("%1/%2")
                               .arg(static_cast<qulonglong>(displayedIndex))
                               .arg(static_cast<qulonglong>(hasSequence ? imageCount_ : 0)));
    scrubber_->setEnabled(hasSequence && imageCount_ > 1);
    scrubber_->setRange(0, hasSequence && imageCount_ > 1
                               ? static_cast<int>(std::min<std::size_t>(
                                     imageCount_ - 1,
                                     static_cast<std::size_t>(std::numeric_limits<int>::max())))
                               : 0);
    if (!scrubber_->isSliderDown()) {
        scrubber_->setValue(hasSequence ? static_cast<int>(displayedIndex - 1) : 0);
    }
    scrubber_->setToolTip(hasSequence
                              ? tr("Image %1 of %2 — click or drag to seek")
                                    .arg(static_cast<qulonglong>(displayedIndex))
                                    .arg(static_cast<qulonglong>(imageCount_))
                              : tr("Open a collection to seek through images"));

    for (const QString &name : {QStringLiteral("mediaZoomOutButton"),
                                QStringLiteral("mediaZoomInButton"),
                                QStringLiteral("mediaRotateLeftButton"),
                                QStringLiteral("mediaRotateRightButton"),
                                QStringLiteral("mediaPreviousImageButton"),
                                QStringLiteral("mediaNextImageButton")}) {
        if (auto *button = findChild<QToolButton *>(name)) {
            const bool navigationButton = name == QStringLiteral("mediaPreviousImageButton") ||
                                          name == QStringLiteral("mediaNextImageButton");
            button->setEnabled(hasSequence && (!navigationButton || imageCount_ > 1));
        }
    }
    raiseControls();
}

void MediaControlPanel::retranslate()
{
    const auto updateButton = [this](const char *name, const QString &text) {
        if (QToolButton *button = findChild<QToolButton *>(QString::fromLatin1(name))) {
            button->setAccessibleName(text);
            button->setToolTip(text);
        }
    };
    updateButton("mediaOpenImageButton", tr("Open image"));
    updateButton("mediaOpenFolderButton", tr("Open folder"));
    updateButton("mediaZoomOutButton", tr("Zoom out"));
    updateButton("mediaZoomInButton", tr("Zoom in"));
    updateButton("mediaRotateLeftButton", tr("Rotate left"));
    updateButton("mediaRotateRightButton", tr("Rotate right"));
    updateButton("mediaPreviousImageButton", tr("Previous image"));
    updateButton("mediaNextImageButton", tr("Next image"));
    lockButton_->setAccessibleName(tr("Keep controls visible"));
    updateLockIcon(lockButton_->isChecked());
    imageCounter_->setAccessibleName(tr("Current image and image count"));
    videoBar_->retranslate();
    scrubber_->setToolTip(hasCurrentImage_
                              ? tr("Image %1 of %2 — click or drag to seek")
                                    .arg(static_cast<qulonglong>(currentIndex_ + 1))
                                    .arg(static_cast<qulonglong>(imageCount_))
                              : tr("Open a collection to seek through images"));
}

void MediaControlPanel::setControlPreferences(bool showNavigationControls,
                                              int hideDelaySeconds, int opacityPercent)
{
    const bool navigationWasEnabled = showNavigationControls_;
    showNavigationControls_ = showNavigationControls;
    hideDelayMilliseconds_ =
        std::clamp(hideDelaySeconds, 0,
                   ketupaview::MaximumNavigationControlHideDelaySeconds) * 1000;
    hideTimer_->setInterval(hideDelayMilliseconds_);
    opacityPercent_ = std::clamp(opacityPercent, 0, 100);
    navigationOpacityEffect_->setOpacity(opacityPercent_ / 100.0);

    if (!showNavigationControls_) {
        hideTimer_->stop();
        hide();
    } else {
        if (!navigationWasEnabled) {
            show();
            raiseControls();
        }
        updatePointerPosition(canvas_->mapFromGlobal(QCursor::pos()));
    }
    updateSequenceState(imageCount_, currentIndex_, hasCurrentImage_);
}

void MediaControlPanel::setVideoMode(bool video)
{
    if (videoBar_->isVisibleTo(this) == video) {
        return;
    }
    videoBar_->setVisible(video);
    setFixedHeight(MediaControlStyle::PanelHeight +
                   (video ? MediaControlStyle::VideoRowHeight : 0));
    positionControls();
}

void MediaControlPanel::updateVideoState(const ketupaview::ui::VideoPlaybackState &state)
{
    videoBar_->setState(state);
}

void MediaControlPanel::updatePointerPosition(const QPoint &canvasPosition)
{
    if (!showNavigationControls_) {
        hideTimer_->stop();
        hide();
        return;
    }
    if (lockButton_->isChecked()) {
        hideTimer_->stop();
        if (isHidden()) {
            show();
            raiseControls();
        }
        return;
    }
    if (geometry().contains(canvasPosition)) {
        hideTimer_->stop();
        if (isHidden()) {
            show();
            raiseControls();
        }
    } else if (!isHidden() && !hideTimer_->isActive()) {
        if (hideDelayMilliseconds_ == 0) {
            hide();
        } else {
            hideTimer_->start();
        }
    }
}

bool MediaControlPanel::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == canvas_ && event->type() == QEvent::Resize) {
        positionControls();
    }
    return QWidget::eventFilter(watched, event);
}

void MediaControlPanel::positionControls()
{
    if (canvas_ == nullptr) {
        return;
    }
    const int panelWidth = std::min(
        MediaControlStyle::PanelMaximumWidth,
        std::max(0, canvas_->width() - 2 * MediaControlStyle::CanvasEdgeMargin));
    setFixedWidth(panelWidth);
    move((canvas_->width() - width()) / 2,
         std::max(MediaControlStyle::PanelTopInset,
                  canvas_->height() - height() - MediaControlStyle::PanelBottomInset));
    raiseControls();
    if (layout() != nullptr) {
        layout()->activate();
    }
}

void MediaControlPanel::raiseControls()
{
    raise();
}

void MediaControlPanel::updateLockIcon(bool locked)
{
    lockButton_->setIcon(makeControlIcon(locked ? ControlGlyph::Locked : ControlGlyph::Unlocked,
                                         MediaControlStyle::IconColor));
    lockButton_->setToolTip(locked ? tr("Controls pinned — click to auto-hide")
                                   : tr("Keep controls visible"));
}
