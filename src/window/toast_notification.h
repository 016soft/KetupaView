#pragma once

#include "theme/viewer_theme.h"

#include <ketupaview/core/viewer_preferences.h>

#include <QWidget>

class QLabel;
class QTimer;

class ToastNotification final : public QWidget {
public:
    explicit ToastNotification(QWidget *canvas);

    void setPreferences(bool enabled, int opacityPercent);
    // The notifications switch and opacity.
    void applyPreferences(const ketupaview::ViewerPreferences &preferences);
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
