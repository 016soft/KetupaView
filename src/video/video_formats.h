#pragma once

#include <ketupaview/core/image_sequence.h>

#include <QStringList>

namespace ketupaview::ui {

// Which pages are videos. Video pages travel through the same listing,
// navigation and loading path as images, so their extensions are appended
// to supportedImageExtensions() while playback is enabled. The switch is
// process-wide because listings and decodes query it from worker threads.

// True when this build has video playback (Qt Multimedia).
[[nodiscard]] bool videoPlaybackAvailable() noexcept;
// Set from the Video preference; ignored when playback is unavailable.
void setVideoPlaybackEnabled(bool enabled) noexcept;
[[nodiscard]] bool videoPlaybackEnabled() noexcept;

// Lower-case suffixes without dots; empty while playback is disabled.
[[nodiscard]] QStringList supportedVideoExtensions();
[[nodiscard]] bool isVideoSource(const ImageReference &source);

} // namespace ketupaview::ui
