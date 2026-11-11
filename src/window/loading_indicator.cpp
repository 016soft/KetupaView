#include "loading_indicator.h"

#include "theme/notification_style.h"

#include <QCoreApplication>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPen>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

namespace {

// Width, insets and colors come from the notification theme it shares with
// ToastNotification, so the two read as one family.
constexpr int IndicatorMinimumWidth = 200;
constexpr int IndicatorStackGap = 8;
constexpr int SpinnerSize = 18;
constexpr int SpinnerFrameMilliseconds = 80;
constexpr int SpinnerStepDegrees = 30;
constexpr int ElapsedRefreshMilliseconds = 250;

} // namespace

// A painted indeterminate spinner: a rotating arc over a faint track. It runs
// on the GUI thread, so it keeps turning while loads run on worker threads.
class LoadingIndicator::Spinner final : public QWidget {
public:
    explicit Spinner(QWidget *parent)
        : QWidget(parent)
        , frameTimer_(new QTimer(this))
    {
        setObjectName(QStringLiteral("loadingIndicatorSpinner"));
        setFixedSize(SpinnerSize, SpinnerSize);
        frameTimer_->setInterval(SpinnerFrameMilliseconds);
        connect(frameTimer_, &QTimer::timeout, this, [this] {
            angle_ = (angle_ + SpinnerStepDegrees) % 360;
            update();
        });
    }

    void start() { frameTimer_->start(); }
    void setColor(const QColor &color)
    {
        color_ = color;
        update();
    }
    void stop() { frameTimer_->stop(); }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const qreal penWidth = 2.5;
        const QRectF arcRect = QRectF(rect()).adjusted(penWidth, penWidth, -penWidth, -penWidth);
        QColor track = color_;
        track.setAlpha(color_.alpha() * 60 / 255);
        QPen pen(track, penWidth);
        painter.setPen(pen);
        painter.drawEllipse(arcRect);
        pen.setColor(color_);
        pen.setCapStyle(Qt::RoundCap);
        painter.setPen(pen);
        // Qt angles are in 1/16 degree, counter-clockwise; negate to turn clockwise.
        painter.drawArc(arcRect, -angle_ * 16, 100 * 16);
    }

private:
    QTimer *frameTimer_ = nullptr;
    QColor color_{243, 244, 246};
    int angle_ = 0;
};

LoadingIndicator::LoadingIndicator(QWidget *canvas, QWidget *stackBelow,
                                   LoadingIndicatorTiming timing,
                                   std::unique_ptr<LoadingIndicatorClock> clock)
    : QWidget(canvas)
    , canvas_(canvas)
    , stackBelow_(stackBelow)
    , timing_(timing)
    , clock_(std::move(clock))
{
    setObjectName(QStringLiteral("loadingIndicator"));
    setAttribute(Qt::WA_StyledBackground);
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setFocusPolicy(Qt::NoFocus);
    setMinimumWidth(IndicatorMinimumWidth);

    theme_ = ketupaview::ui::themes::builtInThemes().constFirst().notifications;
    auto *layout = new QHBoxLayout(this);
    layout->setSpacing(10);
    spinner_ = new Spinner(this);
    layout->addWidget(spinner_, 0, Qt::AlignVCenter);

    auto *textLayout = new QVBoxLayout;
    textLayout->setContentsMargins(0, 0, 0, 0);
    textLayout->setSpacing(2);
    titleLabel_ = new QLabel(this);
    titleLabel_->setObjectName(QStringLiteral("loadingIndicatorTitle"));
    detailLabel_ = new QLabel(this);
    detailLabel_->setObjectName(QStringLiteral("loadingIndicatorDetail"));
    textLayout->addWidget(titleLabel_);
    textLayout->addWidget(detailLabel_);
    layout->addLayout(textLayout, 1);

    if (!clock_) {
        clock_ = std::make_unique<QtLoadingIndicatorClock>(this);
    }

    canvas_->installEventFilter(this);
    if (stackBelow_ != nullptr) {
        stackBelow_->installEventFilter(this);
    }
    applyStyle();
    hide();
}

LoadingIndicator::~LoadingIndicator() = default;

void LoadingIndicator::applyPreferences(const ketupaview::ViewerPreferences &preferences)
{
    setOpacityPercent(preferences.notificationOpacityPercent);
}

void LoadingIndicator::setOpacityPercent(int opacityPercent)
{
    opacityPercent_ = std::clamp(opacityPercent, 0, 100);
    applyStyle();
}

void LoadingIndicator::setTheme(const ketupaview::ui::themes::NotificationTheme &theme)
{
    if (theme == theme_) {
        return;
    }
    theme_ = theme;
    applyStyle();
    if (!isHidden()) {
        updateTexts();
    }
}

void LoadingIndicator::setBusy(const QString &title, const QString &detail)
{
    title_ = title;
    detail_ = detail;
    if (!busy_) {
        busy_ = true;
        busySince_ = clock_->nowMilliseconds();
        if (isHidden()) {
            // A new busy period restarts the delay, even after a short idle gap.
            clock_->start(LoadingIndicatorClock::Timer::Show, timing_.showDelayMilliseconds,
                          [this] { showNow(); });
        }
    }
    // Busy again while lingering after the last period: stay up.
    clock_->stop(LoadingIndicatorClock::Timer::Hide);
    if (!isHidden()) {
        updateTexts();
    }
}

void LoadingIndicator::setIdle()
{
    if (!busy_) {
        return;
    }
    busy_ = false;
    clock_->stop(LoadingIndicatorClock::Timer::Show);
    if (isHidden()) {
        return;
    }
    clock_->stop(LoadingIndicatorClock::Timer::Refresh);
    const qint64 remaining =
        timing_.minimumVisibleMilliseconds - (clock_->nowMilliseconds() - visibleSince_);
    if (remaining > 0) {
        clock_->start(LoadingIndicatorClock::Timer::Hide, static_cast<int>(remaining),
                      [this] { hideNow(); });
    } else {
        hideNow();
    }
}

bool LoadingIndicator::busy() const noexcept
{
    return busy_;
}

QString LoadingIndicator::titleText() const
{
    return titleLabel_->text();
}

QString LoadingIndicator::detailText() const
{
    return detailLabel_->text();
}

bool LoadingIndicator::eventFilter(QObject *watched, QEvent *event)
{
    if (!isHidden()) {
        const QEvent::Type type = event->type();
        if (watched == canvas_ && type == QEvent::Resize) {
            updateTexts();
        } else if (watched == stackBelow_ &&
                   (type == QEvent::Show || type == QEvent::Hide ||
                    type == QEvent::Resize || type == QEvent::Move)) {
            positionIndicator();
        }
    }
    return QWidget::eventFilter(watched, event);
}

void LoadingIndicator::showNow()
{
    if (!busy_) {
        return;
    }
    show();
    // Start after show() completes: its synchronous platform events can be
    // costly, and time spent there is not yet visible to the user.
    visibleSince_ = clock_->nowMilliseconds();
    raise();
    updateTexts();
    spinner_->start();
    scheduleRefresh();
}

void LoadingIndicator::scheduleRefresh()
{
    clock_->start(LoadingIndicatorClock::Timer::Refresh, ElapsedRefreshMilliseconds, [this] {
        updateTexts();
        scheduleRefresh();
    });
}

qint64 LoadingIndicator::busyMilliseconds() const
{
    return busySince_ < 0 ? 0 : clock_->nowMilliseconds() - busySince_;
}

void LoadingIndicator::hideNow()
{
    clock_->stop(LoadingIndicatorClock::Timer::Hide);
    clock_->stop(LoadingIndicatorClock::Timer::Refresh);
    spinner_->stop();
    hide();
}

void LoadingIndicator::updateTexts()
{
    QString title = title_;
    if (busy_ && busyMilliseconds() >= timing_.elapsedTimeAfterMilliseconds) {
        title = QCoreApplication::translate("LoadingIndicator", "%1 (%2 s)")
                    .arg(title_)
                    .arg(busyMilliseconds() / 1000);
    }
    titleLabel_->setText(title);

    const int availableWidth = std::max(0, canvas_->width() - 2 * theme_.edgeInset);
    const int maximumWidth = std::min(theme_.maximumWidth, availableWidth);
    setMaximumWidth(std::max(IndicatorMinimumWidth, maximumWidth));
    const QMargins margins = layout()->contentsMargins();
    const int textWidth = maximumWidth - margins.left() - margins.right() - SpinnerSize -
                          layout()->spacing();
    // Long archive member paths would otherwise stretch the panel; keep both
    // ends of the name, which carry the folder and the page number.
    detailLabel_->setText(
        detailLabel_->fontMetrics().elidedText(detail_, Qt::ElideMiddle, std::max(0, textWidth)));
    detailLabel_->setVisible(!detail_.isEmpty());
    adjustSize();
    positionIndicator();
}

void LoadingIndicator::applyStyle()
{
    using namespace ketupaview::ui::themes;
    layout()->setContentsMargins(theme_.horizontalPadding, theme_.verticalPadding,
                                 theme_.horizontalPadding, theme_.verticalPadding);
    spinner_->setColor(theme_.spinnerColor);
    setStyleSheet(notificationPanelStyleSheet(objectName(), theme_, opacityPercent_) +
                  QStringLiteral("QLabel#loadingIndicatorTitle { color: %1; font-weight: 600; "
                                 "background: transparent; border: 0; }"
                                 "QLabel#loadingIndicatorDetail { color: %2; "
                                 "background: transparent; border: 0; }"
                                 // Keeps broad ancestor rules such as "QWidget { background }"
                                 // from painting a box behind the arc.
                                 "QWidget#loadingIndicatorSpinner { background: transparent; }")
                      .arg(styleSheetRgba(theme_.textColor), styleSheetRgba(theme_.detailTextColor)));
}

void LoadingIndicator::positionIndicator()
{
    int top = theme_.edgeInset;
    if (stackBelow_ != nullptr && !stackBelow_->isHidden()) {
        top = stackBelow_->geometry().bottom() + 1 + IndicatorStackGap;
    }
    move(ketupaview::ui::themes::notificationPosition(theme_, canvas_->size(), size(), top));
}
