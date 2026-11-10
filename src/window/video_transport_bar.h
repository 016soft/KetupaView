#pragma once

#include "theme/viewer_theme.h"
#include "video/video_playback_state.h"

#include <QWidget>

#include <functional>

class QHBoxLayout;
class QLabel;
class QSlider;
class QToolButton;

// The video row of the media controls: play/pause, elapsed time, a seek bar,
// the length, mute and volume. It replaces mpv's on-screen controller, which
// KetupaView's default mpv configuration leaves off. It only displays the
// state mpv reports and asks for changes through callbacks.
class VideoTransportBar final : public QWidget {
    Q_OBJECT

public:
    struct Callbacks final {
        std::function<void()> togglePause;
        // `exact` is false while dragging (fast keyframe seeks).
        std::function<void(double seconds, bool exact)> seek;
        std::function<void(int percent)> setVolume;
        std::function<void()> toggleMute;
    };

    explicit VideoTransportBar(QWidget *parent, Callbacks callbacks);

    void setState(const ketupaview::ui::VideoPlaybackState &state);
    void retranslate();
    void setTheme(const ketupaview::ui::themes::MediaControlTheme &theme);

    [[nodiscard]] static QString formatTime(double seconds, double durationSeconds);

private:
    void updateIcons();
    void arrangeRows(bool fullWidthSeekBar);

    Callbacks callbacks_;
    ketupaview::ui::themes::MediaControlTheme theme_;
    ketupaview::ui::VideoPlaybackState state_;
    QHBoxLayout *seekRow_ = nullptr;
    QHBoxLayout *controlsRow_ = nullptr;
    QToolButton *playPause_ = nullptr;
    QLabel *elapsed_ = nullptr;
    QSlider *position_ = nullptr;
    QLabel *duration_ = nullptr;
    QToolButton *mute_ = nullptr;
    QSlider *volume_ = nullptr;
};
