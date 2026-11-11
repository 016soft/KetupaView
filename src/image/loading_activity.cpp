#include "loading_activity.h"

#include <utility>

namespace ketupaview::ui {

void LoadingActivity::setChangedCallback(Changed changed)
{
    changed_ = std::move(changed);
}

void LoadingActivity::setImageLoading(bool loading, bool archiveVideo)
{
    imageLoading_ = loading;
    archiveVideo_ = loading && archiveVideo;
    publish();
}

void LoadingActivity::setPageListAwaited(bool awaited)
{
    pageListAwaited_ = awaited;
    publish();
}

void LoadingActivity::setCollectionNavigation(bool navigating)
{
    collectionNavigation_ = navigating;
    publish();
}

LoadingActivityKind LoadingActivity::kind() const noexcept
{
    // Collection navigation drives the page listing and image request that
    // follow it, so the broadest wait describes what the user is waiting for.
    if (collectionNavigation_) {
        return LoadingActivityKind::Collection;
    }
    if (pageListAwaited_) {
        return LoadingActivityKind::PageList;
    }
    if (!imageLoading_) {
        return LoadingActivityKind::None;
    }
    return archiveVideo_ ? LoadingActivityKind::VideoExtraction : LoadingActivityKind::Image;
}

void LoadingActivity::publish()
{
    const LoadingActivityKind current = kind();
    if (current == published_) {
        return;
    }
    published_ = current;
    if (changed_) {
        changed_(current);
    }
}

} // namespace ketupaview::ui
