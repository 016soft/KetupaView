#include "toast_notification.h"

#include <QEvent>
#include <QLabel>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

namespace {

constexpr int ToastDurationMilliseconds = 2800;
constexpr int ToastMaximumWidth = 420;
constexpr int ToastEdgeInset = 18;

} // namespace

ToastNotification::ToastNotification(QWidget *canvas)
    : QWidget(canvas)
    , canvas_(canvas)
{
    setObjectName(QStringLiteral("toastNotification"));
    setAttribute(Qt::WA_StyledBackground);
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setFocusPolicy(Qt::NoFocus);
    setMaximumWidth(ToastMaximumWidth);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(14, 10, 14, 10);

    messageLabel_ = new QLabel(this);
    messageLabel_->setObjectName(QStringLiteral("toastNotificationMessage"));
    messageLabel_->setWordWrap(true);
    layout->addWidget(messageLabel_);

    hideTimer_ = new QTimer(this);
    hideTimer_->setSingleShot(true);
    hideTimer_->setInterval(ToastDurationMilliseconds);
    connect(hideTimer_, &QTimer::timeout, this, &QWidget::hide);

    canvas_->installEventFilter(this);
    applyStyle();
    hide();
}

void ToastNotification::setPreferences(bool enabled, int opacityPercent)
{
    enabled_ = enabled;
    opacityPercent_ = std::clamp(opacityPercent, 0, 100);
    applyStyle();
    if (!enabled_) {
        hideTimer_->stop();
        hide();
    }
}

void ToastNotification::showToast(const QString &message)
{
    if (!enabled_ || message.trimmed().isEmpty()) {
        return;
    }
    messageLabel_->setText(message);
    const int availableWidth = std::max(0, canvas_->width() - 2 * ToastEdgeInset);
    setMaximumWidth(std::min(ToastMaximumWidth, availableWidth));
    adjustSize();
    positionToast();
    show();
    raise();
    hideTimer_->start();
}

bool ToastNotification::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == canvas_ && event->type() == QEvent::Resize && !isHidden()) {
        positionToast();
    }
    return QWidget::eventFilter(watched, event);
}

void ToastNotification::applyStyle()
{
    const int alpha = (255 * opacityPercent_ + 50) / 100;
    setStyleSheet(QStringLiteral(
                      "QWidget#toastNotification { background-color: rgba(22, 25, 31, %1); "
                      "border: 2px solid #000000; border-radius: 10px; }"
                      "QLabel#toastNotificationMessage { color: #f3f4f6; font-weight: 600; "
                      "background: transparent; border: 0; }")
                      .arg(alpha));
}

void ToastNotification::positionToast()
{
    if (canvas_ == nullptr) {
        return;
    }
    move(std::max(ToastEdgeInset, canvas_->width() - width() - ToastEdgeInset + 1),
         ToastEdgeInset);
}
