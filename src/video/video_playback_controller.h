#pragma once

#include "video_playback_state.h"

#include <ketupaview/core/image_sequence.h>
#include <ketupaview/core/viewer_command.h>
#include <ketupaview/core/viewer_preferences.h>

#include <QByteArray>
#include <QColor>
#include <QObject>
#include <QPointer>
#include <QSize>
#include <QString>

#include <functional>

class QTimer;
class QWidget;

namespace ketupaview::ui {

class MpvVideoWidget;

// Shows video pages in place of the image inside the canvas.
//
// The mpv widget is created on the first video, as a child of the canvas
// below its overlays (toasts, loading indicator), and is recreated when the
// mpv configuration folder, decoder threads or KetupaView's shortcuts change.
// Creating it lazily keeps image-only sessions free of OpenGL window
// composition. When the preferences ask for it, the player is closed again
// once no video has been shown for the configured delay; moving between
// videos (or back to one within the delay) keeps it open.
// Without libmpv in the build every call is a no-op.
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
    };

    // `settingsFilePath` locates KetupaView's own mpv folder (see
    // mpv_config_location.h).
    VideoPlaybackController(QWidget *canvas, QString settingsFilePath, Callbacks callbacks,
                            QObject *parent = nullptr);
    ~VideoPlaybackController() override;

    // KetupaView's own mpv folder, the default configuration folder.
    [[nodiscard]] QString defaultConfigDirectory() const;

    // The canvas background, used around the video as well.
    void setBackgroundColor(const QColor &color);
    // Call after the window's shortcuts reflect `preferences`.
    void applyPreferences(const ketupaview::ViewerPreferences &preferences);
    // `memoryData` holds an archive member's bytes; empty for files on disk.
    // Returns false (after reporting why) when the video cannot be played.
    bool play(const ImageReference &source, QByteArray memoryData);
    void stop();
    [[nodiscard]] bool isPlaying() const noexcept;
    [[nodiscard]] QSize videoSize() const;
    // Whether an mpv player currently exists (playing or kept for reuse).
    [[nodiscard]] bool hasPlayer() const noexcept;
    // Applies an image view command (zoom, fit, rotate, flip) to the playing
    // video. Returns false when no video plays or the command is not a view
    // command, so the caller applies it to the image instead.
    bool handleViewCommand(ketupaview::ViewerCommand command);

    // Transport controls; no-ops while no video plays.
    void togglePause();
    // `exact` is false for fast keyframe seeks while dragging.
    void seek(double seconds, bool exact);
    void setVolume(int percent);
    void toggleMute();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    // Logs the message, then passes it to Callbacks::reportError.
    void reportError(const QString &message);
    [[nodiscard]] MpvVideoWidget *ensureWidget();
    void startCurrent();
    void setPlaying(bool playing);
    // Closes an idle player and returns its memory.
    void releaseIdlePlayer();
    void scheduleIdleRelease();

    // The canvas is destroyed before its window, which may still deliver events.
    QPointer<QWidget> canvas_;
    QWidget *window_ = nullptr;
    QString defaultConfigDirectory_;
    Callbacks callbacks_;
    QPointer<MpvVideoWidget> widget_;
    bool enabled_ = true;
    QString configDirectory_;
    QColor backgroundColor_{Qt::black};
    QMap<int, ketupaview::MouseAction> mouseActions_;
    int decoderThreads_ = 0;
    bool unloadWhenIdle_ = false;
    int unloadDelayMilliseconds_ = 0;
    QTimer *unloadTimer_ = nullptr;
    bool playing_ = false;
    // The current video, replayed when the widget has to be recreated.
    ImageReference currentSource_;
    QByteArray currentMemoryData_;
};

} // namespace ketupaview::ui
