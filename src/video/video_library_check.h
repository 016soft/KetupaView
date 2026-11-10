#pragma once

// Strict, headless check of the video runtime of the *delivered* executable:
//
//   ketupaview --video-library-check <video-file> [--require-bundled-mpv]
//              [--require-decoder-only] [--timeout-seconds <1-600>]
//
// It loads libmpv the same way playback does, checks its client API, then
// decodes the given file completely with mpv's null video and audio outputs
// (software decoding, no window, no OpenGL, no user mpv configuration, no
// settings written). With --require-bundled-mpv, libmpv must come from the
// package (Windows: next to the executable; Linux: ../lib), never from a
// system fallback, and every library it pulls in must come from the package
// or from the documented host-library list
// (packaging/linux/external-libraries.txt; on Windows: the Windows directory).
// With --require-decoder-only, the libmpv build may contain no encoders
// except the image encoders mpv uses for screenshots (release inputs are
// decoder-only builds).
//
// It runs before QApplication is created, so it needs no display server.
// Exit codes are listed in VideoLibraryCheckResult; 0 is the only success.

namespace ketupaview::ui {

enum class VideoLibraryCheckResult : int {
    Passed = 0,
    UsageError = 2,
    BuiltWithoutVideo = 3,
    LibraryNotFound = 4,
    LibraryNotLoadable = 5,   // present, but a library it needs is missing
    LibraryIncompatible = 6,  // missing functions or a different client API
    LoadedOutsideBundle = 7,  // --require-bundled-mpv: host fallback detected
    PlayerFailed = 8,         // mpv could not be created or initialized
    DecodeFailed = 9,         // the file could not be opened or decoded
    TimedOut = 10,
    EncodersPresent = 11,     // --require-decoder-only: the build has encoders
};

// The check is requested with --video-library-check as the first argument.
[[nodiscard]] bool isVideoLibraryCheckRequested(int argc, char **argv);
// Runs the check; creates its own QCoreApplication.
[[nodiscard]] int runVideoLibraryCheck(int argc, char **argv);

} // namespace ketupaview::ui
