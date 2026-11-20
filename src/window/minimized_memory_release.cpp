#include "minimized_memory_release.h"

#include "../app/process_heap.h"

#include <QEvent>
#include <QWidget>

#include <utility>

namespace ketupaview::ui {

MinimizedMemoryRelease::MinimizedMemoryRelease(QWidget &window, Callbacks callbacks,
                                               QObject *parent)
    : QObject(parent)
    , window_(window)
    , callbacks_(std::move(callbacks))
{
    window_.installEventFilter(this);
}

bool MinimizedMemoryRelease::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == &window_ && event->type() == QEvent::WindowStateChange) {
        windowStateChanged();
    }
    return QObject::eventFilter(watched, event);
}

void MinimizedMemoryRelease::windowStateChanged()
{
    if (window_.isMinimized()) {
        if (!released_ && callbacks_.enabled && callbacks_.enabled()) {
            released_ = true;
            if (callbacks_.release) {
                callbacks_.release();
            }
            ketupaview::app::releaseFreeHeapMemory();
        }
    } else if (released_) {
        released_ = false;
        if (callbacks_.restored) {
            callbacks_.restored();
        }
    }
}

} // namespace ketupaview::ui
