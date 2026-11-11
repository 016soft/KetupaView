#include "image_navigation_controller.h"

#include "../image/image_loading_controller.h"
#include "../image/image_source_catalog.h"
#include "archive_open_target.h"
#include "image_page_sequence_controller.h"
#include "../performance/navigation_trace_session.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QPointer>
#include <QTimer>

#include <ketupaview/archive/archive_format.h>
#include <ketupaview/core/collection_path.h>

#include <algorithm>
#include <utility>

namespace ketupaview::ui {
namespace {

QString normalizedLocation(const QString &location)
{
    return normalizedCollectionPath(location);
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
    , catalog_(imageLoader, this)
    , attempt_(imageLoader, catalog_, collectionState_, imageRequest_, statusMessage_,
               [this](bool pending) { sourceChangePending_ = pending; }, this)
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
    return catalog_.navigator().count();
}

QString ImageNavigationController::currentCollectionLocation() const
{
    const ImageCollection *current = catalog_.navigator().current();
    return current == nullptr ? QString()
                              : fromUtf8Path(current->location);
}

std::optional<QString> ImageNavigationController::adjacentCollectionLocation(bool forward) const
{
    if (!catalog_.navigator().hasCurrent()) {
        return std::nullopt;
    }
    const auto index = catalog_.navigator().adjacentIndex(
        catalog_.navigator().currentIndex(), forward);
    const ImageCollection *collection = index ? catalog_.navigator().at(*index) : nullptr;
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
    return catalog_.state() == CollectionCatalog::State::Loading;
}

bool ImageNavigationController::pageListingPending() const noexcept
{
    return pageSequenceController_->listingPending();
}

bool ImageNavigationController::navigationBusy() const noexcept
{
    return sourceChangePending_ || attempt_.active();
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

void ImageNavigationController::supportedFormatsChanged()
{
    collectionState_.clearListings();
    pageSequenceController_->reloadPages();
}

void ImageNavigationController::setListingCacheMaximumCostKiB(int costKiB)
{
    collectionState_.setListingCacheMaximumCostKiB(costKiB);
}

std::shared_ptr<const std::vector<ImageReference>> ImageNavigationController::cacheFolderListing(
    const QString &folderPath, const CollectionRevision &revision,
    quint64 pageFormatsRevision, std::vector<ImageReference> pages)
{
    return collectionState_.storeFolderPages(folderPath, revision, pageFormatsRevision,
                                             std::move(pages));
}

bool ImageNavigationController::imageLoadFailed(const ImageReference &source,
                                                NavigationOperationId operationId)
{
    const CollectionNavigationAttempt::PendingTarget *target = attempt_.pendingTarget();
    if (target != nullptr && target->operationId == operationId &&
        normalizedLocation(collectionLocationForSource(source)) ==
            normalizedLocation(target->location)) {
        attempt_.candidateImageFailed(source, operationId);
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
    const quint64 formatsRevision = imageLoader_->pageFormats().revision;
    QPointer<ImageNavigationController> guard(this);
    imageLoader_->requestArchiveListing(
        path,
        [guard, path, restoreRememberedPosition, operationId, selectionGeneration, formatsRevision,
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

            std::vector<ImageReference> pages = archiveListingPages(path, listing);
            const auto cachedPages = guard->collectionState_.storeArchivePages(
                path, {listing.archiveSizeBytes, listing.archiveModifiedTimeMs,
                       listing.archiveSizeBytes >= 0 && listing.archiveModifiedTimeMs >= 0},
                formatsRevision, std::move(pages));
            if (!cachedPages || cachedPages->empty()) {
                guard->sourceSelectionFailed();
                return;
            }

            const ArchiveOpenTarget target = selectArchiveOpenTarget(
                *cachedPages, requestedEntryPath, requestedIndex, [&] {
                    return guard->collectionState_.preferredPage(
                        *cachedPages, path, restoreRememberedPosition &&
                                               guard->rememberCollectionPosition_);
                });
            if (!target.error.isEmpty()) {
                guard->statusMessage_(target.error, 8000);
                guard->sourceSelectionFailed();
                return;
            }
            if (!target.page.containerPath.empty()) {
                guard->imageRequest_(target.page, true, operationId);
            }
        }, operationId);
}

void ImageNavigationController::sourceSelectionStarted(NavigationOperationId operationId)
{
    if (sourceSelectionOperationId_ != 0 && sourceSelectionOperationId_ != operationId) {
        NavigationTraceSession::completeOperation(sourceSelectionOperationId_,
                                                  TraceOutcome::ReplacedByNewer);
    }
    attempt_.completeTrace(TraceOutcome::ReplacedByNewer);
    if (pendingIntent_) {
        NavigationTraceSession::completeOperation(pendingIntent_->operationId,
                                                  TraceOutcome::ReplacedByNewer);
    }
    sourceSelectionOperationId_ = operationId != 0 ? operationId
                                                   : NavigationPerformance::beginOperation();
    catalog_.invalidate();
    attempt_.invalidate();
    ++sourceSelectionGeneration_;
    imageLoader_->cancelCurrentImageRequest();
    imageLoader_->cancelQueuedArchiveListings();
    imageLoader_->cancelQueuedFolderListings();
    pageSequenceController_->cancelPendingListing();
    pendingIntent_.reset();
    attempt_.clear();
    catalog_.beginSourceSelection();
    sourceChangePending_ = true;
    imageLoader_->setCollectionNavigationBusy(true);
}

void ImageNavigationController::sourceSelectionFailed()
{
    catalog_.invalidate();
    attempt_.invalidate();
    if (pendingIntent_) {
        NavigationTraceSession::completeOperation(pendingIntent_->operationId,
                                                  TraceOutcome::Unavailable);
        pendingIntent_.reset();
    }
    attempt_.clear();
    pageSequenceController_->cancelPendingListing();
    sourceChangePending_ = false;
    NavigationTraceSession::completeOperation(sourceSelectionOperationId_,
                                              TraceOutcome::Error);
    if (!lastCurrentSource_.containerPath.empty()) {
        updateCollectionNavigator(lastCurrentSource_, sourceSelectionOperationId_);
        return;
    }
    catalog_.markError();
    imageLoader_->setCollectionNavigationBusy(false);
}

void ImageNavigationController::clearCurrentSource()
{
    catalog_.invalidate();
    attempt_.invalidate();
    ++sourceSelectionGeneration_;
    if (pendingIntent_) {
        NavigationTraceSession::completeOperation(pendingIntent_->operationId,
                                                  TraceOutcome::Cancelled);
        pendingIntent_.reset();
    }
    attempt_.completeTrace(TraceOutcome::Cancelled);
    attempt_.clear();
    if (sourceSelectionOperationId_ != 0) {
        NavigationTraceSession::completeOperation(sourceSelectionOperationId_,
                                                  TraceOutcome::Cancelled);
    }
    sourceSelectionOperationId_ = 0;
    sourceChangePending_ = false;
    catalog_.reset();
    lastCurrentSource_ = {};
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
    const CollectionNavigationAttempt::PendingTarget *target = attempt_.pendingTarget();
    if (target != nullptr && target->operationId == operationId &&
        normalizedLocation(sourceLocation) == normalizedLocation(target->location) &&
        normalizedLocation(QFileInfo(target->location).absolutePath()) ==
            normalizedLocation(catalog_.parentDirectory())) {
        lastCurrentSource_ = source;
        pageSequenceController_->setCurrentSourceFromListing(source, target->pages);
        catalog_.commitCollection(target->candidateIndex, sourceLocation);
        sourceChangePending_ = false;
        attempt_.clear();
        attempt_.invalidate();
        imageLoader_->setCollectionNavigationBusy(true);
        const quint64 committedAttemptGeneration = attempt_.generation();
        const quint64 sourceGeneration = sourceSelectionGeneration_;
        QPointer<ImageNavigationController> guard(this);
        QTimer::singleShot(0, this, [guard, committedAttemptGeneration, sourceGeneration] {
            if (!guard || guard->attempt_.generation() != committedAttemptGeneration ||
                guard->sourceSelectionGeneration_ != sourceGeneration ||
                guard->attempt_.active() || guard->attempt_.pendingTarget() != nullptr) {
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

void ImageNavigationController::setPositionStoreDirectory(QString directory, QByteArray key)
{
    collectionState_.setPositionStore(std::move(directory), std::move(key));
}

bool ImageNavigationController::persistCurrentPosition(
    const ImageReference &source, std::size_t lastPageIndex, std::size_t totalPages,
    bool rememberCollectionPosition)
{
    return collectionState_.recordPagePosition(source, lastPageIndex, totalPages,
                                               rememberCollectionPosition);
}

bool ImageNavigationController::flushPositions(int timeoutMilliseconds)
{
    return collectionState_.flushPagePositions(timeoutMilliseconds);
}

void ImageNavigationController::setPositionLimit(int maximumEntries)
{
    collectionState_.setPositionLimit(maximumEntries);
}

void ImageNavigationController::countStoredPositions(std::function<void(int)> done)
{
    collectionState_.countStoredPositions(std::move(done));
}

void ImageNavigationController::clearStoredPositions(std::function<void(int)> done)
{
    collectionState_.clearStoredPositions(std::move(done));
}

void ImageNavigationController::restoreCurrentSequence(const ImageReference &source)
{
    pageSequenceController_->restoreCurrentSequence(source,
                                                    NavigationPerformance::currentOperation());
}

void ImageNavigationController::setCollectionBoundary(NavigationBoundary boundary)
{
    catalog_.setBoundary(boundary);
}

void ImageNavigationController::setRememberCollectionPosition(bool rememberCollectionPosition)
{
    rememberCollectionPosition_ = rememberCollectionPosition;
}

void ImageNavigationController::navigatePage(bool forward, NavigationBoundary boundary,
                                             NavigationOperationId operationId)
{
    if (sourceChangePending_ || attempt_.active()) {
        NavigationPerformance::instant(operationId, NavigationPerfStage::NavigationState, 2);
        showStatus(QCoreApplication::translate("MainWindow", "Opening collection…"), 3000);
        NavigationTraceSession::completeOperation(operationId, TraceOutcome::IgnoredBusy);
        return;
    }
    pageSequenceController_->navigatePage(forward, boundary, operationId);
}

void ImageNavigationController::navigateToBoundary(bool lastImage,
                                                   NavigationOperationId operationId)
{
    if (sourceChangePending_ || attempt_.active()) {
        NavigationPerformance::instant(operationId, NavigationPerfStage::NavigationState, 2);
        showStatus(QCoreApplication::translate("MainWindow", "Opening collection…"), 3000);
        NavigationTraceSession::completeOperation(operationId, TraceOutcome::IgnoredBusy);
        return;
    }
    pageSequenceController_->navigateToBoundary(lastImage, operationId);
}

bool ImageNavigationController::navigateToIndex(std::size_t index,
                                                NavigationOperationId operationId)
{
    if (sourceChangePending_ || attempt_.active()) {
        NavigationTraceSession::completeOperation(operationId, TraceOutcome::IgnoredBusy);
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
                                   static_cast<qint64>(catalog_.state()));
    const ImageSequence &currentSequence = pageSequenceController_->sequence();
    rememberCurrentPosition(currentSequence.hasCurrent() ? currentSequence.currentPage()
                                                         : ImageReference{},
                            rememberCollectionPosition);
    if (catalog_.state() == CollectionCatalog::State::Loading) {
        // Coalesce rapid input to the most recent direction and preference.
        if (pendingIntent_) {
            NavigationTraceSession::completeOperation(pendingIntent_->operationId,
                                                      TraceOutcome::ReplacedByNewer);
        }
        pendingIntent_ = NavigationIntent{forward, rememberCollectionPosition, operationId};
        NavigationPerformance::instant(operationId, NavigationPerfStage::NavigationState, 1);
        showStatus(QCoreApplication::translate("MainWindow", "Finding neighboring collections…"), 0);
        return;
    }
    if (attempt_.active()) {
        NavigationPerformance::instant(operationId, NavigationPerfStage::NavigationState, 2);
        showStatus(QCoreApplication::translate("MainWindow", "Opening collection…"), 3000);
        NavigationTraceSession::completeOperation(operationId, TraceOutcome::IgnoredBusy);
        return;
    }
    if (catalog_.state() == CollectionCatalog::State::Error ||
        catalog_.state() == CollectionCatalog::State::Uninitialized) {
        NavigationPerformance::instant(operationId, NavigationPerfStage::NavigationState, 3);
        showStatus(QCoreApplication::translate(
                       "MainWindow",
                       "Cannot find neighboring collections; the parent folder is unavailable."),
                   5000);
        NavigationTraceSession::completeOperation(operationId, TraceOutcome::Unavailable);
        return;
    }
    if (!catalog_.navigator().hasCurrent()) {
        NavigationPerformance::instant(operationId, NavigationPerfStage::NavigationState, 4);
        showStatus(QCoreApplication::translate(
                       "MainWindow",
                       "Cannot find neighboring collections; the current location is not in the catalog."),
                   5000);
        NavigationTraceSession::completeOperation(operationId, TraceOutcome::Unavailable);
        return;
    }

    attempt_.start(forward, rememberCollectionPosition, operationId);
}

void ImageNavigationController::updateCollectionNavigator(const ImageReference &source,
                                                           NavigationOperationId operationId)
{
    imageLoader_->setCollectionNavigationBusy(true);
    catalog_.load(source, operationId,
                  [this, operationId](const CollectionCatalog::LoadOutcome &outcome) {
        if (!outcome.ready) {
            if (pendingIntent_) {
                NavigationTraceSession::completeOperation(pendingIntent_->operationId,
                                                          TraceOutcome::Unavailable);
            }
            pendingIntent_.reset();
            imageLoader_->setCollectionNavigationBusy(false);
            statusMessage_(outcome.message, outcome.timeoutMilliseconds);
            if (outcome.completesOperation) {
                NavigationTraceSession::completeOperation(operationId,
                                                          TraceOutcome::Unavailable);
            }
            return;
        }
        imageLoader_->setCollectionNavigationBusy(false);
        if (pendingIntent_) {
            const NavigationIntent intent = *pendingIntent_;
            pendingIntent_.reset();
            navigateCollection(intent.forward, intent.rememberPosition, intent.operationId);
        }
    });
}

void ImageNavigationController::showStatus(const QString &message, int timeoutMilliseconds)
{
    statusMessage_(message, timeoutMilliseconds);
}

} // namespace ketupaview::ui
