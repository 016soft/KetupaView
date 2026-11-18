#pragma once

#include <QString>

// Inside a Flatpak the runtime's own FFmpeg has no H.264/HEVC decoder; those
// come from a separately installed runtime extension
// (org.freedesktop.Platform.codecs-extra). When it is missing, Qt Multimedia
// only reports "No SW decoder found". The hint tells the user what to
// install. The extension ref is fixed at build time by the Flatpak build
// (KETUPAVIEW_FLATPAK_CODEC_EXTENSION); other builds have no hint.

namespace ketupaview::ui {

// The ref of the codec extension this Flatpak build expects, or empty when
// the application does not run in a Flatpak, was built without a ref, or the
// extension is installed.
[[nodiscard]] QString missingFlatpakCodecExtension();
// The same check with injected locations, for tests: the sandbox marker
// file, the runtime's library directory and the expected extension ref.
[[nodiscard]] QString missingFlatpakCodecExtension(const QString &flatpakInfoPath,
                                                   const QString &runtimeLibraryDirectory,
                                                   const QString &extensionRef);

// A playback error message, followed by the install hint when an extension
// ref is given.
[[nodiscard]] QString withFlatpakCodecHint(const QString &message,
                                           const QString &missingExtension);

} // namespace ketupaview::ui
