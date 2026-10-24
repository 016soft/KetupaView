#pragma once

#include <QAbstractNativeEventFilter>
#include <QObject>

class QMainWindow;

// Adds back the native resize/snap affordances hidden by Qt::FramelessWindowHint,
// while keeping KetupaView's title bar and resize border client-drawn.
class WindowsSnapController final : public QObject, public QAbstractNativeEventFilter {
public:
    explicit WindowsSnapController(QMainWindow *window, QObject *parent = nullptr);
    ~WindowsSnapController() override;

    void applyWindowStyle();

    bool nativeEventFilter(const QByteArray &eventType, void *message,
                           qintptr *result) override;

private:
    QMainWindow *window_ = nullptr;
    quintptr nativeWindow_ = 0;
};
