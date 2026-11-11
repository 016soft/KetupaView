#pragma once

#include <ketupaview/core/image_sequence.h>

#include <QStringList>
#include <QtGlobal>

namespace ketupaview::ui {

// The file suffixes that make a file a page: every listing, folder
// fingerprint and decode depends on them, and the video preference changes
// them at run time. The GUI thread builds one value per change and the
// loading layer hands a copy to each background operation, so an operation
// sees one consistent set from start to end.
struct PageFormats final {
    // Lower-case suffixes without dots: images, plus videos while video pages
    // are on.
    QStringList extensions;
    // The video subset of `extensions`; empty while video pages are off.
    QStringList videoExtensions;
    // Differs between two values whose lists differ. Cached listings carry
    // the revision they were made with and are stale under another one.
    quint64 revision = 0;

    [[nodiscard]] bool isVideo(const ImageReference &source) const;
    [[nodiscard]] bool sameSuffixes(const PageFormats &other) const;
};

} // namespace ketupaview::ui
