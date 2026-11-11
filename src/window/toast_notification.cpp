#include "toast_notification.h"

#include "theme/notification_style.h"

#include <QEvent>
#include <QLabel>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

namespace {

constexpr int ToastDurationMilliseconds = 2800;

} // namespace

ToastNotification::ToastNotification(QWidget *canvas)
    : QWidget(canvas)
    , canvas_(canvas)
{
    setObjectName(QStringLiteral("toastNotification"));
    setAttribute(Qt::WA_StyledBackground);
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setFocusPolicy(Qt::NoFocus);
    theme_ = ketupaview::ui::themes::builtInThemes().constFirst().notifications;

    // Margins and colors come from the theme (applyStyle()).
    auto *layout = new QVBoxLayout(this);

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

void ToastNotification::setTheme(const ketupaview::ui::themes::NotificationTheme &theme)
{
    if (theme == theme_) {
        return;
    }
    theme_ = theme;
    applyStyle();
    if (!isHidden()) {
        adjustSize();
        positionToast();
    }
}

void ToastNotification::applyPreferences(const ketupaview::ViewerPreferences &preferences)
{
    setPreferences(preferences.enableNotifications, preferences.notificationOpacityPercent);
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
    const int availableWidth = std::max(0, canvas_->width() - 2 * theme_.edgeInset);
    setMaximumWidth(std::min(theme_.maximumWidth, availableWidth));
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
    using namespace ketupaview::ui::themes;
    layout()->setContentsMargins(theme_.horizontalPadding, theme_.verticalPadding,
                                 theme_.horizontalPadding, theme_.verticalPadding);
    setStyleSheet(notificationPanelStyleSheet(objectName(), theme_, opacityPercent_) +
                  QStringLiteral("QLabel#toastNotificationMessage { color: %1; "
                                 "font-weight: 600; background: transparent; border: 0; }")
                      .arg(styleSheetRgba(theme_.textColor)));
}

void ToastNotification::positionToast()
{
    if (canvas_ == nullptr) {
        return;
    }
    move(ketupaview::ui::themes::notificationPosition(theme_, canvas_->size(), size(),
                                                      theme_.edgeInset));
}
