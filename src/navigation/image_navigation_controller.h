#pragma once

#include "collection_catalog.h"
#include "collection_navigation_attempt.h"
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
    // The loader's page formats changed (the video preference). Cached
    // listings are stale under the new PageFormats::revision anyway; they are
    // dropped to free their memory, and the current collection is listed again.
    void supportedFormatsChanged();
    void setListingCacheMaximumCostKiB(int costKiB);
    [[nodiscard]] std::shared_ptr<const std::vector<ImageReference>> cacheFolderListing(
        const QString &folderPath, const CollectionRevision &revision,
        quint64 pageFormatsRevision, std::vector<ImageReference> pages);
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
    // `key` is the per-installation position key (ViewerSettingsStore).
    void setPositionStoreDirectory(QString directory, QByteArray key = {});
    // Remembers the position for writing in the background (see
    // CollectionPositionWriter); false when there is nothing to remember.
    bool persistCurrentPosition(const ImageReference &source, std::size_t lastPageIndex,
                                std::size_t totalPages, bool rememberCollectionPosition);
    // Writes the remembered positions now and waits, at most the timeout.
    [[nodiscard]] bool flushPositions(int timeoutMilliseconds);
    // How many reading positions are kept; negative keeps all of them.
    void setPositionLimit(int maximumEntries);
    // Asynchronous, reported on the GUI thread with the number of positions.
    void countStoredPositions(std::function<void(int)> done);
    void clearStoredPositions(std::function<void(int)> done);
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
    void showStatus(const QString &message, int timeoutMilliseconds);

    struct NavigationIntent final {
        bool forward = true;
        bool rememberPosition = false;
        NavigationOperationId operationId = 0;
    };

    ImageLoadingController *imageLoader_ = nullptr;
    ImageRequest imageRequest_;
    StatusMessage statusMessage_;
    ImageCollectionState collectionState_;
    ImagePageSequenceController *pageSequenceController_ = nullptr;
    bool rememberCollectionPosition_ = false;
    ImageReference lastCurrentSource_;
    std::optional<NavigationIntent> pendingIntent_;
    bool sourceChangePending_ = false;
    NavigationOperationId sourceSelectionOperationId_ = 0;
    quint64 sourceSelectionGeneration_ = 0;
    // Declared last: its discovery callbacks are guarded by this controller.
    CollectionCatalog catalog_;
    CollectionNavigationAttempt attempt_;
};

} // namespace ketupaview::ui
