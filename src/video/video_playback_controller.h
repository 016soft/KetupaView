#pragma once

#include "video_playback_state.h"

#include <ketupaview/core/image_sequence.h>
#include <ketupaview/core/viewer_preferences.h>

#include <QByteArray>
#include <QImage>
#include <QObject>
#include <QPointer>
#include <QSize>
#include <QString>

#include <functional>
#include <memory>

class QTemporaryFile;
class QTimer;
class QWidget;

namespace ketupaview::ui {

class VideoPlayer;

// Plays video pages on the image canvas.
//
// The video module (Qt Multimedia, see video_module_loader.h) is loaded and a
// player created on the first video; if the module cannot be loaded, the video
// reports why (for example a missing host OpenGL library) and images are not
// affected. Frames are handed to the canvas through Callbacks::presentVideoFrame,
// so the canvas applies zoom, fit, rotate, flip and panning to a video exactly
// as to an image. When the preferences ask for it, the player is closed again
// once no video has been shown for the configured delay; moving between
// videos (or back to one within the delay) keeps it open.
//
// While a video plays, Space toggles pause unless a KetupaView shortcut uses
// it (shortcuts are consumed before the key press reaches the window).
// Without video support in the build every call is a no-op.
class VideoPlaybackController final : public QObject {
    Q_OBJECT

public:
    struct Callbacks final {
        std::function<void(const QString &)> reportError;
        // A video started or stopped being shown.
        std::function<void(bool)> playingChanged;
        // The displayed video size changed (empty until the first frame).
        std::function<void(const QSize &)> videoSizeChanged;
        // Position, length, pause and volume, for the transport controls.
        std::function<void(const VideoPlaybackState &)> playbackStateChanged;
        // A decoded, upright frame for the canvas to draw, and the end of the
        // frames when the video stops.
        std::function<void(const QImage &)> presentVideoFrame;
        std::function<void()> videoFramesEnded;
    };

    // `window` receives the key presses no shortcut consumed (see above).
    VideoPlaybackController(QWidget *window, Callbacks callbacks, QObject *parent = nullptr);
    ~VideoPlaybackController() override;

    void applyPreferences(const ketupaview::ViewerPreferences &preferences);
    // `memoryData` holds an archive member's bytes; empty for files on disk.
    // `extractedFile` is a large archive member extracted to a temporary
    // file; the controller keeps it while the video is shown and lets go of
    // it (which removes it) after the player has stopped using it.
    // Returns false (after reporting why) when the video cannot be played.
    bool play(const ImageReference &source, QByteArray memoryData,
              std::shared_ptr<QTemporaryFile> extractedFile = {});
    void stop();
    [[nodiscard]] bool isPlaying() const noexcept;
    // Whether video files are pages: the preference, if this build can play them.
    [[nodiscard]] bool videoPagesEnabled() const noexcept;
    [[nodiscard]] QSize videoSize() const;
    // Whether a player currently exists (playing or kept for reuse).
    [[nodiscard]] bool hasPlayer() const noexcept;

    // Transport controls; no-ops while no video plays.
    void togglePause();
    // `exact` is accepted for the transport bar's fast seeks while dragging;
    // Qt Multimedia has a single seek mode, so it is currently ignored.
    void seek(double seconds, bool exact);
    void setVolume(int percent);
    void toggleMute();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    // Logs the message, then passes it to Callbacks::reportError.
    void reportError(const QString &message);
    [[nodiscard]] VideoPlayer *ensurePlayer();
    void startCurrent();
    void setPlaying(bool playing);
    // Closes an idle player and returns its memory.
    void releaseIdlePlayer();
    void scheduleIdleRelease();

    QPointer<QWidget> window_;
    Callbacks callbacks_;
    std::unique_ptr<VideoPlayer> player_;
    bool enabled_ = true;
    bool unloadWhenIdle_ = false;
    int unloadDelayMilliseconds_ = 0;
    QTimer *unloadTimer_ = nullptr;
    bool playing_ = false;
    // The current video and its bytes (archive members), kept while it plays.
    ImageReference currentSource_;
    QByteArray currentMemoryData_;
    std::shared_ptr<QTemporaryFile> currentExtractedFile_;
};

} // namespace ketupaview::ui
