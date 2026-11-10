#include "mpv_video_widget.h"

#include "mpv_diagnostics.h"
#include "mpv_input_filter.h"
#include "mpv_library.h"
#include "mpv_memory_streams.h"
#include "../image/canvas_mouse_mapping.h"

#include <mpv/client.h>
#include <mpv/render_gl.h>
#include <mpv/stream_cb.h>

#include <ketupaview/core/log_categories.h>

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QUrl>
#include <QWheelEvent>
#include <QtGui/qguiapplication_platform.h>

#include <algorithm>
#include <clocale>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace ketupaview::ui {

namespace {

void *openGlProcAddress(void *, const char *name)
{
    QOpenGLContext *context = QOpenGLContext::currentContext();
    return context != nullptr ? reinterpret_cast<void *>(context->getProcAddress(name)) : nullptr;
}

void setOption(mpv_handle *handle, const char *name, const QString &value)
{
    const QByteArray utf8 = value.toUtf8();
    if (mpv().setOptionString(handle, name, utf8.constData()) < 0) {
        qCWarning(lcKetupaVideo, "mpv: could not set option %s=%s", name, utf8.constData());
    }
}

} // namespace

MpvVideoWidget::MpvVideoWidget(Configuration configuration, QWidget *parent)
    : QOpenGLWidget(parent)
    , configuration_(std::move(configuration))
    , memoryStreams_(std::make_shared<MpvMemoryStreams>())
{
    setObjectName(QStringLiteral("mpvVideoWidget"));
    // The default NoPartialUpdate invalidates framebuffer attachments between
    // frames. Mesa software GLX rejects its depth-attachment invalidation,
    // leaving GL_INVALID_ENUM for libmpv to consume on the next render.
    // mpv renders the complete FBO each frame; retaining it is safe and
    // avoids this driver-sensitive Qt invalidation path.
    setUpdateBehavior(QOpenGLWidget::PartialUpdate);
    setMouseTracking(true);
    setFocusPolicy(Qt::NoFocus);
    // The first player in a session opens libmpv; nothing loads it earlier.
    if (loadMpvLibrary(&initializationError_) == nullptr) {
        qCWarning(lcKetupaVideo, "Video player unavailable: libmpv is not loaded");
        return;
    }
    if (!createPlayer() && mpv_ != nullptr) {
        qCInfo(lcKetupaVideo, "Destroying the partly initialized mpv player");
        mpv().terminateDestroy(mpv_);
        mpv_ = nullptr;
    }
}

MpvVideoWidget::~MpvVideoWidget()
{
    // ~QOpenGLWidget destroys the context afterwards; its aboutToBeDestroyed
    // must not call back into this already destroyed part of the object.
    if (QOpenGLContext *glContext = context()) {
        disconnect(glContext, nullptr, this, nullptr);
    }
    destroyRenderContext();
    if (mpv_ != nullptr) {
        mpv().setWakeupCallback(mpv_, nullptr, nullptr);
        // Waits for mpv's threads, which also closes any open memory stream
        // before memoryStreams_ is released. Logged before and after: a hang
        // here leaves "terminating" as the last line.
        qCInfo(lcKetupaVideo, "Terminating the mpv player");
        QElapsedTimer timer;
        timer.start();
        mpv().terminateDestroy(mpv_);
        mpv_ = nullptr;
        qCInfo(lcKetupaVideo, "mpv player terminated in %lld ms", timer.elapsed());
    }
}

bool MpvVideoWidget::createPlayer()
{
    // libmpv refuses to start unless numbers are formatted the "C" way, and
    // QApplication has applied the user's locale. Qt formats numbers through
    // QLocale, so only C-library formatting (which mpv relies on) changes.
    std::setlocale(LC_NUMERIC, "C");
    qCInfo(lcKetupaVideo, "Creating the mpv player");
    mpv_ = mpv().create();
    if (mpv_ == nullptr) {
        qCWarning(lcKetupaVideo, "mpv_create failed");
        initializationError_ = tr("The mpv player could not be created.");
        return false;
    }
    // libmpv ignores the user's configuration unless asked. Options set here
    // are defaults: the user's mpv.conf, loaded by initialize, wins.
    setOption(mpv_, "config", QStringLiteral("yes"));
    setOption(mpv_, "config-dir", configuration_.configDirectory);
    setOption(mpv_, "input-default-bindings", QStringLiteral("yes"));
    setOption(mpv_, "terminal", QStringLiteral("no"));

    QFile inputConf(QDir(configuration_.configDirectory).filePath(QStringLiteral("input.conf")));
    if (inputConf.exists() && inputConf.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const MpvInputConfFilterResult filtered = filterMpvInputConf(
            QString::fromUtf8(inputConf.readAll()), configuration_.reservedKeys);
        filteredInputKeys_ = filtered.removedKeys;
        QFile filteredFile(inputConfDirectory_.filePath(QStringLiteral("input.conf")));
        if (inputConfDirectory_.isValid() &&
            filteredFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            filteredFile.write(filtered.content.toUtf8());
            filteredFile.close();
            setOption(mpv_, "input-conf", filteredFile.fileName());
        } else {
            // KetupaView shortcuts still never reach mpv (see forwardKeyPress).
            qCWarning(lcKetupaVideo,
                      "mpv: could not write the filtered input.conf; mpv loads the original");
        }
    }

    // mpv's messages reach the log through MPV_EVENT_LOG_MESSAGE.
    logMpvResult("mpv_request_log_messages", mpv().requestLogMessages(mpv_, mpvLogRequestLevel()));
    mpv().setWakeupCallback(
        mpv_,
        [](void *context) {
            auto *widget = static_cast<MpvVideoWidget *>(context);
            QMetaObject::invokeMethod(widget, [widget] { widget->processEvents(); },
                                      Qt::QueuedConnection);
        },
        this);
    // Loads mpv.conf and scripts; logged on both sides to locate a hang.
    qCInfo(lcKetupaVideo, "Initializing mpv (config folder %s)",
           QFileInfo::exists(configuration_.configDirectory) ? "present" : "missing");
    if (logMpvResult("mpv_initialize", mpv().initialize(mpv_)) < 0) {
        initializationError_ = tr("The mpv player could not be initialized.");
        return false;
    }
    char *version = mpv().getPropertyString(mpv_, "mpv-version");
    char *ffmpeg = mpv().getPropertyString(mpv_, "ffmpeg-version");
    qCInfo(lcKetupaVideo, "mpv initialized: %s, FFmpeg %s", version != nullptr ? version : "?",
           ffmpeg != nullptr ? ffmpeg : "?");
    mpv().free(version);
    mpv().free(ffmpeg);
    // Embedding needs these whatever the user's mpv.conf says: rendering
    // into this widget, and a player that stays alive between files.
    logMpvResult("set vo=libmpv", mpv().setPropertyString(mpv_, "vo", "libmpv"));
    logMpvResult("set idle=yes", mpv().setPropertyString(mpv_, "idle", "yes"));
    if (configuration_.decoderThreads > 0) {
        // Set after initialize, so it wins over vd-lavc-threads in mpv.conf.
        const QByteArray threads = QByteArray::number(configuration_.decoderThreads);
        logMpvResult("set vd-lavc-threads",
                     mpv().setPropertyString(mpv_, "vd-lavc-threads", threads.constData()));
    }
    mpv().observeProperty(mpv_, 0, "dwidth", MPV_FORMAT_INT64);
    mpv().observeProperty(mpv_, 0, "dheight", MPV_FORMAT_INT64);
    mpv().observeProperty(mpv_, 0, "time-pos", MPV_FORMAT_DOUBLE);
    mpv().observeProperty(mpv_, 0, "duration", MPV_FORMAT_DOUBLE);
    mpv().observeProperty(mpv_, 0, "pause", MPV_FORMAT_FLAG);
    mpv().observeProperty(mpv_, 0, "volume", MPV_FORMAT_DOUBLE);
    mpv().observeProperty(mpv_, 0, "mute", MPV_FORMAT_FLAG);
    if (logMpvResult("register archive memory stream",
                     mpv().streamCbAddRo(mpv_, MpvMemoryProtocol, memoryStreams_.get(),
                                         openMpvMemoryStream)) < 0) {
        qCWarning(lcKetupaVideo, "mpv: archive members cannot be played");
    }
    qCInfo(lcKetupaVideo, "mpv player ready");
    return true;
}

bool MpvVideoWidget::isValid() const noexcept
{
    return mpv_ != nullptr;
}

QString MpvVideoWidget::playbackErrorText(int error)
{
    switch (error) {
    case MPV_ERROR_UNKNOWN_FORMAT:
    case MPV_ERROR_UNSUPPORTED:
        return tr("This video format is not supported.");
    case MPV_ERROR_NOTHING_TO_PLAY:
        return tr("The file has no video or audio that can be played.");
    case MPV_ERROR_AO_INIT_FAILED:
        return tr("The audio output could not be opened.");
    case MPV_ERROR_VO_INIT_FAILED:
        return tr("The video output could not be opened.");
    case MPV_ERROR_LOADING_FAILED:
        return tr("The video could not be loaded. The file may be damaged or unreadable.");
    default:
        return tr("The video could not be played.");
    }
}

QString MpvVideoWidget::initializationError() const
{
    return initializationError_;
}

const MpvVideoWidget::Configuration &MpvVideoWidget::configuration() const noexcept
{
    return configuration_;
}

QStringList MpvVideoWidget::filteredInputKeys() const
{
    return filteredInputKeys_;
}

void MpvVideoWidget::initializeGL()
{
    if (mpv_ == nullptr || renderContext_ != nullptr) {
        return;
    }
    logCurrentOpenGlContext("Video widget GL context");
    mpv_opengl_init_params glInit{openGlProcAddress, nullptr};
    std::vector<mpv_render_param> parameters{
        {MPV_RENDER_PARAM_API_TYPE, const_cast<char *>(MPV_RENDER_API_TYPE_OPENGL)},
        {MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &glInit},
    };
    // X11 can provide its native display for VA-API hardware-decoding interop.
#if QT_CONFIG(xcb)
    if (auto *x11 = qGuiApp->nativeInterface<QNativeInterface::QX11Application>()) {
        parameters.push_back({MPV_RENDER_PARAM_X11_DISPLAY, x11->display()});
    }
#endif
    // Do not pass MPV_RENDER_PARAM_WL_DISPLAY on Wayland. It is optional,
    // needed only for some hardware-decoding interop, not for OpenGL video
    // presentation. Ubuntu 24.04's system libmpv 0.37.0 follows this hint
    // into libva-wayland during render_context_create and can segfault when
    // no working Wayland VA-API driver exists (e.g. nested Weston on llvmpipe).
    // Omitting it allows software-decoded video to render via Qt/OpenGL.
    parameters.push_back({MPV_RENDER_PARAM_INVALID, nullptr});
    qCInfo(lcKetupaVideo, "Creating the mpv OpenGL render context");
    if (logMpvResult("mpv_render_context_create",
                     mpv().renderContextCreate(&renderContext_, mpv_, parameters.data())) < 0) {
        renderContext_ = nullptr;
        emit playbackFailed(tr("mpv could not render into the KetupaView window."));
        return;
    }
    qCInfo(lcKetupaVideo, "mpv render context created");
    mpv().renderContextSetUpdateCallback(
        renderContext_,
        [](void *context) {
            auto *widget = static_cast<MpvVideoWidget *>(context);
            QMetaObject::invokeMethod(widget, [widget] { widget->update(); },
                                      Qt::QueuedConnection);
        },
        this);
    // The GL context goes away with the native window (for example when the
    // window is re-parented); the render context must be freed before that.
    connect(context(), &QOpenGLContext::aboutToBeDestroyed, this,
            &MpvVideoWidget::destroyRenderContext, Qt::DirectConnection);
    loadPending();
}

void MpvVideoWidget::destroyRenderContext()
{
    if (renderContext_ == nullptr) {
        return;
    }
    qCInfo(lcKetupaVideo, "Freeing the mpv render context");
    makeCurrent();
    mpv().renderContextSetUpdateCallback(renderContext_, nullptr, nullptr);
    mpv().renderContextFree(renderContext_);
    renderContext_ = nullptr;
    doneCurrent();
    qCInfo(lcKetupaVideo, "mpv render context freed");
}

void MpvVideoWidget::paintGL()
{
    if (renderContext_ == nullptr) {
        QOpenGLFunctions *functions = context()->functions();
        functions->glClearColor(backgroundColor_.redF(), backgroundColor_.greenF(),
                                backgroundColor_.blueF(), 1.0F);
        functions->glClear(GL_COLOR_BUFFER_BIT);
        return;
    }
    const qreal ratio = devicePixelRatioF();
    mpv_opengl_fbo framebuffer{static_cast<int>(defaultFramebufferObject()),
                               static_cast<int>(width() * ratio),
                               static_cast<int>(height() * ratio), 0};
    int flipY = 1;
    mpv_render_param parameters[]{
        {MPV_RENDER_PARAM_OPENGL_FBO, &framebuffer},
        {MPV_RENDER_PARAM_FLIP_Y, &flipY},
        {MPV_RENDER_PARAM_INVALID, nullptr},
    };
    const int result = mpv().renderContextRender(renderContext_, parameters);
    if (!firstFrameLogged_ && !videoSize_.isEmpty()) {
        // Once per file, after mpv knows the video size: shows that video
        // frames reach the window at all.
        firstFrameLogged_ = true;
        qCInfo(lcKetupaVideo, "First video frame rendered: %s (%dx%d framebuffer)",
               result < 0 ? mpv().errorString(result) : "ok", framebuffer.w, framebuffer.h);
    }
}

void MpvVideoWidget::playFile(const QString &path)
{
    {
        const std::lock_guard lock(memoryStreams_->mutex);
        memoryStreams_->buffers.clear();
    }
    qCInfo(lcKetupaVideo).noquote()
        << "Video requested: file," << describeMediaForLog(path, QFileInfo(path).size());
    pendingUrl_ = QDir::toNativeSeparators(path);
    loadPending();
}

void MpvVideoWidget::playMemory(QByteArray data, const QString &displayName)
{
    qCInfo(lcKetupaVideo).noquote()
        << "Video requested: archive member," << describeMediaForLog(displayName, data.size());
    QString url;
    {
        const std::lock_guard lock(memoryStreams_->mutex);
        memoryStreams_->buffers.clear();
        // The name keeps mpv's media-title and format probing meaningful.
        url = QStringLiteral("%1://%2/%3")
                  .arg(QLatin1StringView(MpvMemoryProtocol))
                  .arg(memoryStreams_->nextId++)
                  .arg(QString::fromLatin1(QUrl::toPercentEncoding(displayName)));
        memoryStreams_->buffers.emplace(url.toStdString(),
                                        std::make_shared<const QByteArray>(std::move(data)));
    }
    pendingUrl_ = url;
    loadPending();
}

void MpvVideoWidget::loadPending()
{
    // Without a render context the libmpv video output cannot start, so the
    // file waits until the widget's GL context is initialized.
    if (mpv_ == nullptr || !pendingUrl_) {
        return;
    }
    if (renderContext_ == nullptr) {
        qCInfo(lcKetupaVideo, "Video load waits for the widget's OpenGL context");
        return;
    }
    const QByteArray url = pendingUrl_->toUtf8();
    pendingUrl_.reset();
    firstFrameLogged_ = false;
    qCInfo(lcKetupaVideo, "Sending loadfile to mpv");
    command({"loadfile", url.constData(), "replace"});
    command({"set", "pause", "no"});
}

void MpvVideoWidget::setBackgroundColor(const QColor &color)
{
    backgroundColor_ = color.isValid() ? color : QColor(Qt::black);
    if (mpv_ != nullptr) {
        // mpv 0.38 renamed "background" to "background-color".
        // Linux users supply their distro's libmpv at runtime; Ubuntu 24.04
        // ships 0.37, so use the legacy property only when the modern one
        // is unavailable. Do not override a successful modern setting.
        const QByteArray value = backgroundColor_.name(QColor::HexRgb).toLatin1();
        if (mpv().setPropertyString(mpv_, "background-color", value.constData()) < 0 &&
            mpv().setPropertyString(mpv_, "background", value.constData()) < 0) {
            qCWarning(lcKetupaVideo, "mpv: could not set video background on this libmpv version");
        }
    }
    update();
}

void MpvVideoWidget::stop()
{
    pendingUrl_.reset();
    forwardedButtons_ = {};
    command({"stop"});
    const std::lock_guard lock(memoryStreams_->mutex);
    memoryStreams_->buffers.clear();
}

void MpvVideoWidget::command(std::initializer_list<const char *> arguments)
{
    if (mpv_ == nullptr) {
        return;
    }
    std::vector<const char *> list(arguments);
    list.push_back(nullptr);
    mpv().commandAsync(mpv_, 0, list.data());
}

QSize MpvVideoWidget::videoSize() const noexcept
{
    return videoSize_;
}

VideoPlaybackState MpvVideoWidget::playbackState() const noexcept
{
    return playbackState_;
}

void MpvVideoWidget::handlePropertyChange(const mpv_event_property &property)
{
    // Unavailable properties (no file loaded) arrive with MPV_FORMAT_NONE.
    const auto integer = [&property] {
        return property.format == MPV_FORMAT_INT64 ? *static_cast<std::int64_t *>(property.data)
                                                   : 0;
    };
    const auto number = [&property] {
        return property.format == MPV_FORMAT_DOUBLE ? *static_cast<double *>(property.data) : 0.0;
    };
    const auto flag = [&property] {
        return property.format == MPV_FORMAT_FLAG && *static_cast<int *>(property.data) != 0;
    };
    const std::string_view name(property.name);
    if (name == "dwidth" || name == "dheight") {
        QSize size = videoSize_;
        if (name == "dwidth") {
            size.setWidth(static_cast<int>(integer()));
        } else {
            size.setHeight(static_cast<int>(integer()));
        }
        if (size != videoSize_) {
            videoSize_ = size;
            emit videoSizeChanged(videoSize_);
        }
        return;
    }
    VideoPlaybackState state = playbackState_;
    if (name == "time-pos") {
        state.positionSeconds = number();
    } else if (name == "duration") {
        state.durationSeconds = number();
    } else if (name == "pause") {
        state.paused = flag();
    } else if (name == "volume") {
        state.volumePercent = qRound(number());
    } else if (name == "mute") {
        state.muted = flag();
    }
    if (state != playbackState_) {
        playbackState_ = state;
        emit playbackStateChanged(playbackState_);
    }
}

void MpvVideoWidget::processEvents()
{
    while (mpv_ != nullptr) {
        mpv_event *event = mpv().waitEvent(mpv_, 0);
        if (event->event_id == MPV_EVENT_NONE) {
            break;
        }
        switch (event->event_id) {
        case MPV_EVENT_SHUTDOWN:
            qCInfo(lcKetupaVideo, "mpv shut down (quit command)");
            emit playerShutDown();
            return;
        case MPV_EVENT_LOG_MESSAGE:
            logForwarder_.forward(*static_cast<mpv_event_log_message *>(event->data));
            break;
        case MPV_EVENT_COMMAND_REPLY:
            if (event->error < 0) {
                qCWarning(lcKetupaVideo, "mpv command failed: %s",
                          mpv().errorString(event->error));
            }
            break;
        case MPV_EVENT_START_FILE:
            qCInfo(lcKetupaVideo, "mpv: start file");
            break;
        case MPV_EVENT_FILE_LOADED:
            qCInfo(lcKetupaVideo, "mpv: file loaded");
            break;
        case MPV_EVENT_VIDEO_RECONFIG:
            qCInfo(lcKetupaVideo, "mpv: video output configured");
            break;
        case MPV_EVENT_PROPERTY_CHANGE:
            handlePropertyChange(*static_cast<mpv_event_property *>(event->data));
            break;
        case MPV_EVENT_END_FILE: {
            const auto *endFile = static_cast<mpv_event_end_file *>(event->data);
            if (endFile->reason == MPV_END_FILE_REASON_ERROR) {
                // mpv's own text is English only; it goes to the log and the
                // user sees a translated explanation.
                qCWarning(lcKetupaVideo, "mpv could not play the file: %s (%d)",
                          mpv().errorString(endFile->error), endFile->error);
                emit playbackFailed(playbackErrorText(endFile->error));
            } else {
                qCInfo(lcKetupaVideo, "mpv: end of file (%s)",
                       qUtf8Printable(mpvEndFileReasonName(endFile->reason)));
            }
            break;
        }
        default:
            break;
        }
    }
}

bool MpvVideoWidget::forwardKeyPress(const QKeyEvent &event)
{
    if (mpv_ == nullptr) {
        return false;
    }
    const QString name = mpvKeyName(event.key(), event.modifiers(), event.text());
    if (name.isEmpty() || configuration_.reservedKeys.contains(canonicalMpvKey(name))) {
        return false;
    }
    const QByteArray utf8 = name.toUtf8();
    command({"keypress", utf8.constData()});
    return true;
}

QString MpvVideoWidget::propertyString(const char *name) const
{
    if (mpv_ == nullptr) {
        return {};
    }
    char *value = mpv().getPropertyString(mpv_, name);
    const QString result = value != nullptr ? QString::fromUtf8(value) : QString();
    mpv().free(value);
    return result;
}

bool MpvVideoWidget::ketupaViewOwnsMouseInput(int input) const
{
    // The right button opens KetupaView's context menu.
    if (input == static_cast<int>(ketupaview::MouseInput::RightButton)) {
        return true;
    }
    const auto action = configuration_.mouseActions.value(input, ketupaview::MouseAction::None);
    // Panning has nothing to move on a video, so the left button goes to mpv
    // (its on-screen controller) unless it is bound to a real command.
    return action != ketupaview::MouseAction::None && action != ketupaview::MouseAction::Pan;
}

const char *MpvVideoWidget::mpvButtonName(Qt::MouseButton button)
{
    switch (button) {
    case Qt::LeftButton: return "MBTN_LEFT";
    case Qt::MiddleButton: return "MBTN_MID";
    case Qt::RightButton: return "MBTN_RIGHT";
    case Qt::BackButton: return "MBTN_BACK";
    case Qt::ForwardButton: return "MBTN_FORWARD";
    default: return nullptr;
    }
}

namespace {

std::optional<ketupaview::MouseInput> mouseInputForButton(Qt::MouseButton button, double x,
                                                          double width)
{
    switch (button) {
    case Qt::LeftButton: return leftClickInput(x, width);
    case Qt::MiddleButton: return ketupaview::MouseInput::MiddleButton;
    case Qt::RightButton: return ketupaview::MouseInput::RightButton;
    case Qt::BackButton: return ketupaview::MouseInput::BackButton;
    case Qt::ForwardButton: return ketupaview::MouseInput::ForwardButton;
    default: return std::nullopt;
    }
}

} // namespace

void MpvVideoWidget::mousePressEvent(QMouseEvent *event)
{
    const auto input = mouseInputForButton(event->button(), event->position().x(), width());
    const char *name = mpvButtonName(event->button());
    // Ignored events propagate to the canvas, which runs the KetupaView action.
    if (!input || name == nullptr || ketupaViewOwnsMouseInput(static_cast<int>(*input))) {
        event->ignore();
        return;
    }
    forwardedButtons_ |= event->button();
    command({"keydown", name});
    event->accept();
}

void MpvVideoWidget::mouseReleaseEvent(QMouseEvent *event)
{
    const char *name = mpvButtonName(event->button());
    if (name == nullptr || !forwardedButtons_.testFlag(event->button())) {
        event->ignore();
        return;
    }
    forwardedButtons_.setFlag(event->button(), false);
    command({"keyup", name});
    event->accept();
}

void MpvVideoWidget::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton ||
        ketupaViewOwnsMouseInput(static_cast<int>(ketupaview::MouseInput::DoubleClick))) {
        event->ignore();
        return;
    }
    command({"keypress", "MBTN_LEFT_DBL"});
    event->accept();
}

void MpvVideoWidget::mouseMoveEvent(QMouseEvent *event)
{
    const qreal ratio = devicePixelRatioF();
    const QByteArray x = QByteArray::number(qRound(event->position().x() * ratio));
    const QByteArray y = QByteArray::number(qRound(event->position().y() * ratio));
    command({"mouse", x.constData(), y.constData()});
    // The window still tracks the pointer (auto-hiding chrome and controls).
    event->ignore();
}

void MpvVideoWidget::wheelEvent(QWheelEvent *event)
{
    const int delta = event->angleDelta().y();
    const auto input = delta > 0 ? ketupaview::MouseInput::WheelUp
                                 : ketupaview::MouseInput::WheelDown;
    if (delta == 0 || ketupaViewOwnsMouseInput(static_cast<int>(input))) {
        event->ignore();
        return;
    }
    command({"keypress", delta > 0 ? "WHEEL_UP" : "WHEEL_DOWN"});
    event->accept();
}

void MpvVideoWidget::leaveEvent(QEvent *event)
{
    command({"keypress", "MOUSE_LEAVE"});
    QOpenGLWidget::leaveEvent(event);
}

} // namespace ketupaview::ui
