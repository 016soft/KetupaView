#include "sharper_image_loader.h"

#include "background_task.h"

#include <QPointer>

#include <utility>

namespace ketupaview::ui {

SharperImageLoader::SharperImageLoader(QObject *context, QThreadPool &pool,
                                       DecodedImageCache &cache,
                                       ketupaview::CancellationFlag shutdown)
    : context_(context)
    , pool_(pool)
    , cache_(cache)
    , shutdown_(std::move(shutdown))
{
}

void SharperImageLoader::setOperations(PageDecodeOperations operations)
{
    operations_ = std::move(operations);
}

void SharperImageLoader::request(const ImageReference &source, const QString &cacheKey,
                                 bool autoOrientation, std::int64_t archiveLimitBytes,
                                 const DisplayDecodeTarget &target, Callback callback)
{
    cancel();
    const ketupaview::CancellationFlag cancellation = ketupaview::makeCancellationFlag();
    current_ = cancellation;
    ++pending_;
    PageDecodeRequest decode;
    decode.source = source;
    decode.autoOrientation = autoOrientation;
    decode.archiveLimitBytes = archiveLimitBytes;
    // A target the reduction does not apply to decodes at full resolution.
    decode.display = target;
    decode.decodeStage = NavigationPerfStage::FullResolutionDecode;
    startBackgroundTask<ImageDecodeResult>(
        context_, pool_,
        [decode, operations = operations_, cancellation, shutdown = shutdown_] {
            const ketupaview::CancellationScope shutdownScope(shutdown);
            const ketupaview::CancellationScope scope(cancellation);
            NavigationPerformance::OperationScope operationScope(
                0, NavigationPerfThread::ImageWorker);
            return decodePageAtRevision(decode, operations,
                                        [] { return !ketupaview::cancellationRequested(); });
        },
        [this, cacheKey, cancellation, callback = std::move(callback)](
            ImageDecodeResult result) mutable {
            --pending_;
            if (current_ == cancellation) {
                current_.reset();
            }
            if (cancellation->load(std::memory_order_acquire)) {
                result = {};
            } else if (result.sourceRevision.valid && !result.image.isNull()) {
                cache_.insert(cacheKey, result.image, result.sourceRevision,
                              result.reducedForDisplay ? result.sourceSize : QSize());
            }
            callback(std::move(result));
        });
}

void SharperImageLoader::cancel() noexcept
{
    if (current_) {
        current_->store(true, std::memory_order_release);
        current_.reset();
    }
}

int SharperImageLoader::pendingCount() const noexcept
{
    return pending_;
}

} // namespace ketupaview::ui
