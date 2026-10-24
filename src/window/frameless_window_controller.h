#pragma once

#include <QObject>
#include <QPoint>
#include <QRect>
#include <Qt>

#include <functional>

class QMainWindow;
class QWidget;
class QEvent;

class FramelessWindowController final : public QObject {
public:
    using PointerMoved = std::function<void(const QPoint &)>;

    FramelessWindowController(QMainWindow *window, QWidget *titleBar, QWidget *titleLabel,
                              QWidget *titleIcon, PointerMoved pointerMoved,
                              QObject *parent = nullptr);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void updateResizeCursor(QWidget *widget, const QPoint &globalPosition);
    void resizeWindowFromPointer(const QPoint &globalPosition);

    QMainWindow *window_ = nullptr;
    QWidget *titleBar_ = nullptr;
    QWidget *titleLabel_ = nullptr;
    QWidget *titleIcon_ = nullptr;
    PointerMoved pointerMoved_;
    QPoint titleBarDragOffset_;
    QPoint manualResizeStartPosition_;
    QRect manualResizeStartGeometry_;
    Qt::Edges manualResizeEdges_;
    QWidget *manualResizeGrabber_ = nullptr;
    QWidget *resizeCursorWidget_ = nullptr;
    bool draggingTitleBar_ = false;
    bool manuallyResizingWindow_ = false;
};
