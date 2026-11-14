#include "video_playback_controller.h"

#include "flatpak_codec_hint.h"
#include "video_formats.h"

#include <ketupaview/core/log_categories.h>

#ifdef KETUPAVIEW_HAS_VIDEO
#include "video_module_loader.h"
#endif
#include "video_player.h"

#include <QEvent>
#include <QFileInfo>
#include <QTemporaryFile>
#include <QKeyEvent>
#include <QTimer>
#include <QWidget>

#include <algorithm>
#include <utility>

#if defined(__GLIBC__)
#include <malloc.h>
#endif

namespace ketupaview::ui {
namespace {

QString fromUtf8Path(const std::string &path)
{
    return QString::fromUtf8(path.data(), static_cast<qsizetype>(path.size()));
}

} // namespace

VideoPlaybackController::VideoPlaybackController(QWidget *window, Callbacks callbacks,
                                                 QObject *parent)
    : QObject(parent)
    , window_(window)
    , callbacks_(std::move(callbacks))
    , unloadTimer_(new QTimer(this))
{
    unloadTimer_->setSingleShot(true);
    connect(unloadTimer_, &QTimer::timeout, this, &VideoPlaybackController::releaseIdlePlayer);
    // Key presses that no KetupaView shortcut consumed propagate up to the
    // window; Space among them toggles pause.
    window_->installEventFilter(this);
}

VideoPlaybackController::~VideoPlaybackController()
{
    // The window's widgets that the callbacks update are deleted before this
    // controller (Qt deletes children in creation order), and closing the
    // player can still report state. Drop the callbacks first.
    callbacks_ = {};
    unloadTimer_->stop();
    player_.reset();
}

void VideoPlaybackController::reportError(const QString &message)
{
    // Every message the user sees about video is also in the log.
    qCWarning(lcKetupaVideo).noquote() << "Video error shown to the user:" << message;
    if (callbacks_.reportError) {
        callbacks_.reportError(message);
    }
}

void VideoPlaybackController::applyPreferences(const ketupaview::ViewerPreferences &preferences)
{
    enabled_ = preferences.enableVideoPlayback && videoPlaybackAvailable();
    unloadWhenIdle_ = preferences.unloadVideoPlayerWhenIdle;
    unloadDelayMilliseconds_ =
        std::clamp(preferences.videoPlayerUnloadDelaySeconds, 0,
                   ketupaview::MaximumVideoPlayerUnloadDelaySeconds) * 1000;
    if (!unloadWhenIdle_) {
        unloadTimer_->stop();
    } else if (!playing_) {
        scheduleIdleRelease();
    }
    if (!enabled_) {
        stop();
        player_.reset();
    }
}

bool VideoPlaybackController::play(const ImageReference &source, QByteArray memoryData,
                                   std::shared_ptr<QTemporaryFile> extractedFile)
{
    if (!enabled_) {
        reportError(tr("Video playback is turned off in Preferences."));
        return false;
    }
    // Another video within the delay keeps the existing player.
    unloadTimer_->stop();
    // A previous extracted file is released only after the player has moved
    // on to the new source (Windows cannot remove a file that is still open).
    const std::shared_ptr<QTemporaryFile> previousExtractedFile =
        std::exchange(currentExtractedFile_, std::move(extractedFile));
    currentSource_ = source;
    currentMemoryData_ = std::move(memoryData);
    setPlaying(true);
    startCurrent();
    return playing_;
}

void VideoPlaybackController::startCurrent()
{
#ifdef KETUPAVIEW_HAS_VIDEO
    VideoPlayer *player = ensurePlayer();
    if (player == nullptr) {
        setPlaying(false);
        return;
    }
    if (currentExtractedFile_ != nullptr) {
        player->playFile(currentExtractedFile_->fileName());
    } else if (currentSource_.isArchiveEntry()) {
        player->playMemory(currentMemoryData_,
                           QFileInfo(fromUtf8Path(currentSource_.entryPath)).fileName());
    } else {
        player->playFile(fromUtf8Path(currentSource_.containerPath));
    }
#else
    reportError(tr("This KetupaView build has no video player."));
    setPlaying(false);
#endif
}

bool VideoPlaybackController::videoPagesEnabled() const noexcept
{
    return enabled_;
}

void VideoPlaybackController::stop()
{
    currentSource_ = {};
    currentMemoryData_.clear();
#ifdef KETUPAVIEW_HAS_VIDEO
    if (player_ != nullptr) {
        player_->stop();
    }
#endif
    // The player has let go of the source; this removes an extracted file.
    currentExtractedFile_.reset();
    if (playing_ && callbacks_.videoFramesEnded) {
        callbacks_.videoFramesEnded();
    }
    setPlaying(false);
    scheduleIdleRelease();
}

void VideoPlaybackController::scheduleIdleRelease()
{
    if (unloadWhenIdle_ && player_ != nullptr && !playing_) {
        unloadTimer_->start(unloadDelayMilliseconds_);
    }
}

void VideoPlaybackController::releaseIdlePlayer()
{
#ifdef KETUPAVIEW_HAS_VIDEO
    if (playing_ || player_ == nullptr) {
        return;
    }
    // Destroying the QMediaPlayer stops its threads and frees its decoders
    // and frames. The video module itself stays loaded.
    player_.reset();
#if defined(__GLIBC__)
    // glibc keeps freed memory in its arenas; hand it back to the system.
    malloc_trim(0);
#endif
#endif
}

bool VideoPlaybackController::hasPlayer() const noexcept
{
    return player_ != nullptr;
}

void VideoPlaybackController::setPlaying(bool playing)
{
    if (playing_ == playing) {
        return;
    }
    playing_ = playing;
    if (callbacks_.playingChanged) {
        callbacks_.playingChanged(playing);
    }
}

bool VideoPlaybackController::isPlaying() const noexcept
{
    return playing_;
}

QSize VideoPlaybackController::videoSize() const
{
#ifdef KETUPAVIEW_HAS_VIDEO
    if (playing_ && player_ != nullptr) {
        return player_->videoSize();
    }
#endif
    return {};
}

void VideoPlaybackController::togglePause()
{
#ifdef KETUPAVIEW_HAS_VIDEO
    if (playing_ && player_ != nullptr) {
        player_->togglePause();
    }
#endif
}

void VideoPlaybackController::seek(double seconds, bool exact)
{
    Q_UNUSED(exact);
#ifdef KETUPAVIEW_HAS_VIDEO
    if (playing_ && player_ != nullptr) {
        player_->seek(seconds);
    }
#else
    Q_UNUSED(seconds);
#endif
}

void VideoPlaybackController::setVolume(int percent)
{
#ifdef KETUPAVIEW_HAS_VIDEO
    if (playing_ && player_ != nullptr) {
        player_->setVolume(percent);
    }
#else
    Q_UNUSED(percent);
#endif
}

void VideoPlaybackController::toggleMute()
{
#ifdef KETUPAVIEW_HAS_VIDEO
    if (playing_ && player_ != nullptr) {
        player_->toggleMute();
    }
#endif
}

VideoPlayer *VideoPlaybackController::ensurePlayer()
{
#ifdef KETUPAVIEW_HAS_VIDEO
    if (player_ != nullptr) {
        return player_.get();
    }
    const VideoModule &module = videoModule();
    if (module.factory == nullptr) {
        reportError(module.userMessage);
        return nullptr;
    }
    VideoPlayerCallbacks callbacks;
    callbacks.frameReady = [this](const QImage &frame) {
        if (playing_ && callbacks_.presentVideoFrame) {
            callbacks_.presentVideoFrame(frame);
        }
    };
    callbacks.playbackFailed = [this](const QString &message) {
        reportError(withFlatpakCodecHint(message, missingFlatpakCodecExtension()));
    };
    callbacks.videoSizeChanged = [this](const QSize &size) {
        if (callbacks_.videoSizeChanged) {
            callbacks_.videoSizeChanged(size);
        }
    };
    callbacks.playbackStateChanged = [this](const VideoPlaybackState &state) {
        if (callbacks_.playbackStateChanged) {
            callbacks_.playbackStateChanged(state);
        }
    };
    player_.reset(module.factory(VideoPlayerInterfaceVersion, &callbacks));
    if (player_ == nullptr) {
        reportError(videoModuleLoadMessage({}, true));
    }
    return player_.get();
#else
    return nullptr;
#endif
}

bool VideoPlaybackController::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == window_ && event->type() == QEvent::KeyPress && playing_) {
        const auto *keyEvent = static_cast<QKeyEvent *>(event);
        if (keyEvent->key() == Qt::Key_Space && keyEvent->modifiers() == Qt::NoModifier &&
            !keyEvent->isAutoRepeat()) {
            togglePause();
            return true;
        }
    }
    return QObject::eventFilter(watched, event);
}

} // namespace ketupaview::ui
