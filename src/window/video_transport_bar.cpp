#include "video_transport_bar.h"

#include "media_control_style.h"

#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QSlider>
#include <QStyle>
#include <QStyleOptionSlider>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

using namespace ketupaview::ui::media_controls;

namespace {

// Tenths of a second per seek-bar step.
constexpr int PositionStepsPerSecond = 10;
constexpr int TimeLabelMinimumWidth = 44;
constexpr int VolumeSliderWidth = 72;
constexpr int IconSize = 16;

// A slider that jumps to the clicked position instead of paging towards it.
class JumpSlider final : public QSlider {
public:
    explicit JumpSlider(QWidget *parent)
        : QSlider(Qt::Horizontal, parent)
    {
    }

protected:
    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton && minimum() < maximum()) {
            QStyleOptionSlider option;
            initStyleOption(&option);
            const QRect groove = style()->subControlRect(QStyle::CC_Slider, &option,
                                                         QStyle::SC_SliderGroove, this);
            const QRect handle = style()->subControlRect(QStyle::CC_Slider, &option,
                                                         QStyle::SC_SliderHandle, this);
            if (!handle.contains(event->pos())) {
                const int span = groove.width() - handle.width();
                const int offset = std::clamp(event->pos().x() - groove.left() - handle.width() / 2,
                                              0, std::max(span, 0));
                setSliderDown(true);
                setValue(QStyle::sliderValueFromPosition(minimum(), maximum(), offset,
                                                         std::max(span, 1)));
                emit sliderMoved(value());
                event->accept();
                return;
            }
        }
        QSlider::mousePressEvent(event);
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        QSlider::mouseReleaseEvent(event);
        if (isSliderDown()) {
            setSliderDown(false);
            // QSlider ignores the release of a press it did not track (the
            // jump above), which would pass it on to the canvas below.
            event->accept();
        }
    }

    void wheelEvent(QWheelEvent *event) override
    {
        // The canvas keeps wheel navigation, as on the image seek bar.
        event->ignore();
    }
};

enum class TransportGlyph { Play, Pause, Volume, Muted };

QIcon transportIcon(TransportGlyph glyph, const QColor &color, qreal devicePixelRatio)
{
    QPixmap pixmap(QSize(IconSize, IconSize) * devicePixelRatio);
    pixmap.setDevicePixelRatio(devicePixelRatio);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    switch (glyph) {
    case TransportGlyph::Play: {
        QPainterPath triangle;
        triangle.moveTo(4, 2);
        triangle.lineTo(14, 8);
        triangle.lineTo(4, 14);
        triangle.closeSubpath();
        painter.drawPath(triangle);
        break;
    }
    case TransportGlyph::Pause:
        painter.drawRoundedRect(QRectF(3.5, 2.5, 3.5, 11), 1, 1);
        painter.drawRoundedRect(QRectF(9, 2.5, 3.5, 11), 1, 1);
        break;
    case TransportGlyph::Volume:
    case TransportGlyph::Muted: {
        QPainterPath speaker;
        speaker.moveTo(1.5, 6);
        speaker.lineTo(4.5, 6);
        speaker.lineTo(8.5, 2.5);
        speaker.lineTo(8.5, 13.5);
        speaker.lineTo(4.5, 10);
        speaker.lineTo(1.5, 10);
        speaker.closeSubpath();
        painter.drawPath(speaker);
        QPen pen(color, 1.6, Qt::SolidLine, Qt::RoundCap);
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);
        if (glyph == TransportGlyph::Muted) {
            painter.drawLine(QPointF(10.5, 5.5), QPointF(14.5, 10.5));
            painter.drawLine(QPointF(14.5, 5.5), QPointF(10.5, 10.5));
        } else {
            painter.drawArc(QRectF(7, 4.5, 5, 7), -60 * 16, 120 * 16);
            painter.drawArc(QRectF(7, 2, 8, 12), -60 * 16, 120 * 16);
        }
        break;
    }
    }
    return QIcon(pixmap);
}

} // namespace

VideoTransportBar::VideoTransportBar(QWidget *parent, Callbacks callbacks)
    : QWidget(parent)
    , callbacks_(std::move(callbacks))
{
    setObjectName(QStringLiteral("videoTransportBar"));
    setAttribute(Qt::WA_TranslucentBackground);
    // Rows are filled by arrangeRows(): the seek bar row is used only by
    // themes with full-width sliders.
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    seekRow_ = new QHBoxLayout;
    seekRow_->setContentsMargins(0, 0, 0, 0);
    controlsRow_ = new QHBoxLayout;
    controlsRow_->setContentsMargins(0, 0, 0, 0);
    layout->addLayout(seekRow_);
    layout->addLayout(controlsRow_);

    playPause_ = makeButton(this, QStringLiteral("videoPlayPauseButton"), tr("Play/pause"));
    elapsed_ = new QLabel(this);
    elapsed_->setObjectName(QStringLiteral("videoElapsedTime"));
    elapsed_->setMinimumWidth(TimeLabelMinimumWidth);
    elapsed_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    position_ = new JumpSlider(this);
    position_->setObjectName(QStringLiteral("videoPositionSlider"));
    position_->setTracking(false);
    duration_ = new QLabel(this);
    duration_->setObjectName(QStringLiteral("videoDuration"));
    duration_->setMinimumWidth(TimeLabelMinimumWidth);
    mute_ = makeButton(this, QStringLiteral("videoMuteButton"), tr("Mute"));
    volume_ = new JumpSlider(this);
    volume_->setObjectName(QStringLiteral("videoVolumeSlider"));
    volume_->setRange(0, 100);


    connect(playPause_, &QToolButton::clicked, this,
            [this] { if (callbacks_.togglePause) callbacks_.togglePause(); });
    connect(mute_, &QToolButton::clicked, this,
            [this] { if (callbacks_.toggleMute) callbacks_.toggleMute(); });
    // Dragging previews with fast keyframe seeks; the release lands exactly.
    connect(position_, &QSlider::sliderMoved, this, [this](int value) {
        elapsed_->setText(formatTime(static_cast<double>(value) / PositionStepsPerSecond,
                                     state_.durationSeconds));
        if (callbacks_.seek) {
            callbacks_.seek(static_cast<double>(value) / PositionStepsPerSecond, false);
        }
    });
    connect(position_, &QSlider::sliderReleased, this, [this] {
        if (callbacks_.seek) {
            callbacks_.seek(static_cast<double>(position_->value()) / PositionStepsPerSecond,
                            true);
        }
    });
    connect(volume_, &QSlider::valueChanged, this, [this](int percent) {
        if (percent != state_.volumePercent && callbacks_.setVolume) {
            callbacks_.setVolume(percent);
        }
    });
    retranslate();
    setTheme(ketupaview::ui::themes::builtInThemes().constFirst().controls);
    setState({});
}

void VideoTransportBar::arrangeRows(bool fullWidthSeekBar)
{
    for (QHBoxLayout *row : {seekRow_, controlsRow_}) {
        // Deleting a layout item never deletes its widget, only the item
        // (or the spacer) that held it.
        while (QLayoutItem *item = row->takeAt(0)) {
            delete item;
        }
    }
    controlsRow_->addWidget(playPause_);
    controlsRow_->addWidget(elapsed_);
    if (fullWidthSeekBar) {
        seekRow_->addWidget(position_, 1);
        controlsRow_->addStretch(1);
    } else {
        controlsRow_->addWidget(position_, 1);
    }
    controlsRow_->addWidget(duration_);
    controlsRow_->addWidget(mute_);
    controlsRow_->addWidget(volume_);
}

void VideoTransportBar::setTheme(const MediaControlTheme &theme)
{
    theme_ = theme;
    setStyleSheet(labelStyleSheet(theme_));
    layout()->setSpacing(theme_.rowSpacing);
    seekRow_->setSpacing(theme_.rowSpacing + 2);
    controlsRow_->setSpacing(theme_.rowSpacing + 2);
    arrangeRows(theme_.fullWidthSliders);
    applyButtonTheme(playPause_, theme_, theme_.utilityButton);
    applyButtonTheme(mute_, theme_, theme_.utilityButton);
    const QString sliderStyle = sliderStyleSheet(theme_);
    position_->setFixedHeight(theme_.sliderHeight);
    position_->setStyleSheet(sliderStyle);
    volume_->setFixedSize(VolumeSliderWidth, theme_.sliderHeight);
    volume_->setStyleSheet(sliderStyle);
    updateIcons();
}

QString VideoTransportBar::formatTime(double seconds, double durationSeconds)
{
    const auto total = static_cast<long long>(std::max(0.0, std::floor(seconds)));
    const long long hours = total / 3600;
    const long long minutes = (total / 60) % 60;
    const long long remainder = total % 60;
    // Hours only appear for videos of an hour or longer, on both labels.
    if (hours > 0 || durationSeconds >= 3600.0) {
        return QStringLiteral("%1:%2:%3")
            .arg(hours)
            .arg(minutes, 2, 10, QLatin1Char('0'))
            .arg(remainder, 2, 10, QLatin1Char('0'));
    }
    return QStringLiteral("%1:%2").arg(minutes).arg(remainder, 2, 10, QLatin1Char('0'));
}

void VideoTransportBar::setState(const ketupaview::ui::VideoPlaybackState &state)
{
    const bool iconsChanged = state.paused != state_.paused || state.muted != state_.muted;
    state_ = state;
    const int steps = static_cast<int>(std::lround(state.durationSeconds * PositionStepsPerSecond));
    position_->setEnabled(steps > 0);
    if (!position_->isSliderDown()) {
        position_->setRange(0, std::max(steps, 0));
        position_->setValue(
            static_cast<int>(std::lround(state.positionSeconds * PositionStepsPerSecond)));
        elapsed_->setText(formatTime(state.positionSeconds, state.durationSeconds));
    }
    duration_->setText(state.durationSeconds > 0.0
                           ? formatTime(state.durationSeconds, state.durationSeconds)
                           : QStringLiteral("--:--"));
    if (!volume_->isSliderDown()) {
        const QSignalBlocker blocker(volume_);
        volume_->setValue(std::clamp(state.volumePercent, 0, 100));
    }
    if (iconsChanged || playPause_->icon().isNull()) {
        updateIcons();
    }
}

void VideoTransportBar::retranslate()
{
    playPause_->setToolTip(tr("Play/pause"));
    playPause_->setAccessibleName(tr("Play/pause"));
    mute_->setToolTip(tr("Mute"));
    mute_->setAccessibleName(tr("Mute"));
    position_->setToolTip(tr("Click or drag to seek in the video"));
    volume_->setToolTip(tr("Volume"));
    volume_->setAccessibleName(tr("Volume"));
}

void VideoTransportBar::updateIcons()
{
    const qreal ratio = devicePixelRatioF();
    playPause_->setIcon(transportIcon(state_.paused ? TransportGlyph::Play : TransportGlyph::Pause,
                                      theme_.iconColor, ratio));
    mute_->setIcon(transportIcon(state_.muted ? TransportGlyph::Muted : TransportGlyph::Volume,
                                 theme_.iconColor, ratio));
}
