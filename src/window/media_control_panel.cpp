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
    theme_ = ketupaview::ui::themes::builtInThemes().constFirst().controls;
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

    // Sizes, spacing, colors and icons are set by applyTheme().
    outerLayout_ = new QVBoxLayout(this);
    videoBar_ = new VideoTransportBar(this, callbacks_.video);
    videoBar_->hide();
    outerLayout_->addWidget(videoBar_);
    mainRow_ = new QHBoxLayout();
    mainRow_->setContentsMargins(0, 0, 0, 0);
    outerLayout_->addLayout(mainRow_);

    centerLayout_ = new QVBoxLayout();
    centerLayout_->setContentsMargins(0, 0, 0, 0);

    scrubber_ = new ImageSequenceSlider(this);
    scrubber_->setObjectName(QStringLiteral("mediaImageScrubber"));
    scrubber_->setRange(0, 0);
    scrubber_->setTracking(true);
    scrubber_->setToolTip(tr("Click or drag to seek through images"));
    // Centred when the column is wider than the slider's maximum width.
    centerLayout_->addWidget(scrubber_, 0, Qt::AlignHCenter);

    openImageButton_ = makeButton(this, QStringLiteral("mediaOpenImageButton"), tr("Open image"));
    openFolderButton_ =
        makeButton(this, QStringLiteral("mediaOpenFolderButton"), tr("Open folder"));
    zoomOutButton_ = makeButton(this, QStringLiteral("mediaZoomOutButton"), tr("Zoom out"));
    zoomInButton_ = makeButton(this, QStringLiteral("mediaZoomInButton"), tr("Zoom in"));
    rotateLeftButton_ =
        makeButton(this, QStringLiteral("mediaRotateLeftButton"), tr("Rotate left"));
    rotateRightButton_ =
        makeButton(this, QStringLiteral("mediaRotateRightButton"), tr("Rotate right"));
    previousButton_ =
        makeButton(this, QStringLiteral("mediaPreviousImageButton"), tr("Previous image"));
    nextButton_ = makeButton(this, QStringLiteral("mediaNextImageButton"), tr("Next image"));

    lockButton_ = makeButton(this, QStringLiteral("mediaControlLockButton"),
                             tr("Keep controls visible"));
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

    connect(openImageButton_, &QToolButton::clicked, this,
            [this] { if (callbacks_.openImage) callbacks_.openImage(); });
    connect(openFolderButton_, &QToolButton::clicked, this,
            [this] { if (callbacks_.openFolder) callbacks_.openFolder(); });
    connect(zoomInButton_, &QToolButton::clicked, this,
            [this] { if (callbacks_.zoom) callbacks_.zoom(true); });
    connect(zoomOutButton_, &QToolButton::clicked, this,
            [this] { if (callbacks_.zoom) callbacks_.zoom(false); });
    connect(rotateLeftButton_, &QToolButton::clicked, this,
            [this] { if (callbacks_.rotate) callbacks_.rotate(false); });
    connect(rotateRightButton_, &QToolButton::clicked, this,
            [this] { if (callbacks_.rotate) callbacks_.rotate(true); });
    connect(previousButton_, &QToolButton::clicked, this,
            [this] { if (callbacks_.navigatePage) callbacks_.navigatePage(false); });
    connect(nextButton_, &QToolButton::clicked, this,
            [this] { if (callbacks_.navigatePage) callbacks_.navigatePage(true); });

    imageCounter_ = new QLabel(QStringLiteral("0/0"), this);
    imageCounter_->setObjectName(QStringLiteral("mediaImageCounter"));
    imageCounter_->setAlignment(Qt::AlignCenter);
    imageCounter_->setMinimumWidth(ImageCounterMinimumWidth);
    imageCounter_->setAccessibleName(tr("Current image and image count"));

    // Pair the large controls horizontally at either end of the central strip.
    openButtonRow_ = makeHorizontalButtonRow(openImageButton_, openFolderButton_);
    navigationButtonRow_ = makeHorizontalButtonRow(previousButton_, nextButton_);

    secondaryRow_ = new QHBoxLayout();
    secondaryRow_->setContentsMargins(0, 0, 0, 0);
    secondaryRow_->addStretch(1);
    secondaryRow_->addWidget(zoomInButton_);
    secondaryRow_->addWidget(zoomOutButton_);
    secondaryRow_->addWidget(rotateLeftButton_);
    secondaryRow_->addWidget(rotateRightButton_);
    secondaryRow_->addWidget(lockButton_);
    secondaryRow_->addWidget(imageCounter_);
    secondaryRow_->addStretch(1);
    centerLayout_->addLayout(secondaryRow_);

    leadingSeparator_ = makeSeparator(this);
    trailingSeparator_ = makeSeparator(this);
    mainRow_->addLayout(openButtonRow_);
    mainRow_->addWidget(leadingSeparator_);
    mainRow_->addLayout(centerLayout_, 1);
    mainRow_->addWidget(trailingSeparator_);
    mainRow_->addLayout(navigationButtonRow_);

    connect(scrubber_, &QSlider::valueChanged, this, [this](int index) {
        if (scrubber_->isSliderDown() && callbacks_.seek && index >= 0) {
            callbacks_.seek(static_cast<std::size_t>(index));
        }
    });

    canvas_->installEventFilter(this);
    applyTheme();
    raiseControls();
}

void MediaControlPanel::setTheme(const ketupaview::ui::themes::MediaControlTheme &theme)
{
    if (theme == theme_) {
        return;
    }
    theme_ = theme;
    applyTheme();
}

const ketupaview::ui::themes::MediaControlTheme &MediaControlPanel::theme() const noexcept
{
    return theme_;
}

void MediaControlPanel::setWindowBarInsets(int top, int bottom)
{
    top = std::max(0, top);
    bottom = std::max(0, bottom);
    if (top == windowBarTopInset_ && bottom == windowBarBottomInset_) {
        return;
    }
    windowBarTopInset_ = top;
    windowBarBottomInset_ = bottom;
    positionControls();
}

void MediaControlPanel::applyTheme()
{
    setStyleSheet(panelStyleSheet(theme_));
    outerLayout_->setContentsMargins(theme_.horizontalPadding, theme_.verticalPadding,
                                     theme_.horizontalPadding, theme_.verticalPadding);
    outerLayout_->setSpacing(theme_.rowSpacing);
    mainRow_->setSpacing(theme_.itemSpacing);
    centerLayout_->setSpacing(theme_.rowSpacing);
    secondaryRow_->setSpacing(theme_.rowSpacing);
    openButtonRow_->setSpacing(theme_.buttonSpacing);
    navigationButtonRow_->setSpacing(theme_.buttonSpacing);

    placeScrubber(theme_.fullWidthSliders);
    scrubber_->setMinimumWidth(theme_.sliderMinimumWidth);
    scrubber_->setMaximumWidth(theme_.fullWidthSliders
                                   ? QWIDGETSIZE_MAX
                                   : std::max(theme_.sliderMinimumWidth, theme_.sliderMaximumWidth));
    scrubber_->setFixedHeight(theme_.sliderHeight);
    scrubber_->setStyleSheet(sliderStyleSheet(theme_));

    const std::pair<QToolButton *, ControlGlyph> primaryButtons[] = {
        {openImageButton_, ControlGlyph::OpenImage},
        {openFolderButton_, ControlGlyph::OpenFolder},
        {previousButton_, ControlGlyph::Previous},
        {nextButton_, ControlGlyph::Next}};
    for (const auto &[button, glyph] : primaryButtons) {
        applyButtonTheme(button, theme_, theme_.primaryButton);
        button->setIcon(makeControlIcon(glyph, theme_.iconColor));
    }
    const std::pair<QToolButton *, ControlGlyph> utilityButtons[] = {
        {zoomInButton_, ControlGlyph::ZoomIn}, {zoomOutButton_, ControlGlyph::ZoomOut}};
    for (const auto &[button, glyph] : utilityButtons) {
        applyButtonTheme(button, theme_, theme_.utilityButton);
        button->setIcon(makeControlIcon(glyph, theme_.iconColor));
    }
    // The refresh glyph has no margin of its own, so it is drawn a little
    // larger than the painted glyphs to look the same size.
    const int rotationSize = theme_.utilityButton.iconDiameter + 2;
    applyButtonTheme(rotateLeftButton_, theme_, theme_.utilityButton);
    applyButtonTheme(rotateRightButton_, theme_, theme_.utilityButton);
    rotateLeftButton_->setIcon(rotationIcon(this, true, theme_.iconColor, rotationSize));
    rotateRightButton_->setIcon(rotationIcon(this, false, theme_.iconColor, rotationSize));
    applyButtonTheme(lockButton_, theme_, theme_.utilityButton);
    updateLockIcon(lockButton_->isChecked());

    applySeparatorTheme(leadingSeparator_, theme_);
    applySeparatorTheme(trailingSeparator_, theme_);
    videoBar_->setTheme(theme_);
    setFixedHeight(panelHeight());
    positionControls();
}

void MediaControlPanel::placeScrubber(bool fullWidth)
{
    // The same slider moves between the two places, so its state and
    // connections stay as they are.
    centerLayout_->removeWidget(scrubber_);
    outerLayout_->removeWidget(scrubber_);
    if (fullWidth) {
        // Below the video row (index 0), above the buttons.
        outerLayout_->insertWidget(1, scrubber_);
    } else {
        centerLayout_->insertWidget(0, scrubber_, 0, Qt::AlignHCenter);
    }
}

int MediaControlPanel::panelHeight() const
{
    const bool video = videoBar_->isVisibleTo(this);
    const int configured = theme_.height + (video ? theme_.videoRowHeight : 0);
    // Never shorter than the controls themselves, whatever the theme says.
    return std::max(configured, outerLayout_->minimumSize().height());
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

void MediaControlPanel::applyPreferences(const ketupaview::ViewerPreferences &preferences)
{
    setControlPreferences(preferences.showNavigationControls,
                          preferences.navigationControlHideDelaySeconds,
                          preferences.mediaControlOpacityPercent);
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
    setFixedHeight(panelHeight());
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
    const int panelWidth = std::min(theme_.maximumWidth,
                                    std::max(0, canvas_->width() - 2 * theme_.edgeMargin));
    setFixedWidth(panelWidth);
    int x = (canvas_->width() - width()) / 2;
    switch (theme_.position) {
    case PanelPosition::BottomLeft:
    case PanelPosition::TopLeft: x = theme_.edgeMargin; break;
    case PanelPosition::BottomRight:
    case PanelPosition::TopRight: x = canvas_->width() - width() - theme_.edgeMargin; break;
    case PanelPosition::BottomCenter:
    case PanelPosition::TopCenter: break;
    }
    const bool top = theme_.position == PanelPosition::TopCenter ||
                     theme_.position == PanelPosition::TopLeft ||
                     theme_.position == PanelPosition::TopRight;
    const int barInset = theme_.avoidWindowBars
                             ? (top ? windowBarTopInset_ : windowBarBottomInset_)
                             : 0;
    const int y = top ? barInset + theme_.verticalInset
                      : std::max(PanelTopInset,
                                 canvas_->height() - height() - theme_.verticalInset - barInset);
    move(std::max(0, x), y);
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
                                         theme_.iconColor));
    lockButton_->setToolTip(locked ? tr("Controls pinned — click to auto-hide")
                                   : tr("Keep controls visible"));
}
