#pragma once

#include "video_player.h"

#include <QString>
#include <QStringList>

namespace ketupaview::ui {

// Loads the video module (ketupaview_video) on the first video. It is not
// linked into the application: on Linux Qt Multimedia needs the host's OpenGL
// libraries, and a host without them (for example Ubuntu 18.04 without
// libopengl0) must still start KetupaView and view images. When loading
// fails, videos show userMessage, which says what to install where that is
// known; the system's own error goes to the log only.
struct VideoModule final {
    VideoPlayerFactory factory = nullptr;
    QString userMessage;
    QString technicalDetail;
};

// Loaded once per process; a failure is not retried.
[[nodiscard]] const VideoModule &videoModule();

// Where the module is looked for, in order: beside the executable (Windows,
// build trees) and the library directory next to it (AppImage, installs).
[[nodiscard]] QStringList videoModuleCandidates();

// The same for a given executable path. A symbolic link to the executable
// (the AppImage launcher's AppRun.wrapped) is resolved first. Exposed for tests.
[[nodiscard]] QStringList videoModuleCandidatesFor(const QString &executableFilePath);

// The message shown for a failed load, from the system loader's error text.
// Exposed for tests.
[[nodiscard]] QString videoModuleLoadMessage(const QString &loaderError, bool moduleFound);

} // namespace ketupaview::ui
