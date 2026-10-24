#include "frameless_window_controller.h"

#include "window_chrome_helpers.h"

#include <QApplication>
#include <QCursor>
#include <QMainWindow>
#include <QMouseEvent>
#include <QToolButton>
#include <QWindow>

#include <algorithm>
#include <utility>

namespace {

Qt::CursorShape resizeCursorForEdges(Qt::Edges edges)
{
    const bool left = edges.testFlag(Qt::LeftEdge);
    const bool right = edges.testFlag(Qt::RightEdge);
    const bool top = edges.testFlag(Qt::TopEdge);
    const bool bottom = edges.testFlag(Qt::BottomEdge);
    if ((left && top) || (right && bottom)) {
        return Qt::SizeFDiagCursor;
    }
    if ((right && top) || (left && bottom)) {
        return Qt::SizeBDiagCursor;
    }
    if (left || right) {
        return Qt::SizeHorCursor;
    }
    if (top || bottom) {
        return Qt::SizeVerCursor;
    }
    return Qt::ArrowCursor;
}

} // namespace

FramelessWindowController::FramelessWindowController(QMainWindow *window, QWidget *titleBar,
                                                     QWidget *titleLabel, QWidget *titleIcon,
                                                     PointerMoved pointerMoved, QObject *parent)
    : QObject(parent)
    , window_(window)
    , titleBar_(titleBar)
    , titleLabel_(titleLabel)
    , titleIcon_(titleIcon)
    , pointerMoved_(std::move(pointerMoved))
{
    qApp->installEventFilter(this);
}

void FramelessWindowController::updateResizeCursor(QWidget *widget,
                                                   const QPoint &globalPosition)
{
    const bool onTitleButton = qobject_cast<QToolButton *>(widget) != nullptr &&
                               widget->parentWidget() == titleBar_;
    const QPoint localPosition = window_->mapFromGlobal(globalPosition);
    const Qt::Edges edges = !window_->isFullScreen() && !window_->isMaximized() && !onTitleButton &&
                                    window_->rect().contains(localPosition)
                                ? ketupaview::ui::detail::resizeEdgesAt(localPosition,
                                                                       window_->size())
                                : Qt::Edges();
    if (edges == Qt::Edges()) {
        if (resizeCursorWidget_ != nullptr) {
            resizeCursorWidget_->unsetCursor();
            resizeCursorWidget_ = nullptr;
        }
        return;
    }

    if (resizeCursorWidget_ != nullptr && resizeCursorWidget_ != widget) {
        resizeCursorWidget_->unsetCursor();
    }
    widget->setCursor(resizeCursorForEdges(edges));
    resizeCursorWidget_ = widget;
}

void FramelessWindowController::resizeWindowFromPointer(const QPoint &globalPosition)
{
    const int deltaX = globalPosition.x() - manualResizeStartPosition_.x();
    const int deltaY = globalPosition.y() - manualResizeStartPosition_.y();
    int left = manualResizeStartGeometry_.x();
    int top = manualResizeStartGeometry_.y();
    int right = left + manualResizeStartGeometry_.width();
    int bottom = top + manualResizeStartGeometry_.height();
    const int minWidth = window_->minimumWidth();
    const int maxWidth = window_->maximumWidth();
    const int minHeight = window_->minimumHeight();
    const int maxHeight = window_->maximumHeight();

    if (manualResizeEdges_.testFlag(Qt::LeftEdge)) {
        left = std::clamp(left + deltaX, right - maxWidth, right - minWidth);
    }
    if (manualResizeEdges_.testFlag(Qt::RightEdge)) {
        right = std::clamp(right + deltaX, left + minWidth, left + maxWidth);
    }
    if (manualResizeEdges_.testFlag(Qt::TopEdge)) {
        top = std::clamp(top + deltaY, bottom - maxHeight, bottom - minHeight);
    }
    if (manualResizeEdges_.testFlag(Qt::BottomEdge)) {
        bottom = std::clamp(bottom + deltaY, top + minHeight, top + maxHeight);
    }
    window_->setGeometry(left, top, right - left, bottom - top);
}

bool FramelessWindowController::eventFilter(QObject *watched, QEvent *event)
{
    auto *widget = qobject_cast<QWidget *>(watched);
    if (widget == nullptr || widget->window() != window_) {
        return QObject::eventFilter(watched, event);
    }

    if (manuallyResizingWindow_) {
        if (event->type() == QEvent::MouseMove) {
            auto *mouseEvent = static_cast<QMouseEvent *>(event);
            if (mouseEvent->buttons().testFlag(Qt::LeftButton)) {
                resizeWindowFromPointer(mouseEvent->globalPosition().toPoint());
                return true;
            }
        } else if (event->type() == QEvent::MouseButtonRelease &&
                   static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton) {
            manuallyResizingWindow_ = false;
            manualResizeEdges_ = Qt::Edges();
            if (manualResizeGrabber_ != nullptr &&
                QWidget::mouseGrabber() == manualResizeGrabber_) {
                manualResizeGrabber_->releaseMouse();
            }
            manualResizeGrabber_ = nullptr;
            return true;
        }
    }

    if (event->type() == QEvent::MouseButtonPress) {
        auto *mouseEvent = static_cast<QMouseEvent *>(event);
        if (mouseEvent->button() == Qt::LeftButton && !window_->isFullScreen() &&
            !window_->isMaximized() && window_->windowHandle() != nullptr) {
            const QPoint localPosition =
                window_->mapFromGlobal(mouseEvent->globalPosition().toPoint());
            const bool onTitleButton = qobject_cast<QToolButton *>(widget) != nullptr &&
                                       widget->parentWidget() == titleBar_;
            const Qt::Edges edges = window_->rect().contains(localPosition)
                                        ? ketupaview::ui::detail::resizeEdgesAt(localPosition,
                                                                               window_->size())
                                        : Qt::Edges();
            if (edges != Qt::Edges() && !onTitleButton) {
                if (window_->windowHandle()->startSystemResize(edges)) {
                    return true;
                }
                manuallyResizingWindow_ = true;
                manualResizeEdges_ = edges;
                manualResizeStartPosition_ = mouseEvent->globalPosition().toPoint();
                manualResizeStartGeometry_ = window_->geometry();
                manualResizeGrabber_ = widget;
                manualResizeGrabber_->grabMouse();
                return true;
            }
        }
    }

    const bool isTitleDragTarget = watched == titleBar_ || watched == titleLabel_ ||
                                   watched == titleIcon_;
    if (isTitleDragTarget) {
        if (event->type() == QEvent::MouseButtonDblClick) {
            auto *mouseEvent = static_cast<QMouseEvent *>(event);
            if (mouseEvent->button() == Qt::LeftButton) {
                window_->isMaximized() ? window_->showNormal() : window_->showMaximized();
                return true;
            }
        } else if (event->type() == QEvent::MouseButtonPress) {
            auto *mouseEvent = static_cast<QMouseEvent *>(event);
            if (mouseEvent->button() == Qt::LeftButton && !window_->isMaximized() &&
                !window_->isFullScreen()) {
                const QPoint globalPosition = mouseEvent->globalPosition().toPoint();
                titleBarDragOffset_ = globalPosition - window_->frameGeometry().topLeft();
                if (window_->windowHandle() != nullptr &&
                    window_->windowHandle()->startSystemMove()) {
                    return true;
                }
                draggingTitleBar_ = true;
                return true;
            }
        } else if (event->type() == QEvent::MouseMove && draggingTitleBar_) {
            auto *mouseEvent = static_cast<QMouseEvent *>(event);
            if (mouseEvent->buttons().testFlag(Qt::LeftButton)) {
                window_->move(mouseEvent->globalPosition().toPoint() - titleBarDragOffset_);
                return true;
            }
        } else if (event->type() == QEvent::MouseButtonRelease && draggingTitleBar_) {
            auto *mouseEvent = static_cast<QMouseEvent *>(event);
            if (mouseEvent->button() == Qt::LeftButton) {
                draggingTitleBar_ = false;
                return true;
            }
        }
    }

    if (event->type() == QEvent::MouseMove || event->type() == QEvent::Enter ||
        event->type() == QEvent::Leave) {
        QPoint globalPosition = QCursor::pos();
        if (event->type() == QEvent::MouseMove) {
            globalPosition = static_cast<QMouseEvent *>(event)->globalPosition().toPoint();
        }
        if (event->type() == QEvent::MouseMove || event->type() == QEvent::Enter) {
            updateResizeCursor(widget, globalPosition);
        } else if (event->type() == QEvent::Leave && resizeCursorWidget_ == widget) {
            resizeCursorWidget_->unsetCursor();
            resizeCursorWidget_ = nullptr;
        }
        if (pointerMoved_) {
            pointerMoved_(globalPosition);
        }
    }
    return QObject::eventFilter(watched, event);
}
