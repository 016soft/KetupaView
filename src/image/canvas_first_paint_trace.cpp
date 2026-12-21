#include "canvas_first_paint_trace.h"

namespace ketupaview::ui {

void CanvasFirstPaintTrace::imageSet(NavigationOperationId operationId, qint64 imageBytes,
                                     bool hasImage)
{
    operationId_ = hasImage ? operationId : 0;
    imageSetNs_ = operationId_ != 0 && NavigationPerformance::enabled()
                      ? NavigationPerformance::nowNs()
                      : 0;
    if (operationId != 0) {
        NavigationPerformance::instant(operationId, NavigationPerfStage::CanvasImageSet,
                                       imageBytes, hasImage);
    }
}

qint64 CanvasFirstPaintTrace::paintStartedNs() noexcept
{
    return NavigationPerformance::enabled() ? NavigationPerformance::nowNs() : 0;
}

void CanvasFirstPaintTrace::painted(qint64 paintStartedNs, QSize viewport, qint64 imageBytes)
{
    if (operationId_ == 0) {
        return;
    }
    NavigationPerformance::instant(operationId_, NavigationPerfStage::CanvasViewportWidth,
                                   viewport.width());
    NavigationPerformance::instant(operationId_, NavigationPerfStage::CanvasViewportHeight,
                                   viewport.height());
    NavigationPerformance::record(operationId_, NavigationPerfStage::CanvasPaint,
                                  paintStartedNs, imageBytes, true);
    NavigationPerformance::record(operationId_, NavigationPerfStage::FirstPaint, imageSetNs_);
    operationId_ = 0;
    imageSetNs_ = 0;
}

} // namespace ketupaview::ui
