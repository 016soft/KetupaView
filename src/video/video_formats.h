#pragma once

#include <ketupaview/core/image_sequence.h>

#include <QStringList>

namespace ketupaview::ui {

// Which files are videos. Whether video files are pages at all is decided by
// the video preference and travels as PageFormats (src/image/page_formats.h)
// through the listing, navigation and loading path; nothing here changes at
// run time.

// True when this build has video playback (Qt Multimedia).
[[nodiscard]] bool videoPlaybackAvailable() noexcept;
// The video suffixes this viewer knows: lower case, without dots.
[[nodiscard]] const QStringList &videoFileExtensions();
// Whether the page has a video suffix.
[[nodiscard]] bool hasVideoFileExtension(const ImageReference &source);

} // namespace ketupaview::ui
