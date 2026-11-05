#pragma once

#include "../image/image_source_catalog.h"
#include "../performance/navigation_performance.h"

#include <ketupaview/core/collection_navigator.h>
#include <ketupaview/core/viewer_preferences.h>

#include <QPointer>
#include <QString>

#include <functional>

class QObject;

namespace ketupaview::ui {

class ImageLoadingController;

// The sibling folders/archives of the current source ("collections") used by
// previous/next-collection navigation. It runs collection discovery through
// the loader, validates the result against the requested location, and owns
// the resulting CollectionNavigator plus the catalog's lifecycle state.
// Stale discovery results (after a newer load, source change or reset) are
// ignored by generation.
class CollectionCatalog final {
public:
    enum class State {
        Uninitialized,
        Loading,
        Ready,
        Error,
    };

    struct LoadOutcome final {
        bool ready = false;
        // Translated message for a failed load.
        QString message;
        int timeoutMilliseconds = 0;
        // Whether the failure ends the discovery's trace operation.
        bool completesOperation = false;
    };
    using LoadFinished = std::function<void(const LoadOutcome &)>;

    // owner guards asynchronous callbacks; this catalog must be its member.
    CollectionCatalog(ImageLoadingController *loader, QObject *owner);

    [[nodiscard]] State state() const noexcept;
    [[nodiscard]] CollectionNavigator &navigator() noexcept;
    [[nodiscard]] const CollectionNavigator &navigator() const noexcept;
    [[nodiscard]] const QString &location() const noexcept;
    [[nodiscard]] const QString &parentDirectory() const noexcept;

    // Starts discovery for source; finished runs only for the latest load.
    void load(const ImageReference &source, NavigationOperationId operationId,
              LoadFinished finished);
    // A new source is being selected: invalidate loads and wait (Loading).
    void beginSourceSelection();
    // Invalidates in-flight loads without changing the visible state.
    void invalidate() noexcept;
    // Drops everything and returns to Uninitialized (no current source).
    void reset();
    void markError() noexcept;
    // Reuses the catalog after navigating to one of its own collections.
    void commitCollection(std::size_t index, const QString &location);
    void setBoundary(NavigationBoundary boundary);

private:
    void applyBoundary();

    ImageLoadingController *loader_ = nullptr;
    QPointer<QObject> owner_;
    CollectionNavigator navigator_;
    State state_ = State::Uninitialized;
    QString location_;
    QString parentDirectory_;
    NavigationBoundary boundary_ = NavigationBoundary::Stop;
    quint64 generation_ = 0;
};

} // namespace ketupaview::ui
