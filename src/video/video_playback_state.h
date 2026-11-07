#pragma once

namespace ketupaview::ui {

// What the transport controls show for the playing video, as reported by mpv.
struct VideoPlaybackState final {
    double positionSeconds = 0.0;
    // Zero until mpv knows the length (and for live streams).
    double durationSeconds = 0.0;
    bool paused = false;
    // mpv's volume in percent (0-100 with KetupaView's default volume-max).
    int volumePercent = 100;
    bool muted = false;

    friend bool operator==(const VideoPlaybackState &, const VideoPlaybackState &) = default;
};

} // namespace ketupaview::ui
