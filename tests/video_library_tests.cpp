// libmpv is opened at run time: not at startup, never while video playback is
// turned off, and only when the first video is played.
#include "video/mpv_library.h"
#include "video/video_playback_controller.h"

#include <ketupaview/core/viewer_preferences.h>

#include <QApplication>
#include <QTemporaryDir>
#include <QWidget>

#include <iostream>

namespace {

bool check(bool condition, const char *description)
{
    std::cout << (condition ? "PASS: " : "FAIL: ") << description << '\n';
    return condition;
}

} // namespace

int main(int argc, char **argv)
{
    QApplication application(argc, argv);
    bool ok = check(!ketupaview::ui::mpvLibraryLoaded(), "libmpv is not loaded at startup");
    ok &= check(!ketupaview::ui::mpvLibraryCandidates().isEmpty() &&
                    ketupaview::ui::mpvLibraryCandidates().constFirst().contains(
                        QStringLiteral(KETUPAVIEW_MPV_LIBRARY_NAME)),
                "the loader looks for the configured libmpv file");

    QWidget window;
    auto *canvas = new QWidget(&window);
    QTemporaryDir settings;
    QString lastError;
    ketupaview::ui::VideoPlaybackController::Callbacks callbacks;
    callbacks.reportError = [&lastError](const QString &message) { lastError = message; };
    ketupaview::ui::VideoPlaybackController controller(
        canvas, settings.filePath(QStringLiteral("KetupaView.ini")), std::move(callbacks));

    auto preferences = ketupaview::ViewerPreferences::defaults();
    controller.applyPreferences(preferences);
    ok &= check(!ketupaview::ui::mpvLibraryLoaded(),
                "enabling video playback alone does not load libmpv");

    preferences.enableVideoPlayback = false;
    controller.applyPreferences(preferences);
    ketupaview::ImageReference video;
    video.containerPath = "clip.mp4";
    ok &= check(!controller.play(video, {}) && !lastError.isEmpty() &&
                    !ketupaview::ui::mpvLibraryLoaded(),
                "with video playback turned off, playing a video never loads libmpv");

    QString error;
    const ketupaview::ui::MpvApi *api = ketupaview::ui::loadMpvLibrary(&error);
    if (api != nullptr) {
        ok &= check(error.isEmpty() && ketupaview::ui::mpvLibraryLoaded() &&
                        (api->clientApiVersion() >> 16) == (MPV_CLIENT_API_VERSION >> 16),
                    "compatible host libmpv loads on demand when installed");
        ok &= check(ketupaview::ui::loadMpvLibrary() == api,
                    "libmpv is loaded only once");
    } else {
#if defined(Q_OS_WIN)
        ok &= check(false, "Windows video builds must stage their prebuilt libmpv DLL");
#else
        ok &= check(!error.isEmpty() && !ketupaview::ui::mpvLibraryLoaded(),
                    "Linux image and player remain usable without system libmpv");
#endif
    }
    return ok ? 0 : 1;
}
