#include "video_playback_controller.h"

#include "mpv_config_location.h"
#include "mpv_default_config.h"
#include "video_formats.h"

#include <ketupaview/core/log_categories.h>

#ifdef KETUPAVIEW_HAS_MPV
#include "mpv_input_filter.h"
#include "mpv_library.h"
#include "mpv_video_widget.h"
#include "opengl_availability.h"
#endif

#include <QAction>
#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QKeyEvent>
#include <QTimer>
#include <QWidget>

#include <algorithm>

#if defined(__GLIBC__)
#include <malloc.h>
#endif

namespace ketupaview::ui {
namespace {

QString fromUtf8Path(const std::string &path)
{
    return QString::fromUtf8(path.data(), static_cast<qsizetype>(path.size()));
}

#ifdef KETUPAVIEW_HAS_MPV
MpvVideoWidget::Configuration desiredConfiguration(
    QWidget *window, const QString &configDirectory,
    const QMap<int, ketupaview::MouseAction> &mouseActions, int decoderThreads)
{
    // Every window shortcut, including fixed ones such as Quit, is reserved.
    QList<QKeySequence> shortcuts;
    for (const QAction *action : window->findChildren<QAction *>()) {
        shortcuts.append(action->shortcuts());
    }
    return {configDirectory, reservedMpvKeys(shortcuts), mouseActions, decoderThreads};
}

bool sameConfiguration(const MpvVideoWidget::Configuration &left,
                       const MpvVideoWidget::Configuration &right)
{
    return left.configDirectory == right.configDirectory &&
           left.reservedKeys == right.reservedKeys && left.mouseActions == right.mouseActions &&
           left.decoderThreads == right.decoderThreads;
}

// KetupaView's image view commands expressed with mpv's video properties.
// Zoom steps match the canvas (1.2x) on mpv's log2 zoom scale.
bool runViewCommand(MpvVideoWidget &widget, ketupaview::ViewerCommand command)
{
    using ketupaview::ViewerCommand;
    switch (command) {
    case ViewerCommand::ZoomIn: widget.command({"add", "video-zoom", "0.263"}); return true;
    case ViewerCommand::ZoomOut: widget.command({"add", "video-zoom", "-0.263"}); return true;
    case ViewerCommand::FitToWindow:
        widget.command({"set", "video-unscaled", "no"});
        widget.command({"set", "panscan", "0"});
        widget.command({"set", "video-zoom", "0"});
        widget.command({"set", "video-pan-x", "0"});
        widget.command({"set", "video-pan-y", "0"});
        return true;
    case ViewerCommand::FitToWidth:
        // mpv has no width-only fit; panscan fills the window, cropping the
        // overflowing side, which matches fit-to-width for wide windows.
        widget.command({"set", "video-unscaled", "no"});
        widget.command({"set", "video-zoom", "0"});
        widget.command({"set", "panscan", "1"});
        return true;
    case ViewerCommand::ActualSize:
        widget.command({"set", "panscan", "0"});
        widget.command({"set", "video-zoom", "0"});
        widget.command({"set", "video-unscaled", "yes"});
        return true;
    case ViewerCommand::RotateClockwise:
        widget.command({"cycle-values", "video-rotate", "0", "90", "180", "270"});
        return true;
    case ViewerCommand::RotateCounterClockwise:
        widget.command({"cycle-values", "!reverse", "video-rotate", "0", "90", "180", "270"});
        return true;
    case ViewerCommand::FlipHorizontal: widget.command({"vf", "toggle", "hflip"}); return true;
    case ViewerCommand::FlipVertical: widget.command({"vf", "toggle", "vflip"}); return true;
    default: return false;
    }
}
#endif

} // namespace

VideoPlaybackController::VideoPlaybackController(QWidget *canvas, QString settingsFilePath,
                                                 Callbacks callbacks, QObject *parent)
    : QObject(parent)
    , canvas_(canvas)
    , window_(canvas->window())
    , defaultConfigDirectory_(ketupaViewMpvConfigDirectory(settingsFilePath))
    , callbacks_(std::move(callbacks))
    , unloadTimer_(new QTimer(this))
{
    unloadTimer_->setSingleShot(true);
    connect(unloadTimer_, &QTimer::timeout, this, &VideoPlaybackController::releaseIdlePlayer);
    canvas_->installEventFilter(this);
    // Key presses that no KetupaView shortcut consumed propagate up to the
    // window, where they are offered to mpv.
    window_->installEventFilter(this);
}

VideoPlaybackController::~VideoPlaybackController() = default;

void VideoPlaybackController::reportError(const QString &message)
{
    // Every message the user sees about video is also in the log.
    qCWarning(lcKetupaVideo).noquote() << "Video error shown to the user:" << message;
    if (callbacks_.reportError) {
        callbacks_.reportError(message);
    }
}

QString VideoPlaybackController::defaultConfigDirectory() const
{
    return defaultConfigDirectory_;
}

void VideoPlaybackController::setBackgroundColor(const QColor &color)
{
    backgroundColor_ = color;
#ifdef KETUPAVIEW_HAS_MPV
    if (widget_ != nullptr) {
        widget_->setBackgroundColor(color);
    }
#endif
}

void VideoPlaybackController::applyPreferences(const ketupaview::ViewerPreferences &preferences)
{
    enabled_ = preferences.enableVideoPlayback && videoPlaybackAvailable();
    setVideoPlaybackEnabled(enabled_);
    configDirectory_ =
        effectiveMpvConfigDirectory(preferences.mpvConfigDirectory, defaultConfigDirectory_);
    mouseActions_ = preferences.mouseActions;
    decoderThreads_ = std::max(0, preferences.videoDecoderThreads);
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
#ifdef KETUPAVIEW_HAS_MPV
        delete widget_;
#endif
        return;
    }
    // Only KetupaView's own folder is filled in; a folder the user chose is
    // used exactly as it is.
    if (configDirectory_ == defaultConfigDirectory_) {
        (void)ensureDefaultMpvConfig(configDirectory_);
    }
#ifdef KETUPAVIEW_HAS_MPV
    // A changed configuration or shortcut set needs a new player; the
    // current video restarts in it.
    if (playing_ && widget_ != nullptr &&
        !sameConfiguration(widget_->configuration(),
                           desiredConfiguration(window_, configDirectory_, mouseActions_, decoderThreads_))) {
        startCurrent();
    }
#endif
}

bool VideoPlaybackController::play(const ImageReference &source, QByteArray memoryData)
{
    if (!enabled_) {
        reportError(tr("Video playback is turned off in Preferences."));
        return false;
    }
    // Another video within the delay keeps the existing player.
    unloadTimer_->stop();
    currentSource_ = source;
    currentMemoryData_ = std::move(memoryData);
    setPlaying(true);
    startCurrent();
    return playing_;
}

void VideoPlaybackController::startCurrent()
{
#ifdef KETUPAVIEW_HAS_MPV
    MpvVideoWidget *widget = canvas_ != nullptr ? ensureWidget() : nullptr;
    if (widget == nullptr) {
        setPlaying(false);
        return;
    }
    widget->setGeometry(canvas_->rect());
    widget->lower();
    widget->show();
    if (currentSource_.isArchiveEntry()) {
        widget->playMemory(currentMemoryData_,
                           QFileInfo(fromUtf8Path(currentSource_.entryPath)).fileName());
    } else {
        widget->playFile(fromUtf8Path(currentSource_.containerPath));
    }
#else
    reportError(tr("This KetupaView build has no video player."));
    setPlaying(false);
#endif
}

void VideoPlaybackController::stop()
{
    currentSource_ = {};
    currentMemoryData_.clear();
#ifdef KETUPAVIEW_HAS_MPV
    if (widget_ != nullptr) {
        widget_->stop();
        widget_->hide();
    }
#endif
    setPlaying(false);
    scheduleIdleRelease();
}

void VideoPlaybackController::scheduleIdleRelease()
{
#ifdef KETUPAVIEW_HAS_MPV
    if (unloadWhenIdle_ && widget_ != nullptr && !playing_) {
        unloadTimer_->start(unloadDelayMilliseconds_);
    }
#endif
}

void VideoPlaybackController::releaseIdlePlayer()
{
#ifdef KETUPAVIEW_HAS_MPV
    if (playing_ || widget_ == nullptr) {
        return;
    }
    // Destroying the player stops mpv's threads and frees its decoders and
    // frames. The libmpv library itself stays loaded; reopening it is cheap.
    delete widget_;
#if defined(__GLIBC__)
    // glibc keeps freed memory in its arenas; hand it back to the system.
    malloc_trim(0);
#endif
#endif
}

bool VideoPlaybackController::hasPlayer() const noexcept
{
#ifdef KETUPAVIEW_HAS_MPV
    return widget_ != nullptr;
#else
    return false;
#endif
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
#ifdef KETUPAVIEW_HAS_MPV
    if (playing_ && widget_ != nullptr) {
        return widget_->videoSize();
    }
#endif
    return {};
}

bool VideoPlaybackController::handleViewCommand(ketupaview::ViewerCommand command)
{
#ifdef KETUPAVIEW_HAS_MPV
    return playing_ && widget_ != nullptr && runViewCommand(*widget_, command);
#else
    Q_UNUSED(command);
    return false;
#endif
}

void VideoPlaybackController::togglePause()
{
#ifdef KETUPAVIEW_HAS_MPV
    if (playing_ && widget_ != nullptr) {
        widget_->command({"cycle", "pause"});
    }
#endif
}

void VideoPlaybackController::seek(double seconds, bool exact)
{
#ifdef KETUPAVIEW_HAS_MPV
    if (playing_ && widget_ != nullptr) {
        const QByteArray target = QByteArray::number(std::max(seconds, 0.0), 'f', 3);
        widget_->command({"seek", target.constData(), exact ? "absolute+exact" : "absolute+keyframes"});
    }
#else
    Q_UNUSED(seconds);
    Q_UNUSED(exact);
#endif
}

void VideoPlaybackController::setVolume(int percent)
{
#ifdef KETUPAVIEW_HAS_MPV
    if (playing_ && widget_ != nullptr) {
        const QByteArray volume = QByteArray::number(std::clamp(percent, 0, 100));
        widget_->command({"set", "volume", volume.constData()});
    }
#else
    Q_UNUSED(percent);
#endif
}

void VideoPlaybackController::toggleMute()
{
#ifdef KETUPAVIEW_HAS_MPV
    if (playing_ && widget_ != nullptr) {
        widget_->command({"cycle", "mute"});
    }
#endif
}

MpvVideoWidget *VideoPlaybackController::ensureWidget()
{
#ifdef KETUPAVIEW_HAS_MPV
    MpvVideoWidget::Configuration configuration =
        desiredConfiguration(window_, configDirectory_, mouseActions_, decoderThreads_);
    if (widget_ != nullptr) {
        if (sameConfiguration(widget_->configuration(), configuration)) {
            return widget_;
        }
        delete widget_;
    }
    // A missing libmpv is reported by the widget below. A missing OpenGL
    // driver must be caught before the widget joins the window: Qt would
    // otherwise switch the whole window to OpenGL and stop drawing it.
    if (mpvLibraryLoaded() || loadMpvLibrary(nullptr) != nullptr) {
        if (!openGlAvailability().usable) {
            reportError(
                tr("Videos cannot be played because this system has no usable OpenGL graphics "
                   "driver. Install or update the graphics driver (in a virtual machine, turn "
                   "on 3D acceleration). Image viewing is not affected. Details are in "
                   "KetupaView.log in KetupaView's settings folder."));
            return nullptr;
        }
    }
    auto *widget = new MpvVideoWidget(std::move(configuration), canvas_);
    if (!widget->isValid()) {
        reportError(widget->initializationError());
        delete widget;
        return nullptr;
    }
    if (!widget->filteredInputKeys().isEmpty()) {
        qInfo("mpv input.conf: skipped KetupaView-owned keys: %s",
              qUtf8Printable(widget->filteredInputKeys().join(QStringLiteral(", "))));
    }
    widget->setBackgroundColor(backgroundColor_);
    connect(widget, &MpvVideoWidget::playbackFailed, this,
            [this](const QString &message) { reportError(message); });
    connect(widget, &MpvVideoWidget::videoSizeChanged, this, [this](const QSize &size) {
        if (callbacks_.videoSizeChanged) {
            callbacks_.videoSizeChanged(size);
        }
    });
    connect(widget, &MpvVideoWidget::playbackStateChanged, this,
            [this](const VideoPlaybackState &state) {
                if (callbacks_.playbackStateChanged) {
                    callbacks_.playbackStateChanged(state);
                }
            });
    connect(widget, &MpvVideoWidget::playerShutDown, this, [this, widget] {
        widget->hide();
        widget->deleteLater();
        setPlaying(false);
        reportError(tr("The player was closed. Open the video again to replay it."));
    });
    widget_ = widget;
    return widget;
#else
    return nullptr;
#endif
}

bool VideoPlaybackController::eventFilter(QObject *watched, QEvent *event)
{
#ifdef KETUPAVIEW_HAS_MPV
    if (widget_ != nullptr && canvas_ != nullptr) {
        if (watched == canvas_ && event->type() == QEvent::Resize) {
            widget_->setGeometry(canvas_->rect());
        } else if (watched == window_ && event->type() == QEvent::KeyPress && playing_ &&
                   widget_->isVisible()) {
            if (widget_->forwardKeyPress(*static_cast<QKeyEvent *>(event))) {
                return true;
            }
        }
    }
#endif
    return QObject::eventFilter(watched, event);
}

} // namespace ketupaview::ui
