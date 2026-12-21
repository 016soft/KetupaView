#pragma once

#include "../performance/navigation_performance.h"

#include <QSize>

namespace ketupaview::ui {

// The navigation-trace stages of the image view: CanvasImageSet when a
// traced operation's image is set, and once that image is painted, the
// viewport size, the paint time and FirstPaint (which completes the
// operation in the trace). An untraced image (operation 0) records nothing.
class CanvasFirstPaintTrace final {
public:
    // The image of `operationId` was set; `imageBytes` and `hasImage`
    // describe it. A null image is never awaited for a first paint.
    void imageSet(NavigationOperationId operationId, qint64 imageBytes, bool hasImage);
    // The operation whose first paint is awaited, or 0.
    [[nodiscard]] NavigationOperationId pendingOperation() const noexcept
    {
        return operationId_;
    }
    // The timestamp to pass to painted(); 0 while tracing is off.
    [[nodiscard]] static qint64 paintStartedNs() noexcept;
    // An image was painted; records the first paint of the pending operation.
    void painted(qint64 paintStartedNs, QSize viewport, qint64 imageBytes);

private:
    NavigationOperationId operationId_ = 0;
    qint64 imageSetNs_ = 0;
};

} // namespace ketupaview::ui
