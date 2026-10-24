#include "image_loading_controller.h"

#include "image_load_generation.h"
#include "image_source_catalog.h"
#include "../performance/navigation_trace_session.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QPointer>
#include <QThread>

#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>
#include <utility>

namespace ketupaview::ui {

ImageLoadingController::ImageLoadingController(QObject *parent,
                                               ImageLoadingFileOperations operations)
    : QObject(parent)
    , operations_(std::move(operations))
{
    threadPool_.setMaxThreadCount(3);
    imageThreadPool_.setMaxThreadCount(2);
    archiveThreadPool_.setMaxThreadCount(2);
    folderThreadPool_.setMaxThreadCount(2);
    prefetchThreadPool_.setMaxThreadCount(1);
    if (!operations_.listFolder) {
        operations_.listFolder = folderImages;
    }
    if (!operations_.listArchive) {
        operations_.listArchive = ketupaview::archive::listImages;
    }
    if (!operations_.getRevision) {
        operations_.getRevision = collectionRevision;
    }
    if (!operations_.decode) {
        operations_.decode = decodeImage;
    }
}

template <typename Result, typename Worker, typename Completion>
void ImageLoadingController::runAsync(QThreadPool &pool, Worker worker, Completion completion)
{
    ++pendingLoads_;
    auto *watcher = new QFutureWatcher<Result>(this);
    connect(watcher, &QFutureWatcher<Result>::finished, this,
            [this, watcher, completion = std::move(completion)]() mutable {
                Result result = watcher->result();
                watcher->deleteLater();
                --pendingLoads_;
                completion(std::move(result));
            });
    watcher->setFuture(QtConcurrent::run(&pool, std::move(worker)));
}

void ImageLoadingController::requestImage(const ImageReference &source, bool resetSequence,
                                          bool autoOrientation, ImageReadyCallback callback,
                                          NavigationOperationId operationId)
{
    cancelPrefetch();
    if (operationId == 0 && NavigationPerformance::enabled()) {
        operationId = NavigationPerformance::beginOperation();
    }
    const quint64 generation = beginImageLoad();
    const bool trace = NavigationPerformance::enabled();
    const qint64 revisionStarted = trace ? NavigationPerformance::nowNs() : 0;
    const CollectionRevision revision = sourceRevision(source);
    if (trace) {
        NavigationPerformance::record(operationId, NavigationPerfStage::GuiSourceRevision,
                                      revisionStarted, revision.valid ? 1 : 0,
                                      revision.valid);
    }
    ImageReference imageSource = source;
    if (revision.valid) {
        imageSource.sourceSizeBytes = revision.sizeBytes;
        imageSource.sourceModifiedTimeMs = revision.modifiedTimeMs;
    }
    const QString cacheKey = decodedImageCacheKey(imageSource, autoOrientation,
                                                  maxArchiveImageEntryBytes_, revision);
    const qint64 cacheLookupStarted = trace ? NavigationPerformance::nowNs() : 0;
    if (!mayBeAnimatedSource(imageSource)) {
        if (QImage *image = imageCache_.object(cacheKey)) {
            pendingImageRequest_.reset();
            if (trace) {
                NavigationPerformance::record(operationId,
                                              NavigationPerfStage::ImageCacheLookup,
                                              cacheLookupStarted, 1, true);
                NavigationPerformance::instant(operationId,
                                               NavigationPerfStage::ImageCacheHit,
                                               image->sizeInBytes());
            }
            ImageDecodeResult result;
            result.image = *image;
            result.format = imageFormatFromSource(imageSource);
            if (trace) {
                NavigationPerformance::instant(operationId,
                                               NavigationPerfStage::ImageReady,
                                               image->sizeInBytes(), true);
            }
            callback(imageSource, std::move(result), resetSequence, true);
            return;
        }
    }
    if (trace) {
        NavigationPerformance::record(operationId, NavigationPerfStage::ImageCacheLookup,
                                      cacheLookupStarted, 0, false);
        NavigationPerformance::instant(operationId, NavigationPerfStage::ImageCacheMiss);
    }

    PendingImageRequest request{imageSource, resetSequence, autoOrientation,
                                std::move(callback), operationId, generation, cacheKey,
                                revision, maxArchiveImageEntryBytes_};
    if (activeImageRequestCount_ >= imageThreadPool_.maxThreadCount()) {
        // Keep only the newest queued foreground decode. Active work is logically
        // invalidated by its generation token and will not be displayed.
        if (pendingImageRequest_) {
            PendingImageRequest superseded = std::move(*pendingImageRequest_);
            pendingImageRequest_.reset();
            NavigationPerformance::OperationScope operationScope(superseded.operationId);
            superseded.callback(superseded.source, {}, superseded.resetSequence, false);
            if (pendingImageRequest_) {
                request.callback(request.source, {}, request.resetSequence, false);
                return;
            }
        }
        pendingImageRequest_ = std::move(request);
        return;
    }
    startImageRequest(std::move(request));
}

void ImageLoadingController::startImageRequest(PendingImageRequest request)
{
    ++activeImageRequestCount_;
    const auto generationToken = imageGenerationToken_;
    const auto getRevision = operations_.getRevision;
    const auto decode = operations_.decode;
    const ImageReference workerSource = request.source;
    const quint64 workerGeneration = request.generation;
    const bool workerAutoOrientation = request.autoOrientation;
    const std::int64_t workerArchiveLimit = request.maxArchiveImageEntryBytes;
    const NavigationOperationId workerOperationId = request.operationId;
    const CollectionRevision workerRevision = request.revision;
    PendingImageRequest completionRequest = std::move(request);
    const bool trace = NavigationPerformance::enabled();
    const qint64 queuedAt = trace ? NavigationPerformance::nowNs() : 0;
    QPointer<ImageLoadingController> guard(this);
    runAsync<ImageDecodeResult>(imageThreadPool_,
        [source = workerSource, generation = workerGeneration, generationToken,
         autoOrientation = workerAutoOrientation,
         maxArchiveImageEntryBytes = workerArchiveLimit,
         operationId = workerOperationId, queuedAt, trace = NavigationPerformance::enabled(),
         revision = workerRevision, getRevision, decode] {
            NavigationPerformance::OperationScope operationScope(
                operationId, NavigationPerfThread::ImageWorker);
            if (trace) {
                NavigationPerformance::record(operationId, NavigationPerfStage::WorkerQueueWait,
                                              queuedAt);
            }
            ImageDecodeResult result;
            const qint64 decodeStarted = trace ? NavigationPerformance::nowNs() : 0;
            detail::runIfGenerationCurrent(
                generationToken, generation,
                [&] { result = decode(source, autoOrientation, maxArchiveImageEntryBytes); });
            if (trace) {
                NavigationPerformance::record(operationId, NavigationPerfStage::ImageDecode,
                                              decodeStarted, result.image.sizeInBytes(),
                                              !result.image.isNull());
            }
            if (!result.image.isNull() && revision.valid) {
                const QString sourcePath = fromUtf8Path(source.containerPath);
                const qint64 verificationStarted = trace
                    ? NavigationPerformance::nowNs()
                    : 0;
                const CollectionRevision after = source.isArchiveEntry()
                    ? getRevision(sourcePath, CollectionKind::Archive)
                    : [&] {
                          const QFileInfo info(sourcePath);
                          const QDateTime modified = info.lastModified();
                          return info.isFile() && modified.isValid()
                              ? CollectionRevision{info.size(), modified.toMSecsSinceEpoch(), true}
                               : CollectionRevision{};
                      }();
                if (trace) {
                    NavigationPerformance::record(
                        operationId, NavigationPerfStage::WorkerSourceRevision,
                        verificationStarted, after.valid ? 1 : 0, after.valid);
                }
                if (after != revision) {
                    result.image = {};
                    result.animationData.clear();
                    result.error = QCoreApplication::translate(
                        "ImageLoadingController", "Image source changed while loading");
                    if (trace) {
                        NavigationPerformance::instant(operationId,
                                                       NavigationPerfStage::ImageCacheStale);
                    }
                }
            }
            if (trace) {
                result.workerCompletedAtNs = NavigationPerformance::nowNs();
            }
            return result;
        },
        [guard, request = std::move(completionRequest)](
            ImageDecodeResult result) mutable {
            if (!guard) {
                return;
            }
            const bool current = request.generation == guard->imageGeneration_;
            NavigationPerformance::OperationScope operationScope(request.operationId);
            if (current && request.revision.valid && !result.image.isNull() && !result.animated &&
                !mayBeAnimatedSource(request.source)) {
                guard->cacheImageByKey(request.cacheKey, result.image);
            }
            if (NavigationPerformance::enabled()) {
                if (result.workerCompletedAtNs > 0) {
                    NavigationPerformance::record(
                        request.operationId, NavigationPerfStage::ImageReady,
                        result.workerCompletedAtNs, result.image.sizeInBytes(),
                        !result.image.isNull());
                } else {
                    NavigationPerformance::instant(request.operationId,
                                                   NavigationPerfStage::ImageReady,
                                                   result.image.sizeInBytes(),
                                                   !result.image.isNull());
                }
            }
            request.callback(request.source, std::move(result), request.resetSequence, current);
            if (!guard) {
                return;
            }
            --guard->activeImageRequestCount_;
            if (guard->pendingImageRequest_ &&
                guard->activeImageRequestCount_ < guard->imageThreadPool_.maxThreadCount()) {
                PendingImageRequest pending = std::move(*guard->pendingImageRequest_);
                guard->pendingImageRequest_.reset();
                if (pending.generation == guard->imageGeneration_) {
                    guard->startImageRequest(std::move(pending));
                }
            }
        });
}

void ImageLoadingController::requestArchiveListing(const QString &path,
                                                   const QStringList &extensions,
                                                   ArchiveReadyCallback callback,
                                                   NavigationOperationId operationId,
                                                   CollectionRevision expectedRevision)
{
    const bool trace = NavigationPerformance::enabled();
    PendingArchiveListing request{path, extensions, std::move(callback), operationId,
                                  expectedRevision,
                                  trace ? NavigationPerformance::nowNs() : 0, trace};
    if (activeArchiveListingCount_ < archiveThreadPool_.maxThreadCount()) {
        startArchiveListing(std::move(request));
    } else {
        // Keep a single newest queued listing. Superseded owners invalidate their
        // callback epochs before requesting replacement work.
        if (pendingArchiveListing_) {
            NavigationTraceSession::completeOperation(
                pendingArchiveListing_->operationId, QStringLiteral("coalesced"));
        }
        pendingArchiveListing_ = std::move(request);
    }
}

void ImageLoadingController::startArchiveListing(PendingArchiveListing request)
{
    ++activeArchiveListingCount_;
    const auto listArchive = operations_.listArchive;
    const auto getRevision = operations_.getRevision;
    runAsync<ketupaview::archive::ListingResult>(archiveThreadPool_,
        [path = request.path, extensions = request.extensions, listArchive, getRevision,
         operationId = request.operationId, queuedAt = request.queuedAt,
         trace = request.tracing, expectedRevision = request.expectedRevision] {
            NavigationPerformance::OperationScope operationScope(
                operationId, NavigationPerfThread::ArchiveWorker);
            if (trace) {
                NavigationPerformance::record(operationId,
                                              NavigationPerfStage::WorkerQueueWait, queuedAt);
            }
            const qint64 listingStarted = trace ? NavigationPerformance::nowNs() : 0;
            const CollectionRevision before = expectedRevision.valid
                ? expectedRevision
                : getRevision(path, CollectionKind::Archive);
            auto result = listArchive(path, extensions);
            const CollectionRevision after = getRevision(path, CollectionKind::Archive);
            if (before != after && (before.valid || after.valid)) {
                result.images.clear();
                result.error = QCoreApplication::translate("ArchiveErrors", "Archive changed while its contents were being listed");
            }
            result.archiveSizeBytes = before.sizeBytes;
            result.archiveModifiedTimeMs = before.modifiedTimeMs;
            if (trace) {
                NavigationPerformance::record(
                    operationId, NavigationPerfStage::CandidateArchiveListing, listingStarted,
                    static_cast<qint64>(result.images.size()), result.error.isEmpty());
            }
            return result;
        },
        [this, operationId = request.operationId, callback = std::move(request.callback)](
            ketupaview::archive::ListingResult result) mutable {
            --activeArchiveListingCount_;
            NavigationPerformance::OperationScope operationScope(operationId);
            callback(std::move(result));
            if (pendingArchiveListing_ &&
                activeArchiveListingCount_ < archiveThreadPool_.maxThreadCount()) {
                PendingArchiveListing pending = std::move(*pendingArchiveListing_);
                pendingArchiveListing_.reset();
                startArchiveListing(std::move(pending));
            }
        });
}

void ImageLoadingController::requestFolderListing(const QString &path,
                                                  FolderReadyCallback callback,
                                                  NavigationOperationId operationId,
                                                  CollectionRevision expectedRevision)
{
    const bool trace = NavigationPerformance::enabled();
    PendingFolderListing request{path, std::move(callback), operationId, expectedRevision,
                                 trace ? NavigationPerformance::nowNs() : 0, trace};
    if (activeFolderListingCount_ < folderThreadPool_.maxThreadCount()) {
        startFolderListing(std::move(request));
    } else {
        if (pendingFolderListing_) {
            NavigationTraceSession::completeOperation(
                pendingFolderListing_->operationId, QStringLiteral("coalesced"));
        }
        pendingFolderListing_ = std::move(request);
    }
}

void ImageLoadingController::startFolderListing(PendingFolderListing request)
{
    ++activeFolderListingCount_;
    const auto listFolder = operations_.listFolder;
    const auto getRevision = operations_.getRevision;
    runAsync<FolderListingResult>(folderThreadPool_,
        [path = request.path, listFolder, getRevision,
         operationId = request.operationId, queuedAt = request.queuedAt,
         trace = request.tracing, expectedRevision = request.expectedRevision] {
            NavigationPerformance::OperationScope operationScope(
                operationId, NavigationPerfThread::FolderWorker);
            if (trace) {
                NavigationPerformance::record(operationId, NavigationPerfStage::WorkerQueueWait,
                                              queuedAt);
            }
            const qint64 listingStarted = trace ? NavigationPerformance::nowNs() : 0;
            const CollectionRevision before = expectedRevision.valid
                ? expectedRevision
                : getRevision(path, CollectionKind::Directory);
            auto pages = listFolder(path);
            const CollectionRevision after = getRevision(path, CollectionKind::Directory);
            const bool stable = before == after || (!before.valid && !after.valid);
            if (!stable) {
                pages.clear();
            }
            if (trace) {
                NavigationPerformance::record(operationId,
                                              NavigationPerfStage::CandidateFolderListing,
                                              listingStarted,
                                              static_cast<qint64>(pages.size()));
            }
            return FolderListingResult{std::move(pages), before.valid ? before : after, stable};
        },
        [this, operationId = request.operationId, callback = std::move(request.callback)](
            FolderListingResult result) mutable {
            --activeFolderListingCount_;
            NavigationPerformance::OperationScope operationScope(operationId);
            callback(std::move(result));
            if (pendingFolderListing_ &&
                activeFolderListingCount_ < folderThreadPool_.maxThreadCount()) {
                PendingFolderListing pending = std::move(*pendingFolderListing_);
                pendingFolderListing_.reset();
                startFolderListing(std::move(pending));
            }
        });
}

void ImageLoadingController::requestCollectionRevision(const QString &path, CollectionKind kind,
                                                       RevisionReadyCallback callback,
                                                       NavigationOperationId operationId)
{
    const auto getRevision = operations_.getRevision;
    const bool trace = NavigationPerformance::enabled();
    const qint64 queuedAt = trace ? NavigationPerformance::nowNs() : 0;
    runAsync<CollectionRevision>(threadPool_,
        [path, kind, getRevision, operationId, queuedAt, trace] {
            NavigationPerformance::OperationScope operationScope(
                operationId, kind == CollectionKind::Archive
                                 ? NavigationPerfThread::ArchiveWorker
                                 : NavigationPerfThread::FolderWorker);
            if (trace) {
                NavigationPerformance::record(operationId, NavigationPerfStage::WorkerQueueWait,
                                              queuedAt);
            }
            const qint64 started = trace ? NavigationPerformance::nowNs() : 0;
            const CollectionRevision revision = getRevision(path, kind);
            if (trace) {
                NavigationPerformance::record(operationId,
                NavigationPerfStage::CollectionFingerprint,
                                              started, revision.valid ? 1 : 0,
                                              revision.valid);
            }
            return revision;
        },
        [operationId, callback = std::move(callback)](CollectionRevision revision) mutable {
            NavigationPerformance::OperationScope operationScope(operationId);
            callback(revision);
        });
}

void ImageLoadingController::requestCollections(const ImageReference &source,
                                                CollectionsReadyCallback callback,
                                                NavigationOperationId operationId)
{
    const quint64 generation = ++collectionGeneration_;
    const CollectionDiscoveryOperations operations = operations_.collectionDiscovery;
    const bool trace = NavigationPerformance::enabled();
    const qint64 queuedAt = trace ? NavigationPerformance::nowNs() : 0;
    runAsync<CollectionDiscoveryResult>(threadPool_,
        [source, operations, operationId, queuedAt, trace] {
            NavigationPerformance::OperationScope operationScope(
                operationId, NavigationPerfThread::FolderWorker);
            if (trace) {
                NavigationPerformance::record(operationId, NavigationPerfStage::WorkerQueueWait,
                                              queuedAt);
            }
            return collectionsForSource(source, operations);
        },
        [this, generation, operationId, callback = std::move(callback)](
            CollectionDiscoveryResult result) mutable {
            if (generation == collectionGeneration_) {
                NavigationPerformance::OperationScope operationScope(operationId);
                callback(std::move(result));
            } else {
                NavigationTraceSession::completeOperation(
                    operationId, QStringLiteral("cancelled_stale"));
            }
        });
}

void ImageLoadingController::setCollectionNavigationBusy(bool busy) noexcept
{
    if (busy && !collectionNavigationBusy_) {
        cancelPrefetch();
    }
    collectionNavigationBusy_ = busy;
}

void ImageLoadingController::prefetchNeighbors(const ImageSequence &sequence,
                                               bool autoOrientation)
{
    if (collectionNavigationBusy_) {
        NavigationPerformance::instant(NavigationPerformance::currentOperation(),
                                       NavigationPerfStage::PrefetchSkippedBusy);
        return;
    }
    if (!sequence.hasCurrent()) {
        return;
    }

    ImageSequence previous = sequence;
    if (previous.previous()) {
        prefetchImage(previous.currentPage(), autoOrientation);
    }
    ImageSequence next = sequence;
    if (next.next()) {
        prefetchImage(next.currentPage(), autoOrientation);
    }
}

QImage *ImageLoadingController::cachedImage(const ImageReference &source,
                                            bool autoOrientation)
{
    const bool trace = NavigationPerformance::enabled();
    const NavigationOperationId operationId = NavigationPerformance::currentOperation();
    const qint64 started = trace ? NavigationPerformance::nowNs() : 0;
    const CollectionRevision revision = sourceRevision(source);
    if (trace) {
        NavigationPerformance::record(operationId, NavigationPerfStage::GuiSourceRevision,
                                      started, revision.valid ? 1 : 0, revision.valid);
    }
    const QString key = decodedImageCacheKey(source, autoOrientation,
                                             maxArchiveImageEntryBytes_,
                                             revision);
    return imageCache_.object(key);
}

void ImageLoadingController::cacheImage(const ImageReference &source, const QImage &image,
                                        bool autoOrientation)
{
    const bool trace = NavigationPerformance::enabled();
    const NavigationOperationId operationId = NavigationPerformance::currentOperation();
    const qint64 started = trace ? NavigationPerformance::nowNs() : 0;
    const CollectionRevision revision = sourceRevision(source);
    if (trace) {
        NavigationPerformance::record(operationId, NavigationPerfStage::GuiSourceRevision,
                                      started, revision.valid ? 1 : 0, revision.valid);
    }
    const QString key = decodedImageCacheKey(source, autoOrientation,
                                             maxArchiveImageEntryBytes_,
                                             revision);
    cacheImageByKey(key, image);
}

void ImageLoadingController::cacheImageByKey(const QString &cacheKey, const QImage &image)
{
    const qint64 costKiB = (image.sizeInBytes() + 1023) / 1024;
    if (costKiB > 0 && costKiB <= imageCache_.maxCost()) {
        imageCache_.insert(cacheKey, new QImage(image),
                           static_cast<int>(costKiB));
    }
}

int ImageLoadingController::pendingLoadCount() const noexcept
{
    return pendingLoads_;
}

bool ImageLoadingController::currentImageRequestPending() const noexcept
{
    return activeImageRequestCount_ > 0 || pendingImageRequest_.has_value();
}

bool ImageLoadingController::waitForPendingLoads(int timeoutMilliseconds)
{
    QElapsedTimer timer;
    timer.start();
    while (pendingLoads_ > 0 && timer.elapsed() < timeoutMilliseconds) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(1);
    }
    QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    return pendingLoads_ == 0;
}

void ImageLoadingController::setCacheMaximumCostKiB(int costKiB)
{
    imageCache_.setMaxCost(std::max(0, costKiB));
}

int ImageLoadingController::cacheMaximumCostKiB() const noexcept
{
    return imageCache_.maxCost();
}

int ImageLoadingController::cacheCostKiB() const noexcept
{
    return imageCache_.totalCost();
}

void ImageLoadingController::setMaxArchiveImageEntryBytes(std::int64_t maxBytes) noexcept
{
    const std::int64_t updated = std::max<std::int64_t>(0, maxBytes);
    if (updated != maxArchiveImageEntryBytes_) {
        cancelPrefetch();
        maxArchiveImageEntryBytes_ = updated;
    }
}

quint64 ImageLoadingController::beginImageLoad()
{
    const quint64 generation = ++imageGeneration_;
    imageGenerationToken_->store(generation, std::memory_order_release);
    return generation;
}

void ImageLoadingController::cancelPrefetch() noexcept
{
    const quint64 generation = ++prefetchGeneration_;
    prefetchGenerationToken_->store(generation, std::memory_order_release);
}

void ImageLoadingController::cancelCurrentImageRequest() noexcept
{
    (void)beginImageLoad();
    if (pendingImageRequest_) {
        PendingImageRequest cancelled = std::move(*pendingImageRequest_);
        pendingImageRequest_.reset();
        cancelled.callback(cancelled.source, {}, cancelled.resetSequence, false);
    }
}

void ImageLoadingController::cancelQueuedArchiveListings() noexcept
{
    if (pendingArchiveListing_) {
        NavigationTraceSession::completeOperation(
            pendingArchiveListing_->operationId, QStringLiteral("cancelled_stale"));
    }
    pendingArchiveListing_.reset();
}

void ImageLoadingController::cancelQueuedFolderListings() noexcept
{
    if (pendingFolderListing_) {
        NavigationTraceSession::completeOperation(
            pendingFolderListing_->operationId, QStringLiteral("cancelled_stale"));
    }
    pendingFolderListing_.reset();
}

CollectionRevision ImageLoadingController::sourceRevision(const ImageReference &source) const
{
    const QString path = fromUtf8Path(source.containerPath);
    if (source.isArchiveEntry()) {
        return operations_.getRevision(path, CollectionKind::Archive);
    }
    const QFileInfo info(path);
    const QDateTime modified = info.lastModified();
    if (!info.exists() || !info.isFile() || !modified.isValid()) {
        return {};
    }
    return {info.size(), modified.toMSecsSinceEpoch(), true};
}

QString ImageLoadingController::decodedImageCacheKey(
    const ImageReference &source, bool autoOrientation, std::int64_t archiveLimitBytes,
    const CollectionRevision &revision) const
{
    QString key = fromUtf8Path(source.cacheKey());
    key.append(QChar(0));
    key.append(autoOrientation ? QLatin1Char('1') : QLatin1Char('0'));
    key.append(QChar(0));
    key.append(QString::number(revision.valid ? revision.sizeBytes : -1));
    key.append(QChar(0));
    key.append(QString::number(revision.valid ? revision.modifiedTimeMs : -1));
    key.append(QChar(0));
    key.append(QString::number(archiveLimitBytes));
    return key;
}

void ImageLoadingController::prefetchImage(const ImageReference &source, bool autoOrientation)
{
    const NavigationOperationId operationId = NavigationPerformance::currentOperation();
    const bool trace = NavigationPerformance::enabled();
    const qint64 revisionStarted = trace ? NavigationPerformance::nowNs() : 0;
    const CollectionRevision revision = sourceRevision(source);
    if (trace) {
        NavigationPerformance::record(operationId, NavigationPerfStage::PrefetchRevision,
                                      revisionStarted, revision.valid ? 1 : 0,
                                      revision.valid);
    }
    const QString cacheKey = decodedImageCacheKey(source, autoOrientation,
                                                  maxArchiveImageEntryBytes_,
                                                  revision);
    if (source.containerPath.empty()) {
        return;
    }
    if (mayBeAnimatedSource(source)) {
        NavigationPerformance::instant(operationId,
                                       NavigationPerfStage::PrefetchSkippedAnimated);
        return;
    }
    if (imageCache_.object(cacheKey) != nullptr) {
        NavigationPerformance::instant(operationId,
                                       NavigationPerfStage::PrefetchSkippedCached);
        return;
    }
    if (prefetchingImages_.contains(cacheKey) || prefetchingImages_.size() >= 2) {
        NavigationPerformance::instant(operationId,
                                       NavigationPerfStage::PrefetchSkippedLimit,
                                       prefetchingImages_.size());
        return;
    }

    prefetchingImages_.insert(cacheKey);
    const std::int64_t maxArchiveImageEntryBytes = maxArchiveImageEntryBytes_;
    const auto getRevision = operations_.getRevision;
    const auto decode = operations_.decode;
    const quint64 generation = prefetchGeneration_;
    const auto generationToken = prefetchGenerationToken_;
    const qint64 queuedAt = trace ? NavigationPerformance::nowNs() : 0;
    if (trace) {
        NavigationPerformance::instant(operationId, NavigationPerfStage::PrefetchQueued);
    }
    runAsync<ImageDecodeResult>(prefetchThreadPool_,
        [source, autoOrientation, maxArchiveImageEntryBytes, operationId, trace, revision,
         queuedAt,
         getRevision, decode, generation, generationToken] {
            NavigationPerformance::OperationScope operationScope(
                operationId, NavigationPerfThread::PrefetchWorker);
            if (trace) {
                NavigationPerformance::record(operationId, NavigationPerfStage::WorkerQueueWait,
                                              queuedAt);
            }
            const qint64 started = trace ? NavigationPerformance::nowNs() : 0;
            ImageDecodeResult result;
            const qint64 decodeStarted = trace ? NavigationPerformance::nowNs() : 0;
            detail::runIfGenerationCurrent(
                generationToken, generation,
                [&] { result = decode(source, autoOrientation, maxArchiveImageEntryBytes); });
            if (trace) {
                NavigationPerformance::record(operationId,
                                              NavigationPerfStage::PrefetchDecode,
                                              decodeStarted, result.image.sizeInBytes(),
                                              !result.image.isNull());
            }
            if (trace && generationToken->load(std::memory_order_acquire) != generation) {
                NavigationPerformance::instant(operationId,
                                               NavigationPerfStage::PrefetchCancelled);
            }
            if (!result.image.isNull() && revision.valid) {
                const QString sourcePath = fromUtf8Path(source.containerPath);
                const qint64 verificationStarted = trace
                    ? NavigationPerformance::nowNs()
                    : 0;
                const CollectionRevision after = source.isArchiveEntry()
                    ? getRevision(sourcePath, CollectionKind::Archive)
                    : [&] {
                          const QFileInfo info(sourcePath);
                          const QDateTime modified = info.lastModified();
                          return info.isFile() && modified.isValid()
                              ? CollectionRevision{info.size(), modified.toMSecsSinceEpoch(), true}
                               : CollectionRevision{};
                      }();
                if (trace) {
                    NavigationPerformance::record(
                        operationId, NavigationPerfStage::PrefetchWorkerRevision,
                        verificationStarted, after.valid ? 1 : 0, after.valid);
                }
                if (after != revision) {
                    result.image = {};
                }
            }
            if (trace) {
                NavigationPerformance::record(operationId,
                                              NavigationPerfStage::PrefetchFinished, started,
                                              result.image.sizeInBytes(),
                                              !result.image.isNull());
            }
            return result;
        },
        [this, cacheKey, generation, revisionValid = revision.valid](ImageDecodeResult result) {
            prefetchingImages_.remove(cacheKey);
            if (generation == prefetchGeneration_ && revisionValid && !result.image.isNull()) {
                cacheImageByKey(cacheKey, result.image);
            }
        });
}

} // namespace ketupaview::ui
