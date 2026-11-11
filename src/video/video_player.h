#pragma once

#include "video_playback_state.h"

#include <QByteArray>
#include <QImage>
#include <QSize>
#include <QString>

#include <functional>

namespace ketupaview::ui {

// The video player as the application sees it. The implementation lives in
// the separately loaded video module (ketupaview_video), the only binary that
// links Qt Multimedia: on Linux Qt Multimedia requires the host's OpenGL
// libraries (libOpenGL.so.0 and friends), and a host without them must still
// start KetupaView and view images. See video_module_loader.h.
//
// Plain C++ with callbacks rather than Qt signals, so no meta-object crosses
// the module boundary. Application and module are always built together.
struct VideoPlayerCallbacks final {
    // An upright frame ready to show (rotation and mirroring applied).
    std::function<void(const QImage &)> frameReady;
    std::function<void(const QString &)> playbackFailed;
    std::function<void(const QSize &)> videoSizeChanged;
    std::function<void(const VideoPlaybackState &)> playbackStateChanged;
};

class VideoPlayer {
public:
    virtual ~VideoPlayer() = default;

    virtual void playFile(const QString &path) = 0;
    // Plays an archive member read into memory; `displayName` gives the
    // suffix used to choose the demuxer.
    virtual void playMemory(QByteArray data, const QString &displayName) = 0;
    virtual void stop() = 0;
    virtual void togglePause() = 0;
    virtual void seek(double seconds) = 0;
    virtual void setVolume(int percent) = 0;
    virtual void toggleMute() = 0;
    // Displayed size after the frame's rotation; empty before a frame.
    [[nodiscard]] virtual QSize videoSize() const = 0;
};

// The module exports one C function with this name and signature. It creates
// a player on the calling (GUI) thread, or returns nullptr when
// `interfaceVersion` does not match the module's.
inline constexpr int VideoPlayerInterfaceVersion = 1;
inline constexpr char VideoPlayerFactorySymbol[] = "ketupaview_create_video_player";
using VideoPlayerFactory = VideoPlayer *(*)(int interfaceVersion,
                                            const VideoPlayerCallbacks *callbacks);

} // namespace ketupaview::ui
