#pragma once

#include "../performance/navigation_performance.h"

#include <ketupaview/core/image_cache_budget.h>

#include <QCache>
#include <QElapsedTimer>
#include <QImage>
#include <QObject>
#include <QSize>
#include <QString>

#include <functional>

class QTimer;

namespace ketupaview::ui {

// Owns the high-quality (smooth) downscaled copies of the image shown by
// ImageCanvas. It decides when a full-resolution rescale runs:
//  - a newly set image is rescaled immediately so it first appears sharp,
//    unless it replaced the previous image quickly (fast navigation): then it
//    is drawn with painter smoothing and rescaled once navigation pauses, so
//    images scrolled past never pay for an exact rescale;
//  - while the target size keeps changing (zoom, resize) the previous scaled
//    image is reused and one exact rescale runs after a short quiet period;
//  - exact results are kept in a cost-bounded cache keyed by source identity
//    and device-pixel size, so revisiting an image or size is free.
// The canvas computes the device-pixel target size and only draws the result.
class ScaledImageProvider final : public QObject {
    Q_OBJECT

public:
    // targetSize returns the current device-pixel target, or an invalid size
    // when no high-quality downscale is needed. refined is called after a
    // deferred rescale so the owner can repaint.
    ScaledImageProvider(std::function<QSize()> targetSize, std::function<void()> refined,
                        QObject *parent);

    // Replaces the source pixels (new image or animation frame) and drops the
    // current scaled image. The retained cache is kept.
    void setSource(QImage image);
    // Identity of the source revision for the retained cache; empty disables
    // retention for this source (e.g. animations).
    void setCacheIdentity(QString identity);
    // Drops the current scaled image, e.g. after a scaling-mode change.
    void invalidate();

    // Image to draw for the requested device-pixel size. It may temporarily
    // be the previous size while a deferred refinement is pending.
    [[nodiscard]] const QImage &imageFor(const QSize &targetSize,
                                         NavigationOperationId traceOperation);

    void setMaximumCostKiB(int costKiB);
    [[nodiscard]] int cacheCostKiB() const noexcept;
    [[nodiscard]] int rescaleCount() const noexcept;
    [[nodiscard]] QSize lastRescaleSize() const noexcept;

    // Quiet period after the last zoom/resize step before the exact rescale.
    static constexpr int SettleMilliseconds = 120;
    // A source replaced sooner than this after the previous one counts as
    // fast navigation and defers its first exact rescale.
    static constexpr int RapidSourceChangeMilliseconds = 500;

private:
    [[nodiscard]] QString cacheKey(const QSize &targetSize) const;
    [[nodiscard]] bool takeCached(const QSize &targetSize, NavigationOperationId traceOperation);
    void render(const QSize &targetSize, NavigationOperationId traceOperation);
    void refine();

    std::function<QSize()> targetSize_;
    std::function<void()> refined_;
    QImage source_;
    QString identity_;
    QImage current_;
    QSize currentSize_;
    QSize pendingSize_;
    QElapsedTimer sourceChangedClock_;
    bool deferFirstRender_ = false;
    QTimer *settleTimer_ = nullptr;
    QCache<QString, QImage> retained_{ketupaview::DefaultScaledImageCacheBudgetKiB};
    bool retentionEnabled_ = true;
    int rescaleCount_ = 0;
    QSize lastRescaleSize_;
};

} // namespace ketupaview::ui
