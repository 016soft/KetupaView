#pragma once

#include "theme/viewer_theme.h"

#include <QWidget>

class QLabel;
class QTimer;

class ToastNotification final : public QWidget {
public:
    explicit ToastNotification(QWidget *canvas);

    void setPreferences(bool enabled, int opacityPercent);
    void showToast(const QString &message);
    void setTheme(const ketupaview::ui::themes::NotificationTheme &theme);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void applyStyle();
    void positionToast();

    QWidget *canvas_ = nullptr;
    QLabel *messageLabel_ = nullptr;
    QTimer *hideTimer_ = nullptr;
    ketupaview::ui::themes::NotificationTheme theme_;
    int opacityPercent_ = 90;
    bool enabled_ = true;
};
