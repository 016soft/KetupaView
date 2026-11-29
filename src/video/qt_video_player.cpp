#include "qt_video_player.h"

#include <ketupaview/core/log_categories.h>

#include <QAudio>
#include <QAudioOutput>
#include <QBuffer>
#include <QFileInfo>
#include <QLibrary>
#include <QMediaMetaData>
#include <QMediaPlayer>
#include <QThread>
#include <QTimer>
#include <QTransform>
#include <QUrl>
#include <QVideoFrameFormat>
#include <QVideoSink>

#include <algorithm>

namespace ketupaview::ui {
namespace {

constexpr qint64 StatisticsIntervalMs = 5000;
// A video stream that yields no frame for this long while playing cannot be
// decoded here. Qt Multimedia reports no error for that (for example AV1 with
// Qt's Windows FFmpeg, which only decodes AV1 in hardware), so the player
// would otherwise stay blank without explanation.
constexpr int FirstFrameTimeoutMs = 5000;

// QVideoFrame::toImage() already applies the surface format's transform
// (where the FFmpeg backend puts a file's rotation metadata, verified with a
// display-rotated MP4), but not the frame's own presentation transform. Apply
// only the latter, rotation before mirroring as Qt documents it.
QImage uprightImage(const QVideoFrame &frame)
{
    QImage image = frame.toImage();
    if (image.isNull()) {
        return image;
    }
    const int degrees = static_cast<int>(frame.rotation());
    if (degrees != 0) {
        image = image.transformed(QTransform().rotate(degrees));
    }
    if (frame.mirrored()) {
        image = image.flipped(Qt::Horizontal);
    }
    return image;
}

QString mediaDescription(const QString &name, qint64 bytes)
{
    // The log names the container, never the file.
    const QString suffix = QFileInfo(name).suffix().toLower();
    return bytes >= 0 ? QStringLiteral("%1, %2 KiB").arg(suffix).arg(bytes / 1024) : suffix;
}

QMediaPlayer *createMediaPlayer(QObject *parent)
{
#ifdef KETUPAVIEW_QT611_FLATPAK_DECODER_WORKAROUND
    // Qt 6.11's FFmpeg backend can successfully create a Vulkan device, then
    // fail to decode AV1 because the device has no video decode queue. Qt
    // only tries the software decoder if opening the hardware codec fails;
    // a later frame failure does not trigger that fallback. Exclude Vulkan
    // in this package, not all hardware acceleration. Qt caches the device
    // list, so apply this before constructing the first multimedia object.
    constexpr auto deviceVariable = "QT_FFMPEG_DECODING_HW_DEVICE_TYPES";
    if (!qEnvironmentVariableIsSet(deviceVariable)) {
        QByteArray devices("vaapi");
        // An explicit device list bypasses Qt's normal NVIDIA driver precheck.
        // Keep its checks before attempting CUDA on a Linux host.
        if (QFileInfo::exists(QStringLiteral("/proc/driver/nvidia/version"))) {
            QLibrary decoder(QStringLiteral("libnvcuvid.so"));
            if (decoder.load()) {
                decoder.unload();
                devices.prepend("cuda,");
            }
        }
        if (qputenv(deviceVariable, devices)) {
            qCInfo(lcKetupaVideo).noquote()
                << "Qt 6.11 Flatpak decoder workaround: hardware devices" << devices;
        } else {
            qCWarning(lcKetupaVideo) << "Could not configure Qt 6.11 Flatpak decoder devices";
        }
    }
#endif
    return new QMediaPlayer(parent);
}

} // namespace

QtVideoPlayer::QtVideoPlayer(QObject *parent)
    : QObject(parent)
    , player_(createMediaPlayer(this))
    , audioOutput_(new QAudioOutput(this))
    , sink_(new QVideoSink(this))
    , firstFrameTimer_(new QTimer(this))
{
    firstFrameTimer_->setSingleShot(true);
    firstFrameTimer_->setInterval(FirstFrameTimeoutMs);
    connect(firstFrameTimer_, &QTimer::timeout, this, &QtVideoPlayer::reportUndecodableVideo);
    player_->setAudioOutput(audioOutput_);
    player_->setVideoSink(sink_);
    // Videos loop like animated images.
    player_->setLoops(QMediaPlayer::Infinite);
    setVolume(volumePercent_);

    connect(sink_, &QVideoSink::videoFrameChanged, this,
            [this](const QVideoFrame &frame) { storeFrame(frame); }, Qt::DirectConnection);
    connect(player_, &QMediaPlayer::errorOccurred, this,
            [this](QMediaPlayer::Error error, const QString &errorString) {
                if (error == QMediaPlayer::NoError) {
                    return;
                }
                qCWarning(lcKetupaVideo).noquote()
                    << "Qt Multimedia error" << int(error) << errorString;
                emit playbackFailed(errorString.isEmpty()
                                        ? tr("The video could not be played.")
                                        : errorString);
            });
    connect(player_, &QMediaPlayer::mediaStatusChanged, this,
            [this](QMediaPlayer::MediaStatus status) {
                qCDebug(lcKetupaVideo) << "Qt Multimedia media status" << status;
                // Looping and seeking report LoadedMedia again; log once per source.
                if (status == QMediaPlayer::LoadedMedia && !mediaInformationLogged_) {
                    mediaInformationLogged_ = true;
                    logMediaInformation();
                }
            });
    connect(player_, &QMediaPlayer::positionChanged, this, [this](qint64 position) {
        state_.positionSeconds = static_cast<double>(position) / 1000.0;
        publishState();
    });
    connect(player_, &QMediaPlayer::durationChanged, this, [this](qint64 duration) {
        state_.durationSeconds = static_cast<double>(std::max<qint64>(duration, 0)) / 1000.0;
        publishState();
    });
    connect(player_, &QMediaPlayer::playbackStateChanged, this,
            [this](QMediaPlayer::PlaybackState playbackState) {
                state_.paused = playbackState == QMediaPlayer::PausedState;
                // Only time spent playing counts towards the first frame.
                if (playbackState == QMediaPlayer::PlayingState && acceptingFrames_ &&
                    !firstFrameLogged_) {
                    firstFrameTimer_->start();
                } else {
                    firstFrameTimer_->stop();
                }
                publishState();
            });
    connect(audioOutput_, &QAudioOutput::mutedChanged, this, [this](bool muted) {
        state_.muted = muted;
        publishState();
    });
}

QtVideoPlayer::~QtVideoPlayer()
{
    // Stop the decoder and detach the sink first, so no frame callback runs
    // on another thread while this object is being destroyed.
    acceptingFrames_ = false;
    // stop() emits state changes synchronously; the receivers may already
    // be gone (the main window deletes its widgets before the player).
    blockSignals(true);
    player_->stop();
    player_->setVideoSink(nullptr);
    sink_->disconnect(this);
    logFrameStatistics(true);
}

void QtVideoPlayer::playFile(const QString &path)
{
    releaseSource();
    qCInfo(lcKetupaVideo).noquote()
        << "Qt Multimedia: playing" << mediaDescription(path, QFileInfo(path).size());
    player_->setSource(QUrl::fromLocalFile(path));
    startPlayback();
}

void QtVideoPlayer::playMemory(QByteArray data, const QString &displayName)
{
    releaseSource();
    qCInfo(lcKetupaVideo).noquote() << "Qt Multimedia: playing archive member"
                                    << mediaDescription(displayName, data.size());
    memoryData_ = std::move(data);
    memorySource_ = new QBuffer(&memoryData_, this);
    memorySource_->open(QIODevice::ReadOnly);
    // The URL is only a hint (suffix and MIME type); the bytes come from the
    // buffer, which stays alive until the next source.
    player_->setSourceDevice(memorySource_, QUrl(QStringLiteral("memory:///") + displayName));
    startPlayback();
}

void QtVideoPlayer::startPlayback()
{
    videoSize_ = {};
    state_ = {};
    state_.volumePercent = volumePercent_;
    state_.muted = audioOutput_->isMuted();
    firstFrameLogged_ = false;
    mediaInformationLogged_ = false;
    statisticsTimer_.start();
    acceptingFrames_ = true;
    player_->play();
    firstFrameTimer_->start();
    publishState();
}

void QtVideoPlayer::reportUndecodableVideo()
{
    if (!acceptingFrames_ || firstFrameLogged_ || !player_->hasVideo() ||
        player_->playbackState() != QMediaPlayer::PlayingState) {
        return;
    }
    QString codec = player_->metaData().stringValue(QMediaMetaData::VideoCodec);
    if (codec.isEmpty()) {
        codec = tr("unknown");
    }
    qCWarning(lcKetupaVideo).noquote()
        << "Qt Multimedia: no video frame after" << FirstFrameTimeoutMs << "ms; codec" << codec;
    emit playbackFailed(
        tr("This video cannot be decoded on this system (%1 video). Its codec may need a "
           "hardware decoder that is not available.")
            .arg(codec));
}

void QtVideoPlayer::stop()
{
    acceptingFrames_ = false;
    player_->stop();
    releaseSource();
    logFrameStatistics(true);
}

void QtVideoPlayer::releaseSource()
{
    acceptingFrames_ = false;
    firstFrameTimer_->stop();
    player_->setSource({});
    {
        const std::lock_guard lock(frameMutex_);
        latestFrame_ = {};
    }
    if (memorySource_ != nullptr) {
        memorySource_->close();
        delete memorySource_;
        memorySource_ = nullptr;
    }
    memoryData_.clear();
}

void QtVideoPlayer::togglePause()
{
    if (player_->playbackState() == QMediaPlayer::PlayingState) {
        player_->pause();
    } else {
        player_->play();
    }
}

void QtVideoPlayer::seek(double seconds)
{
    player_->setPosition(static_cast<qint64>(std::max(seconds, 0.0) * 1000.0));
}

void QtVideoPlayer::setVolume(int percent)
{
    volumePercent_ = std::clamp(percent, 0, 100);
    // The slider is perceptual; QAudioOutput is linear.
    audioOutput_->setVolume(QAudio::convertVolume(static_cast<float>(volumePercent_) / 100.0F,
                                                  QAudio::LogarithmicVolumeScale,
                                                  QAudio::LinearVolumeScale));
    state_.volumePercent = volumePercent_;
    publishState();
}

void QtVideoPlayer::toggleMute()
{
    audioOutput_->setMuted(!audioOutput_->isMuted());
}

QSize QtVideoPlayer::videoSize() const noexcept
{
    return videoSize_;
}

VideoPlaybackState QtVideoPlayer::playbackState() const noexcept
{
    return state_;
}

void QtVideoPlayer::storeFrame(const QVideoFrame &frame)
{
    if (!acceptingFrames_ || !frame.isValid()) {
        return;
    }
    ++framesReceived_;
    {
        const std::lock_guard lock(frameMutex_);
        if (latestFrame_.isValid()) {
            ++framesReplaced_; // the previous one was never shown
        }
        latestFrame_ = frame;
    }
    if (!deliveryPending_.exchange(true)) {
        // Dropped automatically if this object is destroyed first.
        QMetaObject::invokeMethod(this, &QtVideoPlayer::deliverLatestFrame,
                                  Qt::QueuedConnection);
    }
}

void QtVideoPlayer::deliverLatestFrame()
{
    QVideoFrame frame;
    {
        const std::lock_guard lock(frameMutex_);
        frame = std::move(latestFrame_);
        latestFrame_ = {};
        deliveryPending_ = false;
    }
    if (!acceptingFrames_ || !frame.isValid()) {
        return;
    }
    QElapsedTimer conversion;
    conversion.start();
    QImage image = uprightImage(frame);
    const qint64 conversionNs = conversion.nsecsElapsed();
    if (image.isNull()) {
        return;
    }
    if (!firstFrameLogged_) {
        firstFrameLogged_ = true;
        firstFrameTimer_->stop();
        qCInfo(lcKetupaVideo).noquote()
            << "Qt Multimedia first frame:" << frame.size() << "pixel format"
            << frame.pixelFormat() << "handle" << frame.handleType() << "rotation"
            << int(frame.surfaceFormat().rotation()) << "+" << int(frame.rotation())
            << "converted in" << conversionNs / 1000 << "us"
            << (QThread::currentThread() == thread() ? "" : "(off the GUI thread)");
    }
    ++framesDelivered_;
    conversionNsTotal_ += conversionNs;
    conversionNsMaximum_ = std::max(conversionNsMaximum_, conversionNs);
    if (image.size() != videoSize_) {
        videoSize_ = image.size();
        emit videoSizeChanged(videoSize_);
    }
    emit frameReady(image);
    logFrameStatistics(false);
}

void QtVideoPlayer::publishState()
{
    emit playbackStateChanged(state_);
}

void QtVideoPlayer::logMediaInformation()
{
    const QMediaMetaData metaData = player_->metaData();
    qCInfo(lcKetupaVideo).noquote()
        << "Qt Multimedia media: container" << metaData.stringValue(QMediaMetaData::FileFormat)
        << "| video" << metaData.stringValue(QMediaMetaData::VideoCodec)
        << metaData.stringValue(QMediaMetaData::Resolution)
        << metaData.stringValue(QMediaMetaData::VideoFrameRate) << "fps"
        << "| audio" << metaData.stringValue(QMediaMetaData::AudioCodec)
        << "| duration" << player_->duration() << "ms"
        << "| seekable" << player_->isSeekable();
}

void QtVideoPlayer::logFrameStatistics(bool force)
{
    const qint64 elapsedMs = statisticsTimer_.isValid() ? statisticsTimer_.elapsed() : 0;
    if (elapsedMs <= 0 || (!force && elapsedMs < StatisticsIntervalMs)) {
        return;
    }
    const int received = framesReceived_.exchange(0);
    const int replaced = framesReplaced_.exchange(0);
    if (received > 0 || framesDelivered_ > 0) {
        const double seconds = static_cast<double>(elapsedMs) / 1000.0;
        qCInfo(lcKetupaVideo).noquote()
            << QStringLiteral("Qt Multimedia frames over %1 s: %2 received (%3/s), %4 shown "
                              "(%5/s), %6 dropped; toImage+orient avg %7 ms, max %8 ms")
                   .arg(seconds, 0, 'f', 1)
                   .arg(received)
                   .arg(received / seconds, 0, 'f', 1)
                   .arg(framesDelivered_)
                   .arg(framesDelivered_ / seconds, 0, 'f', 1)
                   .arg(replaced)
                   .arg(framesDelivered_ > 0 ? conversionNsTotal_ / 1e6 / framesDelivered_ : 0.0,
                        0, 'f', 2)
                   .arg(conversionNsMaximum_ / 1e6, 0, 'f', 2);
    }
    framesDelivered_ = 0;
    conversionNsTotal_ = 0;
    conversionNsMaximum_ = 0;
    statisticsTimer_.restart();
}

} // namespace ketupaview::ui
