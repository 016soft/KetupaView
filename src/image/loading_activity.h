#pragma once

#include <functional>

namespace ketupaview::ui {

// What the user is currently waiting for, most specific first. Prefetching
// and other speculative background work never count as a wait.
enum class LoadingActivityKind {
    None,
    Image,      // The displayed image's decode or archive member read.
    PageList,   // A page step queued until the folder/archive listing arrives.
    Collection, // Finding and opening the next or previous folder/archive.
    Video,      // A video page waiting for its first frame (main window only).
};

// Combines the foreground waits reported by the loading and navigation
// components into one state, and reports each change to a single observer
// (the window's loading indicator).
class LoadingActivity final {
public:
    using Changed = std::function<void(LoadingActivityKind)>;

    void setChangedCallback(Changed changed);

    void setImageLoading(bool loading);
    void setPageListAwaited(bool awaited);
    void setCollectionNavigation(bool navigating);

    [[nodiscard]] LoadingActivityKind kind() const noexcept;

private:
    void publish();

    Changed changed_;
    LoadingActivityKind published_ = LoadingActivityKind::None;
    bool imageLoading_ = false;
    bool pageListAwaited_ = false;
    bool collectionNavigation_ = false;
};

} // namespace ketupaview::ui
