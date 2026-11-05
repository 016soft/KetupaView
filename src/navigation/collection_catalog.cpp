#include "collection_catalog.h"

#include "../image/image_loading_controller.h"

#include <QCoreApplication>

#include <utility>

namespace ketupaview::ui {

CollectionCatalog::CollectionCatalog(ImageLoadingController *loader, QObject *owner)
    : loader_(loader)
    , owner_(owner)
{
}

CollectionCatalog::State CollectionCatalog::state() const noexcept
{
    return state_;
}

CollectionNavigator &CollectionCatalog::navigator() noexcept
{
    return navigator_;
}

const CollectionNavigator &CollectionCatalog::navigator() const noexcept
{
    return navigator_;
}

const QString &CollectionCatalog::location() const noexcept
{
    return location_;
}

const QString &CollectionCatalog::parentDirectory() const noexcept
{
    return parentDirectory_;
}

void CollectionCatalog::load(const ImageReference &source, NavigationOperationId operationId,
                             LoadFinished finished)
{
    location_ = collectionLocationForSource(source);
    state_ = State::Loading;
    navigator_.setCollections({}, {});
    const quint64 generation = ++generation_;
    QPointer<QObject> owner = owner_;
    loader_->requestCollections(
        source,
        [this, owner, generation, finished = std::move(finished)](
            CollectionDiscoveryResult result) mutable {
            // The owner holds this catalog as a member, so a live owner means
            // a live catalog.
            if (!owner || generation != generation_) {
                return;
            }
            if (result.currentLocation != location_) {
                state_ = State::Error;
                finished({false,
                          QCoreApplication::translate(
                              "MainWindow",
                              "Collection discovery returned a different source location"),
                          8000, true});
                return;
            }
            if (result.status != CollectionDiscoveryResult::Status::Ready) {
                state_ = State::Error;
                navigator_.setCollections({}, {});
                const QString explanation =
                    result.diagnostic.isEmpty()
                        ? QCoreApplication::translate(
                              "MainWindow",
                              "The parent folder cannot be accessed to find neighboring collections. "
                              "The selected file may be available without permission to its "
                              "containing folder.")
                        : result.diagnostic;
                finished({false, explanation, 8000, true});
                return;
            }
            navigator_.setCollections(std::move(result.candidates),
                                      toUtf8Path(result.currentLocation));
            applyBoundary();
            if (!navigator_.hasCurrent()) {
                state_ = State::Error;
                // Unlike the other failures this one historically leaves the
                // discovery trace operation open; kept to preserve traces.
                finished({false,
                          QCoreApplication::translate(
                              "MainWindow", "Cannot find the current collection in its parent folder"),
                          8000, false});
                return;
            }
            state_ = State::Ready;
            location_ = result.currentLocation;
            parentDirectory_ = result.parentDirectory;
            finished({true, {}, 0, false});
        },
        operationId);
}

void CollectionCatalog::beginSourceSelection()
{
    ++generation_;
    state_ = State::Loading;
    location_.clear();
    parentDirectory_.clear();
    navigator_.setCollections({}, {});
}

void CollectionCatalog::invalidate() noexcept
{
    ++generation_;
}

void CollectionCatalog::reset()
{
    ++generation_;
    state_ = State::Uninitialized;
    location_.clear();
    parentDirectory_.clear();
    navigator_.setCollections({}, {});
}

void CollectionCatalog::markError() noexcept
{
    state_ = State::Error;
}

void CollectionCatalog::commitCollection(std::size_t index, const QString &location)
{
    (void)navigator_.select(index);
    location_ = location;
    state_ = State::Ready;
}

void CollectionCatalog::setBoundary(NavigationBoundary boundary)
{
    boundary_ = boundary;
    applyBoundary();
}

void CollectionCatalog::applyBoundary()
{
    if (navigator_.count() > 0) {
        navigator_.setBoundaryBehavior(boundary_ == NavigationBoundary::Wrap
                                           ? CollectionBoundaryBehavior::Wrap
                                           : CollectionBoundaryBehavior::Stop);
    }
}

} // namespace ketupaview::ui
