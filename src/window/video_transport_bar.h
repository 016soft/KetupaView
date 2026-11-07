#pragma once

#include "video/video_playback_state.h"

#include <QWidget>

#include <functional>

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

    [[nodiscard]] static QString formatTime(double seconds, double durationSeconds);

private:
    void updateIcons();

    Callbacks callbacks_;
    ketupaview::ui::VideoPlaybackState state_;
    QToolButton *playPause_ = nullptr;
    QLabel *elapsed_ = nullptr;
    QSlider *position_ = nullptr;
    QLabel *duration_ = nullptr;
    QToolButton *mute_ = nullptr;
    QSlider *volume_ = nullptr;
};
