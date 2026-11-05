#include "loading_indicator.h"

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

// Kept in step with ToastNotification so the two read as one family.
constexpr int IndicatorMaximumWidth = 420;
constexpr int IndicatorMinimumWidth = 200;
constexpr int IndicatorEdgeInset = 18;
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
    void stop() { frameTimer_->stop(); }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const qreal penWidth = 2.5;
        const QRectF arcRect = QRectF(rect()).adjusted(penWidth, penWidth, -penWidth, -penWidth);
        QPen pen(QColor(243, 244, 246, 60), penWidth);
        painter.setPen(pen);
        painter.drawEllipse(arcRect);
        pen.setColor(QColor(243, 244, 246));
        pen.setCapStyle(Qt::RoundCap);
        painter.setPen(pen);
        // Qt angles are in 1/16 degree, counter-clockwise; negate to turn clockwise.
        painter.drawArc(arcRect, -angle_ * 16, 100 * 16);
    }

private:
    QTimer *frameTimer_ = nullptr;
    int angle_ = 0;
};

LoadingIndicator::LoadingIndicator(QWidget *canvas, QWidget *stackBelow,
                                   LoadingIndicatorTiming timing)
    : QWidget(canvas)
    , canvas_(canvas)
    , stackBelow_(stackBelow)
    , timing_(timing)
{
    setObjectName(QStringLiteral("loadingIndicator"));
    setAttribute(Qt::WA_StyledBackground);
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setFocusPolicy(Qt::NoFocus);
    setMinimumWidth(IndicatorMinimumWidth);

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(14, 10, 14, 10);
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

    showTimer_ = new QTimer(this);
    showTimer_->setSingleShot(true);
    connect(showTimer_, &QTimer::timeout, this, &LoadingIndicator::showNow);
    hideTimer_ = new QTimer(this);
    hideTimer_->setSingleShot(true);
    connect(hideTimer_, &QTimer::timeout, this, &LoadingIndicator::hideNow);
    elapsedTimer_ = new QTimer(this);
    elapsedTimer_->setInterval(ElapsedRefreshMilliseconds);
    connect(elapsedTimer_, &QTimer::timeout, this, &LoadingIndicator::updateTexts);

    canvas_->installEventFilter(this);
    if (stackBelow_ != nullptr) {
        stackBelow_->installEventFilter(this);
    }
    applyStyle();
    hide();
}

void LoadingIndicator::setOpacityPercent(int opacityPercent)
{
    opacityPercent_ = std::clamp(opacityPercent, 0, 100);
    applyStyle();
}

void LoadingIndicator::setBusy(const QString &title, const QString &detail)
{
    title_ = title;
    detail_ = detail;
    if (!busy_) {
        busy_ = true;
        busyClock_.start();
        if (isHidden()) {
            // A new busy period restarts the delay, even after a short idle gap.
            showTimer_->start(timing_.showDelayMilliseconds);
        }
    }
    // Busy again while lingering after the last period: stay up.
    hideTimer_->stop();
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
    showTimer_->stop();
    if (isHidden()) {
        return;
    }
    elapsedTimer_->stop();
    const qint64 remaining = timing_.minimumVisibleMilliseconds - visibleClock_.elapsed();
    if (remaining > 0) {
        hideTimer_->start(static_cast<int>(remaining));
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
    visibleClock_.start();
    show();
    raise();
    updateTexts();
    spinner_->start();
    elapsedTimer_->start();
}

void LoadingIndicator::hideNow()
{
    hideTimer_->stop();
    elapsedTimer_->stop();
    spinner_->stop();
    hide();
}

void LoadingIndicator::updateTexts()
{
    QString title = title_;
    if (busy_ && busyClock_.isValid() &&
        busyClock_.elapsed() >= timing_.elapsedTimeAfterMilliseconds) {
        title = QCoreApplication::translate("LoadingIndicator", "%1 (%2 s)")
                    .arg(title_)
                    .arg(busyClock_.elapsed() / 1000);
    }
    titleLabel_->setText(title);

    const int availableWidth = std::max(0, canvas_->width() - 2 * IndicatorEdgeInset);
    const int maximumWidth = std::min(IndicatorMaximumWidth, availableWidth);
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
    const int alpha = (255 * opacityPercent_ + 50) / 100;
    setStyleSheet(QStringLiteral(
                      "QWidget#loadingIndicator { background-color: rgba(22, 25, 31, %1); "
                      "border: 2px solid #000000; border-radius: 10px; }"
                      "QLabel#loadingIndicatorTitle { color: #f3f4f6; font-weight: 600; "
                      "background: transparent; border: 0; }"
                      "QLabel#loadingIndicatorDetail { color: #c4c8cf; "
                      "background: transparent; border: 0; }"
                      // Keeps broad ancestor rules such as "QWidget { background }"
                      // from painting a box behind the arc.
                      "QWidget#loadingIndicatorSpinner { background: transparent; }")
                      .arg(alpha));
}

void LoadingIndicator::positionIndicator()
{
    int top = IndicatorEdgeInset;
    if (stackBelow_ != nullptr && !stackBelow_->isHidden()) {
        top = stackBelow_->geometry().bottom() + 1 + IndicatorStackGap;
    }
    move(std::max(IndicatorEdgeInset, canvas_->width() - width() - IndicatorEdgeInset + 1),
         top);
}
