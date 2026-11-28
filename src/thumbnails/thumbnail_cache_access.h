#pragma once

#include <QString>

#include <functional>

namespace ketupaview::ui {

// What Preferences → Thumbnails needs of the thumbnail disk cache: where it
// is, how much it holds (bytes, files) and a way to empty it (the number of
// files removed). Both calls answer later, on the GUI thread. Empty
// functions disable the controls that need them.
struct ThumbnailCacheAccess final {
    QString directory;
    std::function<void(std::function<void(qint64 bytes, int files)>)> usage;
    std::function<void(std::function<void(int removed)>)> clear;
};

} // namespace ketupaview::ui
