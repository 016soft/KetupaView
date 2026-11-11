#pragma once

#include "image/image_collection_state.h"
#include "performance/navigation_performance.h"

#include <ketupaview/core/image_sequence.h>
#include <ketupaview/core/viewer_preferences.h>

#include <QObject>

#include <functional>
#include <memory>
#include <optional>

namespace ketupaview::ui {

class ImageLoadingController;

// Owns the page-list readiness and sequence state for the currently displayed
// source. Folder/archive listing is asynchronous so display completion never
// enumerates a large directory on the GUI thread.
class ImagePageSequenceController final : public QObject {
public:
    using ImageRequest =
        std::function<void(const ImageReference &, bool, NavigationOperationId)>;
    using StatusMessage = std::function<void(const QString &, int)>;
    using SequenceChanged = std::function<void()>;
    using BoundaryReached = std::function<void(bool)>;

    ImagePageSequenceController(ImageLoadingController *imageLoader,
                                ImageCollectionState *collectionState,
                                ImageRequest imageRequest, StatusMessage statusMessage,
                                QObject *parent = nullptr);

    [[nodiscard]] ImageSequence &sequence() noexcept;
    [[nodiscard]] const ImageSequence &sequence() const noexcept;
    [[nodiscard]] bool listingPending() const noexcept;
    void setSequenceChangedCallback(SequenceChanged callback);
    void setBoundaryReachedCallback(BoundaryReached callback);

    void setCurrentSource(const ImageReference &source, NavigationOperationId operationId);
    void setCurrentSourceFromListing(
        const ImageReference &source,
        std::shared_ptr<const std::vector<ImageReference>> pages);
    void clearCurrentSource();
    void cancelPendingListing();
    // Lists the current source's collection again and keeps the current page
    // when it is still listed. Used when the set of page formats changes.
    void reloadPages(NavigationOperationId operationId = 0);
    void restoreCurrentSequence(const ImageReference &source,
                                NavigationOperationId operationId = 0);
    void rememberCurrentPosition(const ImageReference &source,
                                 bool rememberCollectionPosition);
    void navigatePage(bool forward, NavigationBoundary boundary,
                      NavigationOperationId operationId = 0);
    void navigateToBoundary(bool lastImage, NavigationOperationId operationId = 0);
    [[nodiscard]] bool navigateToIndex(std::size_t index,
                                       NavigationOperationId operationId = 0);

private:
    struct PageIntent final {
        enum class Kind { Step, Boundary, Index };
        Kind kind = Kind::Step;
        bool forward = true;
        bool wrap = false;
        NavigationOperationId operationId = 0;
        std::size_t targetIndex = 0;
    };

    void loadPagesForSource(const ImageReference &source,
                            NavigationOperationId operationId);
    void pageListingReady(const ImageReference &source, quint64 generation,
                          std::shared_ptr<const std::vector<ImageReference>> pages);
    void replayPendingPageIntent();
    // A queued page intent is a step the user is waiting on.
    void reportPageIntentWait();
    void showStatus(const QString &message, int timeoutMilliseconds);

    ImageLoadingController *imageLoader_ = nullptr;
    ImageCollectionState *collectionState_ = nullptr;
    ImageRequest imageRequest_;
    StatusMessage statusMessage_;
    SequenceChanged sequenceChanged_;
    BoundaryReached boundaryReached_;
    ImageSequence sequence_;
    ImageReference currentSource_;
    std::optional<PageIntent> pendingPageIntent_;
    quint64 listingGeneration_ = 0;
    bool listingPending_ = false;
};

} // namespace ketupaview::ui
