#include "image_loading_controller.h"

#include "background_task.h"
#include "image_loading_operations.h"
#include "image_source_catalog.h"
#include "page_decode.h"
#include "../performance/image_trace.h"
#include "../performance/navigation_trace_session.h"
#include "../video/video_formats.h"

#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QThread>

#include <algorithm>
#include <utility>

namespace ketupaview::ui {

ImageLoadingController::ImageLoadingController(QObject *parent,
                                               ImageLoadingFileOperations operations)
    : QObject(parent)
    , operations_(withDefaultOperations(std::move(operations)))
    , prefetcher_(cache_, sourceRevisionReader(operations_.getRevision),
                  operations_.decodeForDisplay)
    , foreground_(cache_, prefetcher_, sharperImages_, loadingActivity_, imageThreadPool_,
                  threadPool_, cancellation_, pageDecodeOperations(),
                  [this](const ImageReference &source) {
                      return listings_.pageFormats().isVideo(source);
                  })
{
    sharperImages_.setOperations(pageDecodeOperations());
    threadPool_.setMaxThreadCount(3);
    imageThreadPool_.setMaxThreadCount(2);
    prefetcher_.setAdoptedHandler([this](const QString &cacheKey, ImageDecodeResult result) {
        foreground_.deliverAdoptedPrefetch(cacheKey, std::move(result));
    });
}

ImageLoadingController::~ImageLoadingController()
{
    cancellation_->store(true, std::memory_order_release);
    // listings_ clears its own pools when it is destroyed.
    for (QThreadPool *pool : {&imageThreadPool_, &threadPool_}) {
        pool->clear();
    }
}

bool ImageLoadingController::shutdown(int timeoutMilliseconds)
{
    cancellation_->store(true, std::memory_order_release);
    foreground_.stopRunningDecodes();
    const QDeadlineTimer deadline(timeoutMilliseconds);
    bool stopped = prefetcher_.shutdown(deadline);
    for (QThreadPool *pool : {&imageThreadPool_, &threadPool_}) {
        pool->clear();
    }
    stopped = listings_.shutdown(deadline) && stopped;
    for (QThreadPool *pool : {&imageThreadPool_, &threadPool_}) {
        stopped = pool->waitForDone(deadline) && stopped;
    }
    return stopped;
}

void ImageLoadingController::requestImage(const ImageReference &source, bool resetSequence,
                                          bool autoOrientation, ImageReadyCallback callback,
                                          NavigationOperationId operationId)
{
    foreground_.request(source, resetSequence, autoOrientation, std::move(callback), operationId,
                        maxArchiveImageEntryBytes_, displayDecodeTarget_);
}

void ImageLoadingController::requestArchiveListing(const QString &path,
                                                   ArchiveReadyCallback callback,
                                                   NavigationOperationId operationId,
                                                   CollectionRevision expectedRevision)
{
    listings_.requestArchiveListing(path, std::move(callback), operationId, expectedRevision);
}

void ImageLoadingController::requestFolderListing(const QString &path,
                                                  FolderReadyCallback callback,
                                                  NavigationOperationId operationId,
                                                  CollectionRevision expectedRevision)
{
    listings_.requestFolderListing(path, std::move(callback), operationId, expectedRevision);
}

void ImageLoadingController::requestCollectionRevision(const QString &path, CollectionKind kind,
                                                       RevisionReadyCallback callback,
                                                       NavigationOperationId operationId)
{
    listings_.requestCollectionRevision(path, kind, std::move(callback), operationId);
}

void ImageLoadingController::requestCollections(const ImageReference &source,
                                                CollectionsReadyCallback callback,
                                                NavigationOperationId operationId)
{
    listings_.requestCollections(source, std::move(callback), operationId);
}

void ImageLoadingController::requestOpenTarget(const QString &path,
                                               OpenTargetCallback callback)
{
    listings_.requestOpenTarget(path, std::move(callback));
}

void ImageLoadingController::setCollectionNavigationBusy(bool busy)
{
    if (busy && !collectionNavigationBusy_) {
        prefetcher_.cancel();
    }
    collectionNavigationBusy_ = busy;
    loadingActivity_.setCollectionNavigation(busy);
}

void ImageLoadingController::prefetchNeighbors(const ImageSequence &sequence,
                                               bool autoOrientation)
{
    if (collectionNavigationBusy_) {
        NavigationPerformance::instant(NavigationPerformance::currentOperation(),
                                       NavigationPerfStage::PrefetchSkippedBusy);
        return;
    }
    prefetcher_.prefetchAround(sequence, autoOrientation, maxArchiveImageEntryBytes_,
                               displayDecodeTarget_);
    prefetcher_.releaseDistantPages(sequence, autoOrientation, maxArchiveImageEntryBytes_);
}

bool ImageLoadingController::pageDecoded(const ImageReference &source, bool autoOrientation) const
{
    return cache_.object(DecodedImageCache::key(source, autoOrientation,
                                                maxArchiveImageEntryBytes_)) != nullptr;
}

void ImageLoadingController::requestSharperImage(
    const ImageReference &source, bool autoOrientation, QSize requiredSize,
    std::function<void(ImageDecodeResult)> callback)
{
    // Reduced as far as the required size allows, in whatever mode the
    // page was reduced; an empty size decodes the full image.
    const DisplayDecodeTarget target{requiredSize, ketupaview::ReducedDecoding::AllFormats};
    sharperImages_.request(source,
                           DecodedImageCache::key(source, autoOrientation,
                                                  maxArchiveImageEntryBytes_),
                           autoOrientation, maxArchiveImageEntryBytes_, target,
                           std::move(callback));
}

PageDecodeOperations ImageLoadingController::pageDecodeOperations() const
{
    return {sourceRevisionReader(operations_.getRevision), operations_.decodeForDisplay,
            operations_.loadVideo};
}

const QImage *ImageLoadingController::cachedImage(const ImageReference &source,
                                                  bool autoOrientation) const
{
    const DecodedImageCache::Entry *entry =
        cache_.object(DecodedImageCache::key(source, autoOrientation, maxArchiveImageEntryBytes_));
    return entry == nullptr ? nullptr : &entry->image;
}

void ImageLoadingController::cacheImage(const ImageReference &source, const QImage &image,
                                        bool autoOrientation,
                                        const CollectionRevision &revision)
{
    cache_.insert(DecodedImageCache::key(source, autoOrientation, maxArchiveImageEntryBytes_),
                  image, revision);
}

LoadingActivity &ImageLoadingController::loadingActivity() noexcept
{
    return loadingActivity_;
}

int ImageLoadingController::pendingLoadCount() const noexcept
{
    return foreground_.pendingTaskCount() + listings_.pendingCount() + prefetcher_.pendingCount() +
           sharperImages_.pendingCount();
}

bool ImageLoadingController::currentImageRequestPending() const noexcept
{
    return foreground_.requestPending();
}

bool ImageLoadingController::waitForPendingLoads(int timeoutMilliseconds)
{
    QElapsedTimer timer;
    timer.start();
    while (pendingLoadCount() > 0 && timer.elapsed() < timeoutMilliseconds) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(1);
    }
    QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    return pendingLoadCount() == 0;
}

void ImageLoadingController::setCacheMaximumCostKiB(int costKiB)
{
    cache_.setMaximumCostKiB(costKiB);
}

int ImageLoadingController::cacheMaximumCostKiB() const noexcept
{
    return cache_.maximumCostKiB();
}

int ImageLoadingController::cacheCostKiB() const noexcept
{
    return cache_.costKiB();
}

void ImageLoadingController::setMaxArchiveImageEntryBytes(std::int64_t maxBytes) noexcept
{
    const std::int64_t updated = std::max<std::int64_t>(0, maxBytes);
    if (updated != maxArchiveImageEntryBytes_) {
        prefetcher_.cancel();
        maxArchiveImageEntryBytes_ = updated;
    }
}

void ImageLoadingController::cancelCurrentImageRequest()
{
    foreground_.cancelCurrent();
}

void ImageLoadingController::setPageFormats(PageFormats formats)
{
    listings_.setPageFormats(std::move(formats));
}

const PageFormats &ImageLoadingController::pageFormats() const noexcept
{
    return listings_.pageFormats();
}

void ImageLoadingController::cancelQueuedArchiveListings() noexcept
{
    listings_.cancelQueuedArchiveListings();
}

void ImageLoadingController::cancelQueuedFolderListings() noexcept
{
    listings_.cancelQueuedFolderListings();
}

} // namespace ketupaview::ui
