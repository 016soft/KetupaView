#include "scaled_image_provider.h"

#include <ketupaview/core/viewer_preferences.h>

#include <QTimer>

#include <algorithm>
#include <utility>

namespace ketupaview::ui {

ScaledImageProvider::ScaledImageProvider(std::function<QSize()> targetSize,
                                         std::function<void()> refined, QObject *parent)
    : QObject(parent)
    , targetSize_(std::move(targetSize))
    , refined_(std::move(refined))
    , retentionEnabled_(qEnvironmentVariableIntValue(
                            "KETUPAVIEW_PERF_DISABLE_SCALED_IMAGE_CACHE") != 1)
{
    settleTimer_ = new QTimer(this);
    settleTimer_->setSingleShot(true);
    settleTimer_->setInterval(SettleMilliseconds);
    connect(settleTimer_, &QTimer::timeout, this, &ScaledImageProvider::refine);
}

void ScaledImageProvider::setSource(QImage image)
{
    deferFirstRender_ = sourceChangedClock_.isValid() &&
                        sourceChangedClock_.elapsed() < RapidSourceChangeMilliseconds;
    sourceChangedClock_.start();
    source_ = std::move(image);
    invalidate();
}

void ScaledImageProvider::setCacheIdentity(QString identity)
{
    identity_ = std::move(identity);
}

void ScaledImageProvider::invalidate()
{
    current_ = {};
    currentSize_ = {};
    settleTimer_->stop();
}

const QImage &ScaledImageProvider::imageFor(const QSize &targetSize,
                                            NavigationOperationId traceOperation)
{
    if (!current_.isNull() && currentSize_ == targetSize) {
        return current_;
    }
    if (takeCached(targetSize, traceOperation)) {
        return current_;
    }
    if (current_.isNull() && deferFirstRender_) {
        // Fast navigation: draw the source with painter smoothing for now. A
        // newer source stops the timer, which cancels this image's rescale.
        if (pendingSize_ != targetSize || !settleTimer_->isActive()) {
            pendingSize_ = targetSize;
            settleTimer_->start();
        }
        return source_;
    }
    if (current_.isNull()) {
        // A newly shown image renders at full quality immediately.
        render(targetSize, traceOperation);
    } else if (pendingSize_ != targetSize || !settleTimer_->isActive()) {
        // During zoom or resize keep drawing the previous scaled image and
        // refine once the size has settled. Only a new size restarts the
        // quiet period; plain repaints do not.
        pendingSize_ = targetSize;
        settleTimer_->start();
    }
    return current_;
}

void ScaledImageProvider::setMaximumCostKiB(int costKiB)
{
    retained_.setMaxCost(std::max(0, costKiB));
}

int ScaledImageProvider::cacheCostKiB() const noexcept
{
    return retained_.totalCost();
}

int ScaledImageProvider::rescaleCount() const noexcept
{
    return rescaleCount_;
}

QSize ScaledImageProvider::lastRescaleSize() const noexcept
{
    return lastRescaleSize_;
}

QString ScaledImageProvider::cacheKey(const QSize &targetSize) const
{
    if (!retentionEnabled_ || identity_.isEmpty()) {
        return {};
    }
    // Key format kept from the canvas implementation: identity, NUL, WxH,
    // NUL, scaling mode (always high quality here).
    QString key = identity_;
    key.append(QChar(0));
    key.append(QString::number(targetSize.width()));
    key.append(QLatin1Char('x'));
    key.append(QString::number(targetSize.height()));
    key.append(QChar(0));
    key.append(QString::number(static_cast<int>(ketupaview::ImageScalingMode::HighQuality)));
    return key;
}

bool ScaledImageProvider::takeCached(const QSize &targetSize,
                                     NavigationOperationId traceOperation)
{
    const QString key = cacheKey(targetSize);
    if (key.isEmpty()) {
        return false;
    }
    QImage *cached = retained_.object(key);
    if (cached == nullptr) {
        return false;
    }
    if (NavigationPerformance::enabled()) {
        NavigationPerformance::instant(traceOperation, NavigationPerfStage::ScaledImageCacheHit,
                                       cached->sizeInBytes());
    }
    current_ = *cached;
    currentSize_ = targetSize;
    return true;
}

void ScaledImageProvider::render(const QSize &targetSize, NavigationOperationId traceOperation)
{
    const QString key = cacheKey(targetSize);
    const bool trace = NavigationPerformance::enabled();
    const qint64 scaleStarted = trace ? NavigationPerformance::nowNs() : 0;
    if (trace && !key.isEmpty()) {
        NavigationPerformance::instant(traceOperation, NavigationPerfStage::ScaledImageCacheMiss);
    }
    current_ = source_.scaled(targetSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    currentSize_ = targetSize;
    ++rescaleCount_;
    lastRescaleSize_ = targetSize;
    if (trace) {
        NavigationPerformance::record(traceOperation, NavigationPerfStage::ScaledImageScale,
                                      scaleStarted, current_.sizeInBytes());
    }
    if (key.isEmpty()) {
        return;
    }
    const qint64 costKiB = (current_.sizeInBytes() + 1023) / 1024;
    if (costKiB > 0 && costKiB <= retained_.maxCost()) {
        retained_.insert(key, new QImage(current_), static_cast<int>(costKiB));
    }
}

void ScaledImageProvider::refine()
{
    const QSize targetSize = targetSize_ ? targetSize_() : QSize();
    // The first paint of an image has already completed when this fires, so
    // there is no first-paint trace operation left to attribute it to.
    if (targetSize.isValid() && currentSize_ != targetSize && !takeCached(targetSize, 0)) {
        render(targetSize, 0);
    }
    if (refined_) {
        refined_();
    }
}

} // namespace ketupaview::ui
