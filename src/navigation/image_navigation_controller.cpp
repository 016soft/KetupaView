#include "image_navigation_controller.h"

#include "../image/image_loading_controller.h"
#include "../image/image_source_catalog.h"
#include "image_page_sequence_controller.h"
#include "../performance/navigation_trace_session.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QPointer>
#include <QTimer>

#include <algorithm>
#include <utility>

namespace ketupaview::ui {
namespace {

std::vector<ImageReference> referencesFromListing(
    const QString &archivePath, const ketupaview::archive::ListingResult &listing)
{
    std::vector<ImageReference> pages;
    pages.reserve(listing.images.size());
    for (const auto &image : listing.images) {
        pages.push_back({toUtf8Path(archivePath), toUtf8Path(image.path),
                         image.uncompressedSize, image.modifiedTimeSeconds,
                         listing.archiveSizeBytes, listing.archiveModifiedTimeMs,
                         image.zipCentralDirectoryIndex, listing.archiveSizeBytes,
                         listing.archiveModifiedTimeMs, image.zipCrc32});
    }
    return pages;
}

QString normalizedLocation(QString location)
{
    location = QDir::cleanPath(QDir::fromNativeSeparators(location));
#if defined(Q_OS_WIN)
    location = location.toCaseFolded();
#endif
    return location;
}

} // namespace

ImageNavigationController::ImageNavigationController(ImageLoadingController *imageLoader,
                                                     ImageRequest imageRequest,
                                                     StatusMessage statusMessage,
                                                     QObject *parent)
    : QObject(parent)
    , imageLoader_(imageLoader)
    , imageRequest_(std::move(imageRequest))
    , statusMessage_(std::move(statusMessage))
{
    pageSequenceController_ = new ImagePageSequenceController(
        imageLoader_, &collectionState_, imageRequest_, statusMessage_, this);
}

ImageSequence &ImageNavigationController::sequence() noexcept
{
    return pageSequenceController_->sequence();
}

const ImageSequence &ImageNavigationController::sequence() const noexcept
{
    return pageSequenceController_->sequence();
}

std::size_t ImageNavigationController::collectionCount() const noexcept
{
    return collectionNavigator_.count();
}

QString ImageNavigationController::currentCollectionLocation() const
{
    const ImageCollection *current = collectionNavigator_.current();
    return current == nullptr ? QString()
                              : fromUtf8Path(current->location);
}

std::optional<QString> ImageNavigationController::adjacentCollectionLocation(bool forward) const
{
    if (!collectionNavigator_.hasCurrent()) {
        return std::nullopt;
    }
    const auto index = collectionNavigator_.adjacentIndex(
        collectionNavigator_.currentIndex(), forward);
    const ImageCollection *collection = index ? collectionNavigator_.at(*index) : nullptr;
    if (collection == nullptr) {
        return std::nullopt;
    }
    const QString location = fromUtf8Path(collection->location);
    return normalizedLocation(location) ==
                   normalizedLocation(currentCollectionLocation())
               ? std::nullopt
               : std::optional<QString>(location);
}

bool ImageNavigationController::collectionDiscoveryLoading() const noexcept
{
    return catalogState_ == CatalogState::Loading;
}

bool ImageNavigationController::pageListingPending() const noexcept
{
    return pageSequenceController_->listingPending();
}

bool ImageNavigationController::navigationBusy() const noexcept
{
    return sourceChangePending_ || navigationAttempt_.has_value();
}

void ImageNavigationController::setSequenceChangedCallback(SequenceChanged callback)
{
    pageSequenceController_->setSequenceChangedCallback(std::move(callback));
}

void ImageNavigationController::setBoundaryReachedCallback(BoundaryReached callback)
{
    pageSequenceController_->setBoundaryReachedCallback(std::move(callback));
}

void ImageNavigationController::clearArchivePages(const QString &archivePath)
{
    collectionState_.clearArchivePages(archivePath);
}

void ImageNavigationController::setListingCacheMaximumCostKiB(int costKiB)
{
    collectionState_.setListingCacheMaximumCostKiB(costKiB);
}

std::shared_ptr<const std::vector<ImageReference>> ImageNavigationController::cacheFolderListing(
    const QString &folderPath, const CollectionRevision &revision,
    std::vector<ImageReference> pages)
{
    return collectionState_.storeFolderPages(folderPath, revision, std::move(pages));
}

bool ImageNavigationController::imageLoadFailed(const ImageReference &source,
                                                NavigationOperationId operationId)
{
    if (pendingImageTarget_ && pendingImageTarget_->operationId == operationId &&
        normalizedLocation(collectionLocationForSource(source)) ==
            normalizedLocation(pendingImageTarget_->location)) {
        candidateImageFailed(source, operationId);
        return true;
    }
    if (sourceChangePending_ && operationId == sourceSelectionOperationId_) {
        sourceSelectionFailed();
    }
    return false;
}

qint64 ImageNavigationController::listingCacheEstimatedBytes() const noexcept
{
    return collectionState_.listingCacheEstimatedBytes();
}

int ImageNavigationController::listingCacheEntryCount() const noexcept
{
    return collectionState_.listingCacheEntryCount();
}

void ImageNavigationController::openArchive(const QString &path, bool restoreRememberedPosition,
                                            NavigationOperationId operationId,
                                            std::optional<std::size_t> requestedIndex,
                                            QString requestedEntryPath)
{
    if (operationId == 0) {
        operationId = sourceSelectionOperationId_ != 0
                          ? sourceSelectionOperationId_
                          : NavigationPerformance::beginOperation();
    }
    const quint64 selectionGeneration = sourceSelectionGeneration_;
    statusMessage_(
        QCoreApplication::translate("MainWindow", "Indexing archive %1…")
            .arg(QFileInfo(path).fileName()),
        0);
    const QStringList extensions = supportedImageExtensions();
    QPointer<ImageNavigationController> guard(this);
    imageLoader_->requestArchiveListing(
        path, extensions,
        [guard, path, restoreRememberedPosition, operationId, selectionGeneration,
         requestedIndex, requestedEntryPath = std::move(requestedEntryPath)](
            ketupaview::archive::ListingResult listing) {
            if (!guard || selectionGeneration != guard->sourceSelectionGeneration_) {
                return;
            }
            if (!listing.error.isEmpty()) {
                guard->statusMessage_(QCoreApplication::translate("MainWindow", "Could not open archive: %1")
                                          .arg(listing.error),
                                      8000);
                guard->sourceSelectionFailed();
                return;
            }
            if (listing.images.empty()) {
                guard->statusMessage_(
                    QCoreApplication::translate("MainWindow",
                                                "No supported images in archive: %1")
                        .arg(path),
                    8000);
                guard->sourceSelectionFailed();
                return;
            }

            std::vector<ImageReference> pages = referencesFromListing(path, listing);
            const auto cachedPages = guard->collectionState_.storeArchivePages(
                path, {listing.archiveSizeBytes, listing.archiveModifiedTimeMs,
                       listing.archiveSizeBytes >= 0 && listing.archiveModifiedTimeMs >= 0},
                std::move(pages));
            if (!cachedPages || cachedPages->empty()) {
                guard->sourceSelectionFailed();
                return;
            }

            ImageReference target;
            if (!requestedEntryPath.isEmpty()) {
                QString normalizedEntry = QDir::cleanPath(
                    QDir::fromNativeSeparators(requestedEntryPath));
                const auto found = std::find_if(
                    cachedPages->cbegin(), cachedPages->cend(),
                    [&normalizedEntry](const ImageReference &candidate) {
                        return fromUtf8Path(candidate.entryPath) == normalizedEntry;
                    });
                if (found == cachedPages->cend()) {
                    guard->statusMessage_(
                        QCoreApplication::translate("MainWindow",
                                                    "Could not find the requested image in archive: %1")
                            .arg(requestedEntryPath),
                        8000);
                    guard->sourceSelectionFailed();
                    return;
                }
                target = *found;
            } else if (requestedIndex) {
                if (*requestedIndex >= cachedPages->size()) {
                    guard->statusMessage_(
                        QCoreApplication::translate("MainWindow",
                                                    "Archive image index is out of range: %1")
                            .arg(static_cast<qulonglong>(*requestedIndex)),
                        8000);
                    guard->sourceSelectionFailed();
                    return;
                }
                target = cachedPages->at(*requestedIndex);
            } else {
                target = guard->collectionState_.preferredPage(
                    *cachedPages, path, restoreRememberedPosition &&
                                           guard->rememberCollectionPosition_);
            }
            if (!target.containerPath.empty()) {
                guard->imageRequest_(target, true, operationId);
            }
        }, operationId);
}

void ImageNavigationController::sourceSelectionStarted(NavigationOperationId operationId)
{
    if (sourceSelectionOperationId_ != 0 && sourceSelectionOperationId_ != operationId) {
        NavigationTraceSession::completeOperation(sourceSelectionOperationId_,
                                                  QStringLiteral("replaced_by_newer"));
    }
    if (navigationAttempt_) {
        NavigationTraceSession::completeOperation(navigationAttempt_->operationId,
                                                  QStringLiteral("replaced_by_newer"));
    }
    if (pendingIntent_) {
        NavigationTraceSession::completeOperation(pendingIntent_->operationId,
                                                  QStringLiteral("replaced_by_newer"));
    }
    sourceSelectionOperationId_ = operationId != 0 ? operationId
                                                   : NavigationPerformance::beginOperation();
    ++catalogGeneration_;
    ++attemptGeneration_;
    ++sourceSelectionGeneration_;
    imageLoader_->cancelCurrentImageRequest();
    imageLoader_->cancelQueuedArchiveListings();
    imageLoader_->cancelQueuedFolderListings();
    pageSequenceController_->cancelPendingListing();
    pendingIntent_.reset();
    navigationAttempt_.reset();
    pendingImageTarget_.reset();
    catalogState_ = CatalogState::Loading;
    catalogLocation_.clear();
    catalogParentDirectory_.clear();
    sourceChangePending_ = true;
    collectionNavigator_.setCollections({}, {});
    imageLoader_->setCollectionNavigationBusy(true);
}

void ImageNavigationController::sourceSelectionFailed()
{
    ++catalogGeneration_;
    ++attemptGeneration_;
    if (pendingIntent_) {
        NavigationTraceSession::completeOperation(pendingIntent_->operationId,
                                                  QStringLiteral("unavailable"));
        pendingIntent_.reset();
    }
    navigationAttempt_.reset();
    pendingImageTarget_.reset();
    pageSequenceController_->cancelPendingListing();
    sourceChangePending_ = false;
    NavigationTraceSession::completeOperation(sourceSelectionOperationId_,
                                              QStringLiteral("error"));
    if (!lastCurrentSource_.containerPath.empty()) {
        updateCollectionNavigator(lastCurrentSource_, sourceSelectionOperationId_);
        return;
    }
    catalogState_ = CatalogState::Error;
    imageLoader_->setCollectionNavigationBusy(false);
}

void ImageNavigationController::clearCurrentSource()
{
    ++catalogGeneration_;
    ++attemptGeneration_;
    ++sourceSelectionGeneration_;
    if (pendingIntent_) {
        NavigationTraceSession::completeOperation(pendingIntent_->operationId,
                                                  QStringLiteral("cancelled"));
        pendingIntent_.reset();
    }
    if (navigationAttempt_) {
        NavigationTraceSession::completeOperation(navigationAttempt_->operationId,
                                                  QStringLiteral("cancelled"));
        navigationAttempt_.reset();
    }
    pendingImageTarget_.reset();
    if (sourceSelectionOperationId_ != 0) {
        NavigationTraceSession::completeOperation(sourceSelectionOperationId_,
                                                  QStringLiteral("cancelled"));
    }
    sourceSelectionOperationId_ = 0;
    sourceChangePending_ = false;
    catalogState_ = CatalogState::Uninitialized;
    catalogLocation_.clear();
    catalogParentDirectory_.clear();
    lastCurrentSource_ = {};
    collectionNavigator_.setCollections({}, {});
    imageLoader_->cancelCurrentImageRequest();
    imageLoader_->cancelQueuedArchiveListings();
    imageLoader_->cancelQueuedFolderListings();
    pageSequenceController_->clearCurrentSource();
    imageLoader_->setCollectionNavigationBusy(false);
}

void ImageNavigationController::setCurrentSource(const ImageReference &source,
                                                 NavigationOperationId operationId)
{
    if (operationId == 0) {
        operationId = NavigationPerformance::currentOperation();
    }
    if (operationId == 0) {
        operationId = sourceSelectionOperationId_;
    }
    const QString sourceLocation = collectionLocationForSource(source);
    if (pendingImageTarget_ && pendingImageTarget_->operationId == operationId &&
        normalizedLocation(sourceLocation) ==
            normalizedLocation(pendingImageTarget_->location) &&
        normalizedLocation(QFileInfo(pendingImageTarget_->location).absolutePath()) ==
            normalizedLocation(catalogParentDirectory_)) {
        lastCurrentSource_ = source;
        pageSequenceController_->setCurrentSourceFromListing(source, pendingImageTarget_->pages);
        (void)collectionNavigator_.select(pendingImageTarget_->candidateIndex);
        catalogLocation_ = sourceLocation;
        sourceChangePending_ = false;
        pendingImageTarget_.reset();
        navigationAttempt_.reset();
        ++attemptGeneration_;
        catalogState_ = CatalogState::Ready;
        imageLoader_->setCollectionNavigationBusy(true);
        const quint64 committedAttemptGeneration = attemptGeneration_;
        const quint64 sourceGeneration = sourceSelectionGeneration_;
        QPointer<ImageNavigationController> guard(this);
        QTimer::singleShot(0, this, [guard, committedAttemptGeneration, sourceGeneration] {
            if (!guard || guard->attemptGeneration_ != committedAttemptGeneration ||
                guard->sourceSelectionGeneration_ != sourceGeneration ||
                guard->navigationAttempt_ || guard->pendingImageTarget_) {
                return;
            }
            guard->imageLoader_->setCollectionNavigationBusy(false);
        });
        NavigationPerformance::instant(operationId, NavigationPerfStage::CatalogReuse);
        return;
    }

    lastCurrentSource_ = source;
    sourceChangePending_ = false;
    pageSequenceController_->setCurrentSource(source, operationId);
    updateCollectionNavigator(source, operationId);
}

void ImageNavigationController::rememberCurrentPosition(
    const ImageReference &source, bool rememberCollectionPosition)
{
    pageSequenceController_->rememberCurrentPosition(source, rememberCollectionPosition);
}

ImageReference ImageNavigationController::preferredPage(
    const std::vector<ImageReference> &pages, const QString &collectionLocation,
    bool rememberCollectionPosition) const
{
    return collectionState_.preferredPage(pages, collectionLocation,
                                          rememberCollectionPosition);
}

void ImageNavigationController::setPositionStoreDirectory(QString directory)
{
    collectionState_.setPositionStoreDirectory(std::move(directory));
}

bool ImageNavigationController::persistCurrentPosition(
    const ImageReference &source, std::size_t lastPageIndex, std::size_t totalPages,
    bool rememberCollectionPosition) const
{
    return collectionState_.persistPagePosition(source, lastPageIndex, totalPages,
                                                rememberCollectionPosition);
}

void ImageNavigationController::restoreCurrentSequence(const ImageReference &source)
{
    pageSequenceController_->restoreCurrentSequence(source,
                                                    NavigationPerformance::currentOperation());
}

void ImageNavigationController::setCollectionBoundary(NavigationBoundary boundary)
{
    collectionBoundary_ = boundary;
    if (collectionNavigator_.count() > 0) {
        collectionNavigator_.setBoundaryBehavior(
            boundary == NavigationBoundary::Wrap ? CollectionBoundaryBehavior::Wrap
                                                 : CollectionBoundaryBehavior::Stop);
    }
}

void ImageNavigationController::setRememberCollectionPosition(bool rememberCollectionPosition)
{
    rememberCollectionPosition_ = rememberCollectionPosition;
}

void ImageNavigationController::navigatePage(bool forward, NavigationBoundary boundary,
                                             NavigationOperationId operationId)
{
    if (sourceChangePending_ || navigationAttempt_) {
        NavigationPerformance::instant(operationId, NavigationPerfStage::NavigationState, 2);
        showStatus(QCoreApplication::translate("MainWindow", "Opening collection…"), 3000);
        NavigationTraceSession::completeOperation(operationId, QStringLiteral("ignored_busy"));
        return;
    }
    pageSequenceController_->navigatePage(forward, boundary, operationId);
}

void ImageNavigationController::navigateToBoundary(bool lastImage,
                                                   NavigationOperationId operationId)
{
    if (sourceChangePending_ || navigationAttempt_) {
        NavigationPerformance::instant(operationId, NavigationPerfStage::NavigationState, 2);
        showStatus(QCoreApplication::translate("MainWindow", "Opening collection…"), 3000);
        NavigationTraceSession::completeOperation(operationId, QStringLiteral("ignored_busy"));
        return;
    }
    pageSequenceController_->navigateToBoundary(lastImage, operationId);
}

bool ImageNavigationController::navigateToIndex(std::size_t index,
                                                NavigationOperationId operationId)
{
    if (sourceChangePending_ || navigationAttempt_) {
        NavigationTraceSession::completeOperation(operationId, QStringLiteral("ignored_busy"));
        return false;
    }
    return pageSequenceController_->navigateToIndex(index, operationId);
}

void ImageNavigationController::navigateCollection(bool forward,
                                                   bool rememberCollectionPosition,
                                                   NavigationOperationId operationId)
{
    if (operationId == 0) {
        operationId = NavigationPerformance::beginOperation();
    }
    NavigationPerformance::instant(operationId, NavigationPerfStage::CollectionIntent,
                                   forward ? 1 : -1);
    NavigationPerformance::instant(operationId, NavigationPerfStage::NavigationState,
                                   static_cast<qint64>(catalogState_));
    const ImageSequence &currentSequence = pageSequenceController_->sequence();
    rememberCurrentPosition(currentSequence.hasCurrent() ? currentSequence.currentPage()
                                                         : ImageReference{},
                            rememberCollectionPosition);
    if (catalogState_ == CatalogState::Loading) {
        // Coalesce rapid input to the most recent direction and preference.
        if (pendingIntent_) {
            NavigationTraceSession::completeOperation(pendingIntent_->operationId,
                                                      QStringLiteral("replaced_by_newer"));
        }
        pendingIntent_ = NavigationIntent{forward, rememberCollectionPosition, operationId};
        NavigationPerformance::instant(operationId, NavigationPerfStage::NavigationState, 1);
        showStatus(QCoreApplication::translate("MainWindow", "Finding neighboring collections…"), 0);
        return;
    }
    if (navigationAttempt_) {
        NavigationPerformance::instant(operationId, NavigationPerfStage::NavigationState, 2);
        showStatus(QCoreApplication::translate("MainWindow", "Opening collection…"), 3000);
        NavigationTraceSession::completeOperation(operationId, QStringLiteral("ignored_busy"));
        return;
    }
    if (catalogState_ == CatalogState::Error ||
        catalogState_ == CatalogState::Uninitialized) {
        NavigationPerformance::instant(operationId, NavigationPerfStage::NavigationState, 3);
        showStatus(QCoreApplication::translate(
                       "MainWindow",
                       "Cannot find neighboring collections; the parent folder is unavailable."),
                   5000);
        NavigationTraceSession::completeOperation(operationId, QStringLiteral("unavailable"));
        return;
    }
    if (!collectionNavigator_.hasCurrent()) {
        NavigationPerformance::instant(operationId, NavigationPerfStage::NavigationState, 4);
        showStatus(QCoreApplication::translate(
                       "MainWindow",
                       "Cannot find neighboring collections; the current location is not in the catalog."),
                   5000);
        NavigationTraceSession::completeOperation(operationId, QStringLiteral("unavailable"));
        return;
    }

    navigationAttempt_ = NavigationAttempt{++attemptGeneration_, forward,
                                           rememberCollectionPosition,
                                           operationId,
                                            collectionNavigator_.currentIndex(), 0};
    NavigationPerformance::instant(operationId, NavigationPerfStage::NavigationState, 5);
    imageLoader_->setCollectionNavigationBusy(true);
    tryNextCollectionCandidate(attemptGeneration_);
}

void ImageNavigationController::updateCollectionNavigator(const ImageReference &source,
                                                           NavigationOperationId operationId)
{
    catalogLocation_ = collectionLocationForSource(source);
    catalogState_ = CatalogState::Loading;
    collectionNavigator_.setCollections({}, {});
    imageLoader_->setCollectionNavigationBusy(true);
    const quint64 generation = ++catalogGeneration_;
    QPointer<ImageNavigationController> guard(this);
    imageLoader_->requestCollections(
        source, [guard, generation, operationId](CollectionDiscoveryResult result) mutable {
            if (!guard || generation != guard->catalogGeneration_) {
                return;
            }
            if (result.currentLocation != guard->catalogLocation_) {
                guard->catalogState_ = CatalogState::Error;
                if (guard->pendingIntent_) {
                    NavigationTraceSession::completeOperation(guard->pendingIntent_->operationId,
                                                              QStringLiteral("unavailable"));
                }
                guard->pendingIntent_.reset();
                guard->imageLoader_->setCollectionNavigationBusy(false);
                guard->showStatus(QCoreApplication::translate(
                    "MainWindow", "Collection discovery returned a different source location"),
                    8000);
                NavigationTraceSession::completeOperation(operationId,
                                                          QStringLiteral("unavailable"));
                return;
            }
            if (result.status != CollectionDiscoveryResult::Status::Ready) {
                guard->catalogState_ = CatalogState::Error;
                if (guard->pendingIntent_) {
                    NavigationTraceSession::completeOperation(guard->pendingIntent_->operationId,
                                                              QStringLiteral("unavailable"));
                }
                guard->pendingIntent_.reset();
                guard->collectionNavigator_.setCollections({}, {});
                guard->imageLoader_->setCollectionNavigationBusy(false);
                const QString explanation = result.diagnostic.isEmpty()
                                                ? QCoreApplication::translate(
                                                      "MainWindow",
                                                      "The parent folder cannot be accessed to find neighboring collections. "
                                                      "The selected file may be available without permission to its "
                                                      "containing folder.")
                                                : result.diagnostic;
                guard->statusMessage_(explanation, 8000);
                NavigationTraceSession::completeOperation(operationId,
                                                          QStringLiteral("unavailable"));
                return;
            }

            guard->collectionNavigator_.setCollections(std::move(result.candidates),
                                                       toUtf8Path(result.currentLocation));
            guard->setCollectionBoundary(guard->collectionBoundary_);
            if (!guard->collectionNavigator_.hasCurrent()) {
                guard->catalogState_ = CatalogState::Error;
                if (guard->pendingIntent_) {
                    NavigationTraceSession::completeOperation(guard->pendingIntent_->operationId,
                                                              QStringLiteral("unavailable"));
                }
                guard->pendingIntent_.reset();
                guard->imageLoader_->setCollectionNavigationBusy(false);
                guard->showStatus(QCoreApplication::translate(
                    "MainWindow", "Cannot find the current collection in its parent folder"),
                    8000);
                return;
            }
            guard->catalogState_ = CatalogState::Ready;
            guard->catalogLocation_ = result.currentLocation;
            guard->catalogParentDirectory_ = result.parentDirectory;
            guard->imageLoader_->setCollectionNavigationBusy(false);
            if (guard->pendingIntent_) {
                const NavigationIntent intent = *guard->pendingIntent_;
                guard->pendingIntent_.reset();
                guard->navigateCollection(intent.forward, intent.rememberPosition,
                                          intent.operationId);
            }
        }, operationId);
}

void ImageNavigationController::tryNextCollectionCandidate(quint64 attemptGeneration)
{
    if (!navigationAttempt_ || navigationAttempt_->generation != attemptGeneration ||
        attemptGeneration != attemptGeneration_) {
        return;
    }
    NavigationAttempt &attempt = *navigationAttempt_;
    const std::size_t candidateCount = collectionNavigator_.count();
    if (candidateCount <= 1 || attempt.inspectedCandidates >= candidateCount - 1) {
        const QString message = attempt.inspectedCandidates == 0
                                    ? (attempt.forward
                                           ? QCoreApplication::translate(
                                                 "MainWindow", "Last image collection")
                                           : QCoreApplication::translate(
                                                 "MainWindow", "First image collection"))
                                    : QCoreApplication::translate(
                                          "MainWindow",
                                          "No readable collection in that direction");
        finishCollectionAttempt(message, 4000);
        return;
    }

    const std::size_t distance = attempt.inspectedCandidates + 1;
    const auto candidateIndex = collectionNavigator_.adjacentIndex(
        attempt.originIndex, attempt.forward, distance);
    if (!candidateIndex) {
        const QString message = attempt.inspectedCandidates == 0
                                    ? (attempt.forward
                                           ? QCoreApplication::translate(
                                                 "MainWindow", "Last image collection")
                                           : QCoreApplication::translate(
                                                 "MainWindow", "First image collection"))
                                    : QCoreApplication::translate(
                                          "MainWindow",
                                          "No readable collection in that direction");
        finishCollectionAttempt(message, 4000);
        return;
    }

    const ImageCollection *candidate = collectionNavigator_.at(*candidateIndex);
    ++attempt.inspectedCandidates;
    NavigationPerformance::instant(attempt.operationId, NavigationPerfStage::CandidateSelected,
                                   static_cast<qint64>(*candidateIndex));
    if (candidate == nullptr) {
        tryNextCollectionCandidate(attemptGeneration);
        return;
    }
    const QString location = fromUtf8Path(candidate->location);
    const CollectionKind kind = candidate->kind;
    const NavigationOperationId operationId = attempt.operationId;
    qint64 formatCode = 0;
    if (kind == CollectionKind::Archive) {
        const QString suffix = QFileInfo(location).suffix().toLower();
        formatCode = suffix == QStringLiteral("zip") ? 1
                     : suffix == QStringLiteral("cbz") ? 2
                     : suffix == QStringLiteral("7z") ? 3
                                                         : 5;
    }
    NavigationPerformance::instant(operationId, NavigationPerfStage::CollectionFormat,
                                   formatCode, kind == CollectionKind::Archive);
    const auto cachedSnapshot = collectionState_.listingSnapshot(location, kind);
    if (!cachedSnapshot) {
        if (NavigationPerformance::enabled()) {
            NavigationPerformance::instant(operationId, NavigationPerfStage::ListingCacheMiss);
        }
        requestCandidateListing(attemptGeneration, *candidateIndex, location, kind,
                                operationId);
        return;
    }

    QPointer<ImageNavigationController> guard(this);
    imageLoader_->requestCollectionRevision(
        location, kind,
        [guard, attemptGeneration, index = *candidateIndex, location, kind,
         operationId](CollectionRevision revision) mutable {
            if (!guard || !guard->navigationAttempt_ ||
                guard->navigationAttempt_->generation != attemptGeneration) {
                return;
            }
            const qint64 cacheLookupStarted = NavigationPerformance::enabled()
                                                  ? NavigationPerformance::nowNs()
                                                  : 0;
            auto cached = guard->collectionState_.cachedListing(location, kind, revision);
            if (NavigationPerformance::enabled()) {
                const bool hit = cached.status == CollectionListingCache::LookupStatus::Hit;
                NavigationPerformance::record(
                    operationId, NavigationPerfStage::ListingCacheLookup, cacheLookupStarted,
                    static_cast<qint64>(cached.status), hit);
                NavigationPerformance::instant(
                    operationId, hit ? NavigationPerfStage::ListingCacheHit
                                     : NavigationPerfStage::ListingCacheMiss,
                    cached.pages ? static_cast<qint64>(cached.pages->size()) : 0, hit);
            }
            if (cached.status == CollectionListingCache::LookupStatus::Hit) {
                guard->candidateListed(attemptGeneration, index, std::move(cached.pages),
                                       revision);
                return;
            }
            guard->requestCandidateListing(attemptGeneration, index, location, kind,
                                           operationId, revision);
        }, operationId);
}

void ImageNavigationController::requestCandidateListing(
    quint64 attemptGeneration, std::size_t candidateIndex, const QString &location,
    CollectionKind kind, NavigationOperationId operationId,
    CollectionRevision expectedRevision)
{
    QPointer<ImageNavigationController> guard(this);
    if (kind == CollectionKind::Archive) {
        imageLoader_->requestArchiveListing(
            location, supportedImageExtensions(),
            [guard, attemptGeneration, candidateIndex, location, expectedRevision](
                ketupaview::archive::ListingResult listing) mutable {
                if (!guard || !guard->navigationAttempt_ ||
                    guard->navigationAttempt_->generation != attemptGeneration) {
                    return;
                }
                if (!listing.error.isEmpty() || listing.images.empty()) {
                    guard->candidateListed(attemptGeneration, candidateIndex, {},
                                           expectedRevision);
                    return;
                }
                CollectionRevision revision{listing.archiveSizeBytes,
                                            listing.archiveModifiedTimeMs,
                                            listing.archiveSizeBytes >= 0 &&
                                                listing.archiveModifiedTimeMs >= 0};
                if (!revision.valid) {
                    revision = expectedRevision;
                }
                auto pages = referencesFromListing(location, listing);
                auto sharedPages = guard->collectionState_.storeArchivePages(
                    location, revision, std::move(pages));
                guard->candidateListed(attemptGeneration, candidateIndex,
                                       std::move(sharedPages), revision);
            }, operationId, expectedRevision);
        return;
    }

    imageLoader_->requestFolderListing(
        location, [guard, attemptGeneration, candidateIndex, location](
                      FolderListingResult listing) mutable {
            if (!guard || !guard->navigationAttempt_ ||
                guard->navigationAttempt_->generation != attemptGeneration) {
                return;
            }
            if (!listing.stable || listing.pages.empty()) {
                guard->candidateListed(attemptGeneration, candidateIndex, {}, listing.revision);
                return;
            }
            auto pages = guard->collectionState_.storeFolderPages(
                location, listing.revision, std::move(listing.pages));
            guard->candidateListed(attemptGeneration, candidateIndex, std::move(pages),
                                   listing.revision);
        }, operationId, expectedRevision);
}

void ImageNavigationController::candidateListed(quint64 attemptGeneration,
                                                std::size_t candidateIndex,
                                                std::shared_ptr<const std::vector<ImageReference>> pages,
                                                const CollectionRevision &revision)
{
    if (!navigationAttempt_ || navigationAttempt_->generation != attemptGeneration ||
        attemptGeneration != attemptGeneration_) {
        return;
    }
    if (!pages || pages->empty()) {
        NavigationPerformance::instant(navigationAttempt_->operationId,
                                       NavigationPerfStage::CandidateSkipped,
                                       static_cast<qint64>(candidateIndex));
        tryNextCollectionCandidate(attemptGeneration);
        return;
    }

    const ImageCollection *candidate = collectionNavigator_.at(candidateIndex);
    if (candidate == nullptr) {
        finishCollectionAttempt(QCoreApplication::translate(
                                    "MainWindow", "No readable collection in that direction"),
                                4000);
        return;
    }
    const QString location = fromUtf8Path(candidate->location);
    const bool rememberPosition = navigationAttempt_->rememberPosition;
    const ImageReference preferred = collectionState_.preferredPage(
        *pages, location, rememberPosition);
    const NavigationOperationId operationId = navigationAttempt_->operationId;
    if (preferred.containerPath.empty()) {
        finishCollectionAttempt(QCoreApplication::translate(
                                    "MainWindow", "No readable collection in that direction"),
                                4000);
        return;
    }

    pendingImageTarget_ = PendingImageTarget{attemptGeneration, candidateIndex, operationId,
                                             location, revision, std::move(pages)};
    sourceChangePending_ = true;
    imageLoader_->setCollectionNavigationBusy(true);
    imageRequest_(preferred, true, operationId);
}

void ImageNavigationController::candidateImageFailed(const ImageReference &source,
                                                     NavigationOperationId operationId)
{
    if (!pendingImageTarget_ || pendingImageTarget_->operationId != operationId ||
        normalizedLocation(collectionLocationForSource(source)) !=
            normalizedLocation(pendingImageTarget_->location) ||
        !navigationAttempt_ ||
        navigationAttempt_->generation != pendingImageTarget_->attemptGeneration) {
        return;
    }
    pendingImageTarget_.reset();
    sourceChangePending_ = false;
    NavigationPerformance::instant(operationId, NavigationPerfStage::CandidateSkipped);
    showStatus(QCoreApplication::translate(
                   "MainWindow", "Skipping a collection with unreadable images…"),
               2500);
    tryNextCollectionCandidate(navigationAttempt_->generation);
}

void ImageNavigationController::finishCollectionAttempt(const QString &message,
                                                        int timeoutMilliseconds)
{
    const NavigationOperationId operationId = navigationAttempt_
                                                   ? navigationAttempt_->operationId
                                                   : 0;
    const bool failedCandidate = navigationAttempt_ &&
                                 navigationAttempt_->inspectedCandidates > 0;
    navigationAttempt_.reset();
    ++attemptGeneration_;
    imageLoader_->setCollectionNavigationBusy(false);
    statusMessage_(message, timeoutMilliseconds);
    NavigationTraceSession::completeOperation(
        operationId, failedCandidate ? QStringLiteral("skipped_or_failed_candidate")
                                     : QStringLiteral("boundary"));
}

void ImageNavigationController::showStatus(const QString &message, int timeoutMilliseconds)
{
    statusMessage_(message, timeoutMilliseconds);
}

} // namespace ketupaview::ui
