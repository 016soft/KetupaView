#include "image_drop_controller.h"

#include <QApplication>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QMainWindow>
#include <QMimeData>
#include <QUrl>
#include <QWidget>

#include <utility>

namespace ketupaview::ui {

ImageDropController::ImageDropController(QMainWindow *window, QWidget *canvas,
                                         QWidget *centralContainer, OpenImage openImage,
                                         QObject *parent)
    : QObject(parent)
    , window_(window)
    , canvas_(canvas)
    , centralContainer_(centralContainer)
    , openImage_(std::move(openImage))
{
    window_->setAcceptDrops(true);
    canvas_->setAcceptDrops(true);
    centralContainer_->setAcceptDrops(true);
    qApp->installEventFilter(this);
}

QString ImageDropController::firstLocalPath(const QMimeData *mimeData) const
{
    if (mimeData == nullptr || !mimeData->hasUrls()) {
        return {};
    }
    for (const QUrl &url : mimeData->urls()) {
        if (url.isLocalFile()) {
            const QString path = url.toLocalFile();
            if (!path.isEmpty()) {
                return path;
            }
        }
    }
    return {};
}

bool ImageDropController::eventFilter(QObject *watched, QEvent *event)
{
    if (watched != window_ && watched != canvas_ && watched != centralContainer_) {
        return QObject::eventFilter(watched, event);
    }

    switch (event->type()) {
    case QEvent::DragEnter: {
        auto *dragEvent = static_cast<QDragEnterEvent *>(event);
        if (!firstLocalPath(dragEvent->mimeData()).isEmpty()) {
            dragEvent->acceptProposedAction();
            return true;
        }
        break;
    }
    case QEvent::DragMove: {
        auto *dragEvent = static_cast<QDragMoveEvent *>(event);
        if (!firstLocalPath(dragEvent->mimeData()).isEmpty()) {
            dragEvent->acceptProposedAction();
            return true;
        }
        break;
    }
    case QEvent::Drop: {
        auto *dropEvent = static_cast<QDropEvent *>(event);
        const QString path = firstLocalPath(dropEvent->mimeData());
        if (path.isEmpty()) {
            dropEvent->ignore();
        } else {
            openImage_(path);
            dropEvent->acceptProposedAction();
        }
        return true;
    }
    default:
        break;
    }
    return QObject::eventFilter(watched, event);
}

} // namespace ketupaview::ui
