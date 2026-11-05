#pragma once

#include "../image/image_source_catalog.h"
#include "../performance/navigation_performance.h"
#include "../performance/trace_outcome.h"

#include <ketupaview/core/image_sequence.h>

#include <QPointer>
#include <QString>

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

class QObject;

namespace ketupaview::ui {

class CollectionCatalog;
class ImageCollectionState;
class ImageLoadingController;

// One previous/next-collection navigation step. Starting from the current
// catalog entry it probes candidates in the requested direction: the
// candidate is listed (or its cached listing revalidated), its preferred page
// is requested, and unreadable or empty candidates are skipped until one
// opens or the boundary is reached. The owner commits the opened candidate
// (see pendingTarget()) or cancels the attempt when the source changes.
// All asynchronous results are matched to the attempt by generation.
class CollectionNavigationAttempt final {
public:
    using ImageRequest =
        std::function<void(const ImageReference &, bool, NavigationOperationId)>;
    using StatusMessage = std::function<void(const QString &, int)>;
    using SourceChangePending = std::function<void(bool)>;

    // A candidate whose preferred page was requested and awaits display.
    struct PendingTarget final {
        quint64 attemptGeneration = 0;
        std::size_t candidateIndex = 0;
        NavigationOperationId operationId = 0;
        QString location;
        CollectionRevision revision;
        std::shared_ptr<const std::vector<ImageReference>> pages;
    };

    // owner guards asynchronous callbacks; this object must be its member.
    CollectionNavigationAttempt(ImageLoadingController *imageLoader, CollectionCatalog &catalog,
                                ImageCollectionState &collectionState, ImageRequest imageRequest,
                                StatusMessage statusMessage,
                                SourceChangePending setSourceChangePending, QObject *owner);

    [[nodiscard]] bool active() const noexcept;
    [[nodiscard]] quint64 generation() const noexcept;
    [[nodiscard]] const PendingTarget *pendingTarget() const noexcept;

    // Starts probing from the catalog's current collection.
    void start(bool forward, bool rememberPosition, NavigationOperationId operationId);
    // The pending target's image failed to load: skip to the next candidate.
    void candidateImageFailed(const ImageReference &source, NavigationOperationId operationId);

    // Fine-grained controls so the owner keeps its original ordering of
    // side effects: end the attempt's trace operation, invalidate in-flight
    // results, and drop the attempt and pending target.
    void completeTrace(TraceOutcome outcome);
    void invalidate() noexcept;
    void clear() noexcept;

private:
    struct Attempt final {
        quint64 generation = 0;
        bool forward = true;
        bool rememberPosition = false;
        NavigationOperationId operationId = 0;
        std::size_t originIndex = 0;
        std::size_t inspectedCandidates = 0;
    };

    void tryNextCollectionCandidate(quint64 attemptGeneration);
    void requestCandidateListing(quint64 attemptGeneration, std::size_t candidateIndex,
                                 const QString &location, CollectionKind kind,
                                 NavigationOperationId operationId,
                                 CollectionRevision expectedRevision = {});
    void candidateListed(quint64 attemptGeneration, std::size_t candidateIndex,
                         std::shared_ptr<const std::vector<ImageReference>> pages,
                         const CollectionRevision &revision);
    void finishCollectionAttempt(const QString &message, int timeoutMilliseconds);
    [[nodiscard]] QString exhaustedMessage(const Attempt &attempt) const;

    ImageLoadingController *imageLoader_ = nullptr;
    CollectionCatalog &catalog_;
    ImageCollectionState &collectionState_;
    ImageRequest imageRequest_;
    StatusMessage statusMessage_;
    SourceChangePending setSourceChangePending_;
    QPointer<QObject> owner_;
    std::optional<Attempt> attempt_;
    std::optional<PendingTarget> pendingTarget_;
    quint64 generation_ = 0;
};

} // namespace ketupaview::ui
