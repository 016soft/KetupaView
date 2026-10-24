#pragma once

#include <QWidget>

class QLabel;
class QTimer;

class ToastNotification final : public QWidget {
public:
    explicit ToastNotification(QWidget *canvas);

    void setPreferences(bool enabled, int opacityPercent);
    void showToast(const QString &message);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void applyStyle();
    void positionToast();

    QWidget *canvas_ = nullptr;
    QLabel *messageLabel_ = nullptr;
    QTimer *hideTimer_ = nullptr;
    int opacityPercent_ = 90;
    bool enabled_ = true;
};
