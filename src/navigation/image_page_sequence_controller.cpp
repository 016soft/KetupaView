#include "image_page_sequence_controller.h"

#include "../image/image_loading_controller.h"
#include "../image/image_source_catalog.h"
#include "../performance/navigation_trace_session.h"

#include <QCoreApplication>
#include <QPointer>

#include <utility>

namespace ketupaview::ui {

ImagePageSequenceController::ImagePageSequenceController(
    ImageLoadingController *imageLoader, ImageCollectionState *collectionState,
    ImageRequest imageRequest, StatusMessage statusMessage, QObject *parent)
    : QObject(parent)
    , imageLoader_(imageLoader)
    , collectionState_(collectionState)
    , imageRequest_(std::move(imageRequest))
    , statusMessage_(std::move(statusMessage))
{
}

ImageSequence &ImagePageSequenceController::sequence() noexcept
{
    return sequence_;
}

const ImageSequence &ImagePageSequenceController::sequence() const noexcept
{
    return sequence_;
}

bool ImagePageSequenceController::listingPending() const noexcept
{
    return listingPending_;
}

void ImagePageSequenceController::setSequenceChangedCallback(SequenceChanged callback)
{
    sequenceChanged_ = std::move(callback);
}

void ImagePageSequenceController::setBoundaryReachedCallback(BoundaryReached callback)
{
    boundaryReached_ = std::move(callback);
}

void ImagePageSequenceController::setCurrentSource(const ImageReference &source,
                                                   NavigationOperationId operationId)
{
    currentSource_ = source;
    sequence_.setPages(std::vector<ImageReference>{source}, source);
    if (sequenceChanged_) {
        sequenceChanged_();
    }
    loadPagesForSource(source, operationId);
}

void ImagePageSequenceController::setCurrentSourceFromListing(
    const ImageReference &source,
    std::shared_ptr<const std::vector<ImageReference>> pages)
{
    currentSource_ = source;
    ++listingGeneration_;
    listingPending_ = false;
    if (pendingPageIntent_) {
        NavigationTraceSession::completeOperation(pendingPageIntent_->operationId,
                                                  TraceOutcome::CancelledStale);
    }
    pendingPageIntent_.reset();
    reportPageIntentWait();
    if (!pages || pages->empty()) {
        pages = std::make_shared<const std::vector<ImageReference>>(1, source);
    }
    sequence_.setPages(std::move(pages), source);
    if (sequenceChanged_) {
        sequenceChanged_();
    }
}

void ImagePageSequenceController::clearCurrentSource()
{
    cancelPendingListing();
    currentSource_ = {};
    sequence_.setPages(std::vector<ImageReference>{}, {});
    if (sequenceChanged_) {
        sequenceChanged_();
    }
}

void ImagePageSequenceController::cancelPendingListing()
{
    ++listingGeneration_;
    listingPending_ = false;
    if (pendingPageIntent_) {
        NavigationTraceSession::completeOperation(pendingPageIntent_->operationId,
                                                  TraceOutcome::CancelledStale);
    }
    pendingPageIntent_.reset();
    reportPageIntentWait();
}

void ImagePageSequenceController::reloadPages(NavigationOperationId operationId)
{
    if (currentSource_.containerPath.empty()) {
        return;
    }
    loadPagesForSource(currentSource_, operationId);
}

void ImagePageSequenceController::restoreCurrentSequence(const ImageReference &source,
                                                         NavigationOperationId operationId)
{
    currentSource_ = source;
    sequence_.setPages(std::vector<ImageReference>{source}, source);
    if (sequenceChanged_) {
        sequenceChanged_();
    }
    loadPagesForSource(source, operationId);
}

void ImagePageSequenceController::rememberCurrentPosition(
    const ImageReference &source, bool rememberCollectionPosition)
{
    collectionState_->rememberPage(source, rememberCollectionPosition);
}

void ImagePageSequenceController::navigatePage(bool forward, NavigationBoundary boundary,
                                               NavigationOperationId operationId)
{
    if (listingPending_) {
        if (pendingPageIntent_) {
            NavigationTraceSession::completeOperation(pendingPageIntent_->operationId,
                                                      TraceOutcome::ReplacedByNewer);
        }
        pendingPageIntent_ = PageIntent{PageIntent::Kind::Step, forward,
                                        boundary == NavigationBoundary::Wrap, operationId};
        reportPageIntentWait();
        showStatus(QCoreApplication::translate("MainWindow", "Loading image list…"), 0);
        return;
    }
    const bool changed = forward ? sequence_.next(boundary == NavigationBoundary::Wrap)
                                 : sequence_.previous(boundary == NavigationBoundary::Wrap);
    if (!changed) {
        showStatus(forward
                       ? QCoreApplication::translate("MainWindow", "Last image in collection")
                       : QCoreApplication::translate("MainWindow", "First image in collection"),
                   3000);
        if (sequence_.hasCurrent() && boundary == NavigationBoundary::Stop &&
            boundaryReached_) {
            boundaryReached_(forward);
        }
        NavigationTraceSession::completeOperation(operationId, TraceOutcome::Boundary);
        return;
    }
    if (sequenceChanged_) {
        sequenceChanged_();
    }
    imageRequest_(sequence_.currentPage(), false, operationId);
}

void ImagePageSequenceController::navigateToBoundary(bool lastImage,
                                                     NavigationOperationId operationId)
{
    if (listingPending_) {
        if (pendingPageIntent_) {
            NavigationTraceSession::completeOperation(pendingPageIntent_->operationId,
                                                      TraceOutcome::ReplacedByNewer);
        }
        pendingPageIntent_ = PageIntent{PageIntent::Kind::Boundary, lastImage, false,
                                        operationId};
        reportPageIntentWait();
        showStatus(QCoreApplication::translate("MainWindow", "Loading image list…"), 0);
        return;
    }
    if (!sequence_.hasCurrent()) {
        NavigationTraceSession::completeOperation(operationId, TraceOutcome::Unavailable);
        return;
    }
    ImageSequence target = sequence_;
    while (lastImage ? target.next() : target.previous()) {
    }
    if (target.currentPage() == sequence_.currentPage()) {
        NavigationTraceSession::completeOperation(operationId, TraceOutcome::Boundary);
        return;
    }
    sequence_ = std::move(target);
    if (sequenceChanged_) {
        sequenceChanged_();
    }
    imageRequest_(sequence_.currentPage(), false, operationId);
}

bool ImagePageSequenceController::navigateToIndex(std::size_t index,
                                                  NavigationOperationId operationId)
{
    if (listingPending_) {
        if (pendingPageIntent_) {
            NavigationTraceSession::completeOperation(pendingPageIntent_->operationId,
                                                      TraceOutcome::ReplacedByNewer);
        }
        PageIntent intent;
        intent.kind = PageIntent::Kind::Index;
        intent.operationId = operationId;
        intent.targetIndex = index;
        pendingPageIntent_ = intent;
        reportPageIntentWait();
        showStatus(QCoreApplication::translate("MainWindow", "Loading image list…"), 0);
        return true;
    }
    if (!sequence_.hasCurrent() || index >= sequence_.count()) {
        NavigationTraceSession::completeOperation(operationId, TraceOutcome::Unavailable);
        return false;
    }
    if (index == sequence_.currentIndex()) {
        NavigationTraceSession::completeOperation(operationId, TraceOutcome::Unchanged);
        return false;
    }
    if (!sequence_.select(index)) {
        NavigationTraceSession::completeOperation(operationId, TraceOutcome::Unavailable);
        return false;
    }
    if (sequenceChanged_) {
        sequenceChanged_();
    }
    imageRequest_(sequence_.currentPage(), false, operationId);
    return true;
}

void ImagePageSequenceController::loadPagesForSource(const ImageReference &source,
                                                     NavigationOperationId operationId)
{
    const quint64 generation = ++listingGeneration_;
    listingPending_ = true;
    const QString location = collectionLocationForSource(source);
    const CollectionKind kind = source.isArchiveEntry() ? CollectionKind::Archive
                                                         : CollectionKind::Directory;
    QPointer<ImagePageSequenceController> guard(this);
    // The revision of a folder fingerprints the files with a page suffix.
    const quint64 requestFormatsRevision = imageLoader_->pageFormats().revision;
    imageLoader_->requestCollectionRevision(
        location, kind,
        [guard, source, location, kind, generation, operationId, requestFormatsRevision](
            CollectionRevision revision) mutable {
            if (!guard || generation != guard->listingGeneration_ ||
                !(guard->currentSource_ == source)) {
                return;
            }
            // The listings below are made with the formats current now.
            const quint64 formatsRevision = guard->imageLoader_->pageFormats().revision;
            if (formatsRevision != requestFormatsRevision) {
                // Fingerprinted under suffixes that are no longer current:
                // skip the cache and let the listing take its own revision.
                revision = {};
            }
            const qint64 lookupStarted = NavigationPerformance::enabled()
                                             ? NavigationPerformance::nowNs()
                                             : 0;
            const auto cached =
                revision.valid
                    ? guard->collectionState_->cachedListing(location, kind, revision,
                                                             formatsRevision)
                    : CollectionListingCache::Lookup{};
            if (NavigationPerformance::enabled()) {
                const bool hit = cached.status == CollectionListingCache::LookupStatus::Hit;
                NavigationPerformance::record(
                    operationId, NavigationPerfStage::ListingCacheLookup, lookupStarted,
                    static_cast<qint64>(cached.status), hit);
                NavigationPerformance::instant(
                    operationId,
                    hit ? NavigationPerfStage::ListingCacheHit
                        : NavigationPerfStage::ListingCacheMiss,
                    cached.pages ? static_cast<qint64>(cached.pages->size()) : 0, hit);
            }
            if (cached.status == CollectionListingCache::LookupStatus::Hit) {
                guard->pageListingReady(source, generation, cached.pages);
                return;
            }

            if (kind == CollectionKind::Archive) {
                guard->imageLoader_->requestArchiveListing(
                    location,
                    [guard, source, location, generation, formatsRevision](
                        ketupaview::archive::ListingResult listing) mutable {
                        if (!guard || generation != guard->listingGeneration_ ||
                            !(guard->currentSource_ == source)) {
                            return;
                        }
                        if (!listing.error.isEmpty() || listing.images.empty()) {
                            guard->pageListingReady(source, generation, {});
                            return;
                        }
                        auto pages = archiveListingPages(location, listing);
                        auto sharedPages = guard->collectionState_->storeArchivePages(
                            location,
                            {listing.archiveSizeBytes, listing.archiveModifiedTimeMs,
                             listing.archiveSizeBytes >= 0 &&
                                 listing.archiveModifiedTimeMs >= 0},
                            formatsRevision, std::move(pages));
                        guard->pageListingReady(source, generation, std::move(sharedPages));
                    }, operationId, revision);
                return;
            }

            guard->imageLoader_->requestFolderListing(
                location, [guard, source, location, generation, formatsRevision](
                              FolderListingResult listing) mutable {
                    if (!guard || generation != guard->listingGeneration_ ||
                        !(guard->currentSource_ == source)) {
                        return;
                    }
                    if (listing.pages.empty() || !listing.stable) {
                        guard->pageListingReady(source, generation, {});
                        return;
                    }
                    auto sharedPages = guard->collectionState_->storeFolderPages(
                        location, listing.revision, formatsRevision,
                        std::move(listing.pages));
                    guard->pageListingReady(source, generation, std::move(sharedPages));
                }, operationId, revision);
        }, operationId);
}

void ImagePageSequenceController::pageListingReady(
    const ImageReference &source, quint64 generation,
    std::shared_ptr<const std::vector<ImageReference>> pages)
{
    if (generation != listingGeneration_ || !(currentSource_ == source)) {
        return;
    }
    if (!pages || pages->empty()) {
        pages = std::make_shared<const std::vector<ImageReference>>(1, source);
    }
    sequence_.setPages(std::move(pages), source);
    listingPending_ = false;
    if (sequenceChanged_) {
        sequenceChanged_();
    }
    replayPendingPageIntent();
}

void ImagePageSequenceController::replayPendingPageIntent()
{
    if (!pendingPageIntent_) {
        return;
    }
    const PageIntent intent = *pendingPageIntent_;
    pendingPageIntent_.reset();
    if (intent.kind == PageIntent::Kind::Boundary) {
        navigateToBoundary(intent.forward, intent.operationId);
    } else if (intent.kind == PageIntent::Kind::Index) {
        (void)navigateToIndex(intent.targetIndex, intent.operationId);
    } else {
        navigatePage(intent.forward, intent.wrap ? NavigationBoundary::Wrap
                                                 : NavigationBoundary::Stop,
                     intent.operationId);
    }
    // Reported after the replay, so the image request it starts continues
    // the wait instead of ending and restarting it.
    reportPageIntentWait();
}

void ImagePageSequenceController::reportPageIntentWait()
{
    imageLoader_->loadingActivity().setPageListAwaited(pendingPageIntent_.has_value());
}

void ImagePageSequenceController::showStatus(const QString &message, int timeoutMilliseconds)
{
    statusMessage_(message, timeoutMilliseconds);
}

} // namespace ketupaview::ui
