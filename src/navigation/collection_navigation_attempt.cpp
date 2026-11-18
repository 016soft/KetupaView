#include "collection_navigation_attempt.h"

#include "collection_catalog.h"
#include "../image/image_collection_state.h"
#include "../image/image_loading_controller.h"
#include "../performance/navigation_trace_session.h"

#include <ketupaview/archive/archive_format.h>
#include <ketupaview/core/collection_path.h>

#include <QCoreApplication>

#include <utility>

namespace ketupaview::ui {
namespace {

QString normalizedLocation(const QString &location)
{
    return normalizedCollectionPath(location);
}

} // namespace

CollectionNavigationAttempt::CollectionNavigationAttempt(
    ImageLoadingController *imageLoader, CollectionCatalog &catalog,
    ImageCollectionState &collectionState, ImageRequest imageRequest,
    StatusMessage statusMessage, SourceChangePending setSourceChangePending, QObject *owner)
    : imageLoader_(imageLoader)
    , catalog_(catalog)
    , collectionState_(collectionState)
    , imageRequest_(std::move(imageRequest))
    , statusMessage_(std::move(statusMessage))
    , setSourceChangePending_(std::move(setSourceChangePending))
    , owner_(owner)
{
}

bool CollectionNavigationAttempt::active() const noexcept
{
    return attempt_.has_value();
}

quint64 CollectionNavigationAttempt::generation() const noexcept
{
    return generation_;
}

const CollectionNavigationAttempt::PendingTarget *
CollectionNavigationAttempt::pendingTarget() const noexcept
{
    return pendingTarget_ ? &*pendingTarget_ : nullptr;
}

void CollectionNavigationAttempt::start(bool forward, bool rememberPosition,
                                        NavigationOperationId operationId)
{
    attempt_ = Attempt{++generation_, forward, rememberPosition, operationId,
                       catalog_.navigator().currentIndex(), 0};
    NavigationPerformance::instant(operationId, NavigationPerfStage::NavigationState, 5);
    imageLoader_->setCollectionNavigationBusy(true);
    tryNextCollectionCandidate(generation_);
}

void CollectionNavigationAttempt::completeTrace(TraceOutcome outcome)
{
    if (attempt_) {
        NavigationTraceSession::completeOperation(attempt_->operationId, outcome);
    }
}

void CollectionNavigationAttempt::invalidate() noexcept
{
    ++generation_;
}

void CollectionNavigationAttempt::clear() noexcept
{
    attempt_.reset();
    pendingTarget_.reset();
}

QString CollectionNavigationAttempt::exhaustedMessage(const Attempt &attempt) const
{
    if (attempt.inspectedCandidates != 0) {
        return QCoreApplication::translate("MainWindow",
                                           "No readable collection in that direction");
    }
    return attempt.forward
        ? QCoreApplication::translate("MainWindow", "Last image collection")
        : QCoreApplication::translate("MainWindow", "First image collection");
}

void CollectionNavigationAttempt::tryNextCollectionCandidate(quint64 attemptGeneration)
{
    if (!attempt_ || attempt_->generation != attemptGeneration ||
        attemptGeneration != generation_) {
        return;
    }
    Attempt &attempt = *attempt_;
    const std::size_t candidateCount = catalog_.navigator().count();
    if (candidateCount <= 1 || attempt.inspectedCandidates >= candidateCount - 1) {
        finishCollectionAttempt(exhaustedMessage(attempt), 4000);
        return;
    }

    const std::size_t distance = attempt.inspectedCandidates + 1;
    const auto candidateIndex = catalog_.navigator().adjacentIndex(
        attempt.originIndex, attempt.forward, distance);
    if (!candidateIndex) {
        finishCollectionAttempt(exhaustedMessage(attempt), 4000);
        return;
    }

    const ImageCollection *candidate = catalog_.navigator().at(*candidateIndex);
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
        formatCode = ketupaview::archive::collectionFormatTraceCode(
            ketupaview::archive::archiveFormatForPath(location));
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

    QPointer<QObject> owner = owner_;
    // The revision of a folder fingerprints the files with a page suffix.
    const quint64 formatsRevision = imageLoader_->pageFormats().revision;
    imageLoader_->requestCollectionRevision(
        location, kind,
        [this, owner, attemptGeneration, index = *candidateIndex, location, kind,
         operationId, formatsRevision](CollectionRevision revision) mutable {
            if (!owner || !attempt_ ||
                attempt_->generation != attemptGeneration) {
                return;
            }
            if (formatsRevision != imageLoader_->pageFormats().revision) {
                // Fingerprinted under suffixes that are no longer current.
                requestCandidateListing(attemptGeneration, index, location, kind,
                                        operationId);
                return;
            }
            const qint64 cacheLookupStarted = NavigationPerformance::enabled()
                                                  ? NavigationPerformance::nowNs()
                                                  : 0;
            auto cached = collectionState_.cachedListing(location, kind, revision,
                                                         formatsRevision);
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
                candidateListed(attemptGeneration, index, std::move(cached.pages),
                                       revision);
                return;
            }
            requestCandidateListing(attemptGeneration, index, location, kind,
                                           operationId, revision);
        }, operationId);
}

void CollectionNavigationAttempt::requestCandidateListing(
    quint64 attemptGeneration, std::size_t candidateIndex, const QString &location,
    CollectionKind kind, NavigationOperationId operationId,
    CollectionRevision expectedRevision)
{
    QPointer<QObject> owner = owner_;
    // The loader lists with the page formats current at this call.
    const quint64 formatsRevision = imageLoader_->pageFormats().revision;
    if (kind == CollectionKind::Archive) {
        imageLoader_->requestArchiveListing(
            location,
            [this, owner, attemptGeneration, candidateIndex, location, expectedRevision,
             formatsRevision](
                ketupaview::archive::ListingResult listing) mutable {
                if (!owner || !attempt_ ||
                    attempt_->generation != attemptGeneration) {
                    return;
                }
                if (!listing.error.isEmpty() || listing.images.empty()) {
                    candidateListed(attemptGeneration, candidateIndex, {},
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
                auto pages = archiveListingPages(location, listing);
                auto sharedPages = collectionState_.storeArchivePages(
                    location, revision, formatsRevision, std::move(pages));
                candidateListed(attemptGeneration, candidateIndex,
                                       std::move(sharedPages), revision);
            }, operationId, expectedRevision);
        return;
    }

    imageLoader_->requestFolderListing(
        location, [this, owner, attemptGeneration, candidateIndex, location, formatsRevision](
                      FolderListingResult listing) mutable {
            if (!owner || !attempt_ ||
                attempt_->generation != attemptGeneration) {
                return;
            }
            if (!listing.stable || listing.pages.empty()) {
                candidateListed(attemptGeneration, candidateIndex, {}, listing.revision);
                return;
            }
            auto pages = collectionState_.storeFolderPages(
                location, listing.revision, formatsRevision, std::move(listing.pages));
            candidateListed(attemptGeneration, candidateIndex, std::move(pages),
                                   listing.revision);
        }, operationId, expectedRevision);
}

void CollectionNavigationAttempt::candidateListed(quint64 attemptGeneration,
                                                std::size_t candidateIndex,
                                                std::shared_ptr<const std::vector<ImageReference>> pages,
                                                const CollectionRevision &revision)
{
    if (!attempt_ || attempt_->generation != attemptGeneration ||
        attemptGeneration != generation_) {
        return;
    }
    if (!pages || pages->empty()) {
        NavigationPerformance::instant(attempt_->operationId,
                                       NavigationPerfStage::CandidateSkipped,
                                       static_cast<qint64>(candidateIndex));
        tryNextCollectionCandidate(attemptGeneration);
        return;
    }

    const ImageCollection *candidate = catalog_.navigator().at(candidateIndex);
    if (candidate == nullptr) {
        finishCollectionAttempt(QCoreApplication::translate(
                                    "MainWindow", "No readable collection in that direction"),
                                4000);
        return;
    }
    const QString location = fromUtf8Path(candidate->location);
    const bool rememberPosition = attempt_->rememberPosition;
    const ImageReference preferred = collectionState_.preferredPage(
        *pages, location, rememberPosition);
    const NavigationOperationId operationId = attempt_->operationId;
    if (preferred.containerPath.empty()) {
        finishCollectionAttempt(QCoreApplication::translate(
                                    "MainWindow", "No readable collection in that direction"),
                                4000);
        return;
    }

    pendingTarget_ = PendingTarget{attemptGeneration, candidateIndex, operationId,
                                             location, revision, std::move(pages)};
    setSourceChangePending_(true);
    imageLoader_->setCollectionNavigationBusy(true);
    imageRequest_(preferred, true, operationId);
}

void CollectionNavigationAttempt::candidateImageFailed(const ImageReference &source,
                                                     NavigationOperationId operationId)
{
    if (!pendingTarget_ || pendingTarget_->operationId != operationId ||
        normalizedLocation(collectionLocationForSource(source)) !=
            normalizedLocation(pendingTarget_->location) ||
        !attempt_ ||
        attempt_->generation != pendingTarget_->attemptGeneration) {
        return;
    }
    pendingTarget_.reset();
    setSourceChangePending_(false);
    NavigationPerformance::instant(operationId, NavigationPerfStage::CandidateSkipped);
    statusMessage_(QCoreApplication::translate(
                   "MainWindow", "Skipping a collection with unreadable images…"),
               2500);
    tryNextCollectionCandidate(attempt_->generation);
}

void CollectionNavigationAttempt::finishCollectionAttempt(const QString &message,
                                                        int timeoutMilliseconds)
{
    const NavigationOperationId operationId = attempt_
                                                   ? attempt_->operationId
                                                   : 0;
    const bool failedCandidate = attempt_ &&
                                 attempt_->inspectedCandidates > 0;
    attempt_.reset();
    ++generation_;
    imageLoader_->setCollectionNavigationBusy(false);
    statusMessage_(message, timeoutMilliseconds);
    NavigationTraceSession::completeOperation(
        operationId, failedCandidate ? TraceOutcome::SkippedOrFailedCandidate
                                     : TraceOutcome::Boundary);
}

} // namespace ketupaview::ui
