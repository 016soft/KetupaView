#pragma once

#include "image/image_collection_state.h"
#include "../performance/navigation_performance.h"

#include <ketupaview/core/collection_navigator.h>
#include <ketupaview/core/image_sequence.h>
#include <ketupaview/core/viewer_preferences.h>

#include <QObject>
#include <QString>

#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace ketupaview::ui {

class ImageLoadingController;
class ImagePageSequenceController;

class ImageNavigationController final : public QObject {
public:
    using ImageRequest =
        std::function<void(const ImageReference &, bool, NavigationOperationId)>;
    using StatusMessage = std::function<void(const QString &, int)>;
    using SequenceChanged = std::function<void()>;
    using BoundaryReached = std::function<void(bool)>;

    ImageNavigationController(ImageLoadingController *imageLoader, ImageRequest imageRequest,
                              StatusMessage statusMessage, QObject *parent = nullptr);

    [[nodiscard]] ImageSequence &sequence() noexcept;
    [[nodiscard]] const ImageSequence &sequence() const noexcept;
    [[nodiscard]] std::size_t collectionCount() const noexcept;
    [[nodiscard]] QString currentCollectionLocation() const;
    [[nodiscard]] std::optional<QString> adjacentCollectionLocation(bool forward) const;
    [[nodiscard]] bool collectionDiscoveryLoading() const noexcept;
    [[nodiscard]] bool pageListingPending() const noexcept;
    [[nodiscard]] bool navigationBusy() const noexcept;
    void setSequenceChangedCallback(SequenceChanged callback);
    void setBoundaryReachedCallback(BoundaryReached callback);

    void clearArchivePages(const QString &archivePath);
    void setListingCacheMaximumCostKiB(int costKiB);
    [[nodiscard]] std::shared_ptr<const std::vector<ImageReference>> cacheFolderListing(
        const QString &folderPath, const CollectionRevision &revision,
        std::vector<ImageReference> pages);
    [[nodiscard]] bool imageLoadFailed(const ImageReference &source,
                                       NavigationOperationId operationId);
    [[nodiscard]] qint64 listingCacheEstimatedBytes() const noexcept;
    [[nodiscard]] int listingCacheEntryCount() const noexcept;
    void openArchive(const QString &path, bool restoreRememberedPosition,
                     NavigationOperationId operationId = 0,
                     std::optional<std::size_t> requestedIndex = std::nullopt,
                     QString requestedEntryPath = {});
    void sourceSelectionStarted(NavigationOperationId operationId = 0);
    void sourceSelectionFailed();
    void clearCurrentSource();
    void setCurrentSource(const ImageReference &source, NavigationOperationId operationId = 0);
    void rememberCurrentPosition(const ImageReference &source,
                                 bool rememberCollectionPosition);
    [[nodiscard]] ImageReference preferredPage(
        const std::vector<ImageReference> &pages, const QString &collectionLocation,
        bool rememberCollectionPosition) const;
    void setPositionStoreDirectory(QString directory);
    [[nodiscard]] bool persistCurrentPosition(const ImageReference &source,
                                             std::size_t lastPageIndex,
                                             std::size_t totalPages,
                                             bool rememberCollectionPosition) const;
    void restoreCurrentSequence(const ImageReference &source);
    void setCollectionBoundary(NavigationBoundary boundary);
    void setRememberCollectionPosition(bool rememberCollectionPosition);
    void navigatePage(bool forward, NavigationBoundary boundary,
                      NavigationOperationId operationId = 0);
    void navigateToBoundary(bool lastImage, NavigationOperationId operationId = 0);
    [[nodiscard]] bool navigateToIndex(std::size_t index,
                                       NavigationOperationId operationId = 0);
    void navigateCollection(bool forward, bool rememberCollectionPosition,
                            NavigationOperationId operationId = 0);

private:
    void updateCollectionNavigator(const ImageReference &source,
                                   NavigationOperationId operationId);
    void tryNextCollectionCandidate(quint64 attemptGeneration);
    void requestCandidateListing(quint64 attemptGeneration, std::size_t candidateIndex,
                                 const QString &location, CollectionKind kind,
                                 NavigationOperationId operationId,
                                 CollectionRevision expectedRevision = {});
    void candidateListed(quint64 attemptGeneration, std::size_t candidateIndex,
                         std::shared_ptr<const std::vector<ImageReference>> pages,
                         const CollectionRevision &revision);
    void candidateImageFailed(const ImageReference &source,
                              NavigationOperationId operationId);
    void finishCollectionAttempt(const QString &message, int timeoutMilliseconds);
    void showStatus(const QString &message, int timeoutMilliseconds);

    enum class CatalogState {
        Uninitialized,
        Loading,
        Ready,
        Error,
    };

    struct NavigationIntent final {
        bool forward = true;
        bool rememberPosition = false;
        NavigationOperationId operationId = 0;
    };

    struct NavigationAttempt final {
        quint64 generation = 0;
        bool forward = true;
        bool rememberPosition = false;
        NavigationOperationId operationId = 0;
        std::size_t originIndex = 0;
        std::size_t inspectedCandidates = 0;
    };

    struct PendingImageTarget final {
        quint64 attemptGeneration = 0;
        std::size_t candidateIndex = 0;
        NavigationOperationId operationId = 0;
        QString location;
        CollectionRevision revision;
        std::shared_ptr<const std::vector<ImageReference>> pages;
    };

    ImageLoadingController *imageLoader_ = nullptr;
    ImageRequest imageRequest_;
    StatusMessage statusMessage_;
    CollectionNavigator collectionNavigator_;
    ImageCollectionState collectionState_;
    ImagePageSequenceController *pageSequenceController_ = nullptr;
    NavigationBoundary collectionBoundary_ = NavigationBoundary::Stop;
    bool rememberCollectionPosition_ = false;
    CatalogState catalogState_ = CatalogState::Uninitialized;
    QString catalogLocation_;
    ImageReference lastCurrentSource_;
    std::optional<NavigationIntent> pendingIntent_;
    std::optional<NavigationAttempt> navigationAttempt_;
    std::optional<PendingImageTarget> pendingImageTarget_;
    bool sourceChangePending_ = false;
    NavigationOperationId sourceSelectionOperationId_ = 0;
    quint64 catalogGeneration_ = 0;
    quint64 attemptGeneration_ = 0;
    quint64 sourceSelectionGeneration_ = 0;
    QString catalogParentDirectory_;
};

} // namespace ketupaview::ui
