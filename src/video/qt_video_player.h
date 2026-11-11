#pragma once

#include "video_playback_state.h"

#include <QByteArray>
#include <QElapsedTimer>
#include <QImage>
#include <QObject>
#include <QSize>
#include <QString>
#include <QVideoFrame>

#include <atomic>
#include <mutex>

class QAudioOutput;
class QBuffer;
class QMediaPlayer;
class QTimer;
class QVideoSink;

namespace ketupaview::ui {

// Video playback for KetupaView: Qt Multimedia's FFmpeg backend decodes, and
// a QVideoSink hands each frame to KetupaView as a QImage, which the image
// canvas draws like an animation frame. There is no player widget, so zoom,
// fit, rotate, flip, panning and the overlays work exactly as for images.
//
// The sink may emit frames on a decoder or render thread. Only the newest
// frame is kept; one queued delivery converts it on this object's thread, so
// a slow GUI drops frames instead of building a queue.
class QtVideoPlayer final : public QObject {
    Q_OBJECT

public:
    explicit QtVideoPlayer(QObject *parent = nullptr);
    ~QtVideoPlayer() override;

    void playFile(const QString &path);
    // Plays an archive member that the loader has read into memory;
    // `displayName` gives Qt the suffix it uses to choose the demuxer.
    void playMemory(QByteArray data, const QString &displayName);
    void stop();
    void togglePause();
    // Qt has a single seek mode, so fast keyframe seeking while dragging is
    // not available.
    void seek(double seconds);
    void setVolume(int percent);
    void toggleMute();

    // Displayed size after the frame's rotation; empty before a frame.
    [[nodiscard]] QSize videoSize() const noexcept;
    [[nodiscard]] VideoPlaybackState playbackState() const noexcept;

signals:
    // An upright frame ready to show (rotation and mirroring applied).
    void frameReady(const QImage &frame);
    void playbackFailed(const QString &message);
    void videoSizeChanged(const QSize &size);
    void playbackStateChanged(const ketupaview::ui::VideoPlaybackState &state);

private:
    void startPlayback();
    void releaseSource();
    // Runs on the sink's thread.
    void storeFrame(const QVideoFrame &frame);
    // Runs on this object's thread.
    void deliverLatestFrame();
    void publishState();
    // Reports a video stream that produced no frame (see FirstFrameTimeoutMs).
    void reportUndecodableVideo();
    void logMediaInformation();
    void logFrameStatistics(bool force);

    QMediaPlayer *player_ = nullptr;
    QAudioOutput *audioOutput_ = nullptr;
    QVideoSink *sink_ = nullptr;
    QBuffer *memorySource_ = nullptr;
    QTimer *firstFrameTimer_ = nullptr;
    QByteArray memoryData_;

    std::mutex frameMutex_;
    QVideoFrame latestFrame_;
    std::atomic<bool> deliveryPending_{false};
    std::atomic<bool> acceptingFrames_{false};

    QSize videoSize_{0, 0};
    VideoPlaybackState state_;
    int volumePercent_ = 100;

    // Frame statistics (shown, dropped, conversion time), logged every few
    // seconds under ketupaview.video.
    QElapsedTimer statisticsTimer_;
    std::atomic<int> framesReceived_{0};
    std::atomic<int> framesReplaced_{0};
    int framesDelivered_ = 0;
    qint64 conversionNsTotal_ = 0;
    qint64 conversionNsMaximum_ = 0;
    bool firstFrameLogged_ = false;
    bool mediaInformationLogged_ = false;
};

} // namespace ketupaview::ui
