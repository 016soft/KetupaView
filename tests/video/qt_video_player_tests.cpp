// Tests for Qt Multimedia video playback: real decoding of the video fixtures
// through QVideoSink, archive-style playback from memory, the transport state,
// the canvas keeping its view transform for frames, click-to-pause on the
// canvas and Space toggling pause through VideoPlaybackController.
// Usage: ketupaview_qt_video_player_tests <fixture directory>
//        ketupaview_qt_video_player_tests --measure <video> <seconds>
// --measure only plays the file into a visible ImageCanvas for the given time,
// so the backend's ketupaview.video frame statistics (frames shown, dropped,
// conversion time) can be read from the log; it checks nothing.
#include "image/image_canvas.h"
#include "video/qt_video_player.h"
#include "video/video_playback_controller.h"

#include <QApplication>
#include <QColor>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QKeyEvent>
#include <QMouseEvent>

#include <cmath>
#include <functional>
#include <iostream>
#include <memory>

using ketupaview::ui::QtVideoPlayer;
using ketupaview::ui::VideoPlaybackState;

namespace {

bool check(bool condition, const std::string &description)
{
    std::cout << (condition ? "PASS: " : "FAIL: ") << description << '\n';
    return condition;
}

bool decoderDevicePolicy()
{
    constexpr auto variable = "QT_FFMPEG_DECODING_HW_DEVICE_TYPES";
    const bool wasSet = qEnvironmentVariableIsSet(variable);
    const QByteArray previous = qgetenv(variable);
    QtVideoPlayer player;
#ifdef KETUPAVIEW_QT611_FLATPAK_DECODER_WORKAROUND
    if (!wasSet) {
        const QByteArray selected = qgetenv(variable);
        return check(selected == "vaapi" || selected == "cuda,vaapi",
                     "Qt 6.11 Flatpak: exclude Vulkan, retain supported hardware backends");
    }
#endif
    return check(qEnvironmentVariableIsSet(variable) == wasSet &&
                     qgetenv(variable) == previous,
                 "decoder policy respects an explicit override or unchanged native default");
}

bool waitFor(const std::function<bool()> &condition, int timeoutMs)
{
    QElapsedTimer timer;
    timer.start();
    while (!condition() && timer.elapsed() < timeoutMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    return condition();
}

struct Observed final {
    int frames = 0;
    QSize frameSize;
    VideoPlaybackState state;
    QString error;
};

void observe(QtVideoPlayer &player, Observed &observed)
{
    QObject::connect(&player, &QtVideoPlayer::frameReady, [&observed](const QImage &frame) {
        ++observed.frames;
        observed.frameSize = frame.size();
    });
    QObject::connect(&player, &QtVideoPlayer::playbackStateChanged,
                     [&observed](const VideoPlaybackState &state) { observed.state = state; });
    QObject::connect(&player, &QtVideoPlayer::playbackFailed,
                     [&observed](const QString &message) { observed.error = message; });
}

// `mayNeedHardware`: the FFmpeg build may lack a software decoder for this
// codec (Qt's Windows FFmpeg decodes AV1 only in hardware). Then the player
// must report that it cannot decode the video instead of staying blank.
bool decodesFile(const QString &path, const QSize &expectedSize, bool mayNeedHardware = false)
{
    const std::string name = QFileInfo(path).fileName().toStdString();
    QtVideoPlayer player;
    Observed observed;
    observe(player, observed);
    player.playFile(path);
    const bool settled =
        waitFor([&] { return observed.frames >= 10 || !observed.error.isEmpty(); }, 15000);
    if (mayNeedHardware && observed.frames == 0 && !observed.error.isEmpty()) {
        std::cout << "SKIP: " << name << ": not decodable here, reported as: "
                  << observed.error.toStdString() << '\n';
        return check(observed.error.contains(QStringLiteral("cannot be decoded")),
                     name + ": an undecodable video is reported, not shown blank");
    }
    bool ok = check(settled && observed.error.isEmpty(),
                    name + ": at least 10 frames decoded" +
                        (observed.error.isEmpty() ? "" : " (" + observed.error.toStdString() + ")"));
    ok &= check(observed.frameSize == expectedSize,
                name + ": frame size " + std::to_string(observed.frameSize.width()) + "x" +
                    std::to_string(observed.frameSize.height()));
    ok &= check(player.videoSize() == observed.frameSize, name + ": videoSize matches frames");
    ok &= check(observed.state.durationSeconds > 0.0, name + ": duration known");

    player.togglePause();
    ok &= check(waitFor([&] { return observed.state.paused; }, 3000), name + ": pauses");
    player.seek(0.5);
    ok &= check(waitFor([&] { return std::abs(observed.state.positionSeconds - 0.5) < 0.2; }, 5000),
                name + ": seek while paused moves the position");
    player.togglePause();
    ok &= check(waitFor([&] { return !observed.state.paused; }, 3000), name + ": resumes");

    player.stop();
    QCoreApplication::processEvents();
    const int framesAtStop = observed.frames;
    waitFor([] { return false; }, 300);
    ok &= check(observed.frames == framesAtStop, name + ": no frames after stop");
    return ok;
}

bool decodesMemory(const QString &path)
{
    QFile file(path);
    if (!check(file.open(QIODevice::ReadOnly), "memory: fixture readable")) {
        return false;
    }
    QtVideoPlayer player;
    Observed observed;
    observe(player, observed);
    player.playMemory(file.readAll(), QStringLiteral("clip.mp4"));
    return check(waitFor([&] { return observed.frames >= 5 || !observed.error.isEmpty(); }, 15000) &&
                     observed.error.isEmpty(),
                 "memory: archive-style playback decodes frames");
}

bool transportState()
{
    QtVideoPlayer player;
    Observed observed;
    observe(player, observed);
    player.setVolume(40);
    bool ok = check(observed.state.volumePercent == 40, "volume reported in percent");
    player.toggleMute();
    ok &= check(waitFor([&] { return observed.state.muted; }, 1000), "mute reported");
    player.setVolume(250);
    ok &= check(observed.state.volumePercent == 100, "volume clamps to 100");
    return ok;
}

bool canvasKeepsViewForFrames()
{
    ImageCanvas canvas;
    canvas.resize(800, 600);
    canvas.setImage(QImage(320, 240, QImage::Format_RGB32));
    canvas.rotateBy(90);
    QImage frame(640, 360, QImage::Format_RGB32);
    frame.fill(Qt::red);
    canvas.setVideoFrame(frame);
    bool ok = check(canvas.imageSize() == QSize(640, 360), "canvas shows the video frame");
    ok &= check(canvas.displaySize() == QSize(360, 640), "rotation kept across video frames");
    canvas.stopVideoFrames();
    ok &= check(canvas.imageSize() == QSize(640, 360), "last frame stays after stop");
    return ok;
}

void sendLeftClick(QWidget &widget, QPointF from, QPointF to)
{
    QMouseEvent press(QEvent::MouseButtonPress, from, widget.mapToGlobal(from), Qt::LeftButton,
                      Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(&widget, &press);
    QMouseEvent release(QEvent::MouseButtonRelease, to, widget.mapToGlobal(to), Qt::LeftButton,
                        Qt::NoButton, Qt::NoModifier);
    QCoreApplication::sendEvent(&widget, &release);
}

void sendMouse(QWidget &widget, QEvent::Type type, QPointF position, Qt::MouseButtons buttons)
{
    QMouseEvent event(type, position, widget.mapToGlobal(position),
                      type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton, buttons,
                      Qt::NoModifier);
    QCoreApplication::sendEvent(&widget, &event);
}

// A starting video shows the background, not its 1x1 black placeholder
// scaled to the window (the "black rectangle" while navigating to a video).
bool canvasAwaitsFirstVideoFrame()
{
    ImageCanvas canvas;
    canvas.resize(200, 150);
    canvas.setBackgroundColor(QColor(40, 90, 160));
    QImage placeholder(1, 1, QImage::Format_RGB32);
    placeholder.fill(Qt::black);
    canvas.setImage(placeholder);
    const QPoint center(100, 75);
    bool ok = check(QColor(canvas.grab().toImage().pixel(center)) == QColor(Qt::black),
                    "precondition: the placeholder is drawn as a black area");
    canvas.awaitVideoFrame();
    ok &= check(canvas.awaitingVideoFrame() &&
                    QColor(canvas.grab().toImage().pixel(center)) == QColor(40, 90, 160),
                "while waiting for the first frame only the background is drawn");
    QImage frame(16, 9, QImage::Format_RGB32);
    frame.fill(Qt::red);
    canvas.setVideoFrame(frame);
    ok &= check(!canvas.awaitingVideoFrame() &&
                    QColor(canvas.grab().toImage().pixel(center)) == QColor(Qt::red),
                "the first frame replaces the background");
    canvas.awaitVideoFrame();
    canvas.setImage(placeholder);
    ok &= check(!canvas.awaitingVideoFrame(), "a new page ends the wait");
    return ok;
}

// Default mouse actions with the double click unbound, so a video click
// toggles at once instead of after the double-click interval.
QMap<int, ketupaview::MouseAction> actionsWithoutDoubleClick()
{
    auto actions = ketupaview::ViewerPreferences::defaults().mouseActions;
    actions[static_cast<int>(ketupaview::MouseInput::DoubleClick)] =
        ketupaview::MouseAction::None;
    return actions;
}

bool canvasClickTogglesVideo()
{
    ImageCanvas canvas;
    canvas.resize(800, 600);
    canvas.setCommandDispatcher([](ketupaview::ViewerCommand, std::optional<QPointF>) {});
    canvas.setMouseActions(actionsWithoutDoubleClick());
    int clicks = 0;
    canvas.setVideoClickHandler([&clicks] { ++clicks; });
    const QPointF center(400, 300);
    canvas.setImage(QImage(320, 240, QImage::Format_RGB32));
    sendLeftClick(canvas, center, center);
    bool ok = check(clicks == 0, "a click on an image is not a video click");
    canvas.setVideoFrame(QImage(320, 240, QImage::Format_RGB32));
    sendLeftClick(canvas, center, center);
    ok &= check(clicks == 1, "a click on a video (left button = Pan) toggles pause");
    sendLeftClick(canvas, center, center + QPointF(60, 0));
    ok &= check(clicks == 1, "dragging a video does not toggle pause");
    auto actions = actionsWithoutDoubleClick();
    actions[static_cast<int>(ketupaview::MouseInput::LeftButton)] = ketupaview::MouseAction::NextPage;
    canvas.setMouseActions(actions);
    sendLeftClick(canvas, center, center);
    ok &= check(clicks == 1, "a left button bound to a command keeps that command");
    canvas.setMouseActions(actionsWithoutDoubleClick());
    canvas.zoomIn();
    sendLeftClick(canvas, center, center);
    ok &= check(clicks == 2, "a click on a zoomed video toggles pause");
    canvas.setPauseVideoOnClick(false);
    sendLeftClick(canvas, center, center);
    ok &= check(clicks == 2, "with pause on click off, a zoomed video click does not pause");
    canvas.fitToWindow();
    canvas.setImage(QImage(320, 240, QImage::Format_RGB32));
    canvas.setVideoFrame(QImage(320, 240, QImage::Format_RGB32));
    sendLeftClick(canvas, center, center);
    ok &= check(clicks == 2, "with pause on click off, a video click does not pause");
    canvas.setPauseVideoOnClick(true);
    canvas.stopVideoFrames();
    sendLeftClick(canvas, center, center);
    ok &= check(clicks == 2, "no video click after the video stopped");
    return ok;
}

// The native window move takes the pointer, so it must wait for a drag:
// a click toggles pause and a drag moves the window.
bool videoClickDefersWindowMove()
{
    ImageCanvas canvas;
    canvas.resize(800, 600);
    canvas.setCommandDispatcher([](ketupaview::ViewerCommand, std::optional<QPointF>) {});
    canvas.setMouseActions(actionsWithoutDoubleClick());
    canvas.setMoveWindowByDraggingImage(true);
    int systemMoves = 0;
    canvas.setSystemMoveHandler([&systemMoves] { ++systemMoves; return true; });
    int clicks = 0;
    canvas.setVideoClickHandler([&clicks] { ++clicks; });
    canvas.setImage(QImage(320, 240, QImage::Format_RGB32));
    canvas.setVideoFrame(QImage(320, 240, QImage::Format_RGB32));
    const QPointF center(400, 300);
    sendLeftClick(canvas, center, center);
    bool ok = check(clicks == 1 && systemMoves == 0,
                    "a video click pauses without starting a window move");
    sendMouse(canvas, QEvent::MouseButtonPress, center, Qt::LeftButton);
    ok &= check(systemMoves == 0, "a video press waits before moving the window");
    sendMouse(canvas, QEvent::MouseMove, center + QPointF(40, 0), Qt::LeftButton);
    ok &= check(systemMoves == 1, "dragging a video moves the window");
    // The window manager swallows the release of a native move.
    sendLeftClick(canvas, center, center);
    ok &= check(clicks == 2, "a click after a window move still toggles pause");

    canvas.setPauseVideoOnClick(false);
    sendMouse(canvas, QEvent::MouseButtonPress, center, Qt::LeftButton);
    ok &= check(systemMoves == 2, "with pause on click off, a press moves the window at once");
    sendMouse(canvas, QEvent::MouseButtonRelease, center, Qt::NoButton);
    ok &= check(clicks == 2, "with pause on click off, the click does not pause");
    return ok;
}

// The default double click (full screen) must not pause: the click waits
// for the double-click interval and a double click cancels it.
bool doubleClickDoesNotPause()
{
    ImageCanvas canvas;
    canvas.resize(800, 600);
    int commands = 0;
    canvas.setCommandDispatcher(
        [&commands](ketupaview::ViewerCommand, std::optional<QPointF>) { ++commands; });
    int clicks = 0;
    canvas.setVideoClickHandler([&clicks] { ++clicks; });
    canvas.setImage(QImage(320, 240, QImage::Format_RGB32));
    canvas.setVideoFrame(QImage(320, 240, QImage::Format_RGB32));
    const QPointF center(400, 300);
    const int interval = QApplication::doubleClickInterval();
    sendLeftClick(canvas, center, center);
    bool ok = check(clicks == 0, "a click waits while a double click may follow");
    ok &= check(waitFor([&] { return clicks == 1; }, interval + 2000),
                "the click toggles pause after the double-click interval");
    sendLeftClick(canvas, center, center);
    sendMouse(canvas, QEvent::MouseButtonPress, center, Qt::LeftButton);
    sendMouse(canvas, QEvent::MouseButtonDblClick, center, Qt::LeftButton);
    sendMouse(canvas, QEvent::MouseButtonRelease, center, Qt::NoButton);
    waitFor([] { return false; }, interval + 200);
    ok &= check(clicks == 1 && commands == 1,
                "a double click runs its action without toggling pause");
    return ok;
}

// Clicks on the media controls' background reach the canvas but are not
// video clicks (they used to pause the video next to the seek bar).
bool childControlClickDoesNotPause()
{
    ImageCanvas canvas;
    canvas.resize(800, 600);
    canvas.setCommandDispatcher([](ketupaview::ViewerCommand, std::optional<QPointF>) {});
    canvas.setMouseActions(actionsWithoutDoubleClick());
    int clicks = 0;
    canvas.setVideoClickHandler([&clicks] { ++clicks; });
    canvas.setImage(QImage(320, 240, QImage::Format_RGB32));
    canvas.setVideoFrame(QImage(320, 240, QImage::Format_RGB32));
    QWidget controls(&canvas);
    controls.setGeometry(0, 500, 800, 100);
    controls.show();
    const QPointF onControls(400, 550);
    sendLeftClick(canvas, onControls, onControls);
    bool ok = check(clicks == 0, "a click passed on by a child control does not pause");
    sendLeftClick(canvas, {400, 300}, {400, 300});
    ok &= check(clicks == 1, "a click beside the child control still pauses");
    return ok;
}

bool spaceTogglesPause(const QString &path)
{
    QWidget window;
    VideoPlaybackState state;
    int frames = 0;
    ketupaview::ui::VideoPlaybackController::Callbacks callbacks;
    callbacks.playbackStateChanged = [&state](const VideoPlaybackState &s) { state = s; };
    callbacks.presentVideoFrame = [&frames](const QImage &) { ++frames; };
    ketupaview::ui::VideoPlaybackController controller(&window, std::move(callbacks));
    controller.applyPreferences(ketupaview::ViewerPreferences::defaults());
    ketupaview::ImageReference source;
    source.containerPath = path.toStdString();
    bool ok = check(controller.play(source, {}), "controller: play starts");
    ok &= check(waitFor([&] { return frames >= 3; }, 10000), "controller: frames reach the canvas");
    QKeyEvent space(QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier, QStringLiteral(" "));
    QCoreApplication::sendEvent(&window, &space);
    ok &= check(waitFor([&] { return state.paused; }, 3000), "controller: Space pauses");
    QKeyEvent ctrlSpace(QEvent::KeyPress, Qt::Key_Space, Qt::ControlModifier, QStringLiteral(" "));
    QCoreApplication::sendEvent(&window, &ctrlSpace);
    waitFor([] { return false; }, 300);
    ok &= check(state.paused, "controller: Ctrl+Space is left to shortcuts");
    QCoreApplication::sendEvent(&window, &space);
    ok &= check(waitFor([&] { return !state.paused; }, 3000), "controller: Space resumes");
    controller.stop();
    QCoreApplication::sendEvent(&window, &space);
    ok &= check(!controller.isPlaying(), "controller: Space does nothing after stop");
    return ok;
}

// Destroying a playing controller must not call back: the main window deletes
// the widgets its callbacks update before the controller.
bool destroyingControllerDoesNotCallBack(const QString &path)
{
    QWidget window;
    bool receiversGone = false;
    int lateCallbacks = 0;
    int frames = 0;
    ketupaview::ui::VideoPlaybackController::Callbacks callbacks;
    callbacks.playbackStateChanged = [&](const VideoPlaybackState &) {
        lateCallbacks += receiversGone ? 1 : 0;
    };
    callbacks.presentVideoFrame = [&](const QImage &) { ++frames; };
    callbacks.playingChanged = [&](bool) { lateCallbacks += receiversGone ? 1 : 0; };
    callbacks.videoFramesEnded = [&] { lateCallbacks += receiversGone ? 1 : 0; };
    auto controller = std::make_unique<ketupaview::ui::VideoPlaybackController>(
        &window, std::move(callbacks));
    controller->applyPreferences(ketupaview::ViewerPreferences::defaults());
    ketupaview::ImageReference source;
    source.containerPath = path.toStdString();
    bool ok = check(controller->play(source, {}), "teardown: play starts");
    ok &= check(waitFor([&] { return frames >= 3; }, 10000), "teardown: frames arrive");
    receiversGone = true;
    controller.reset();
    QCoreApplication::processEvents();
    ok &= check(lateCallbacks == 0, "teardown: destroying a playing controller calls nothing back");
    return ok;
}

int measure(const QString &path, int seconds)
{
    ImageCanvas canvas;
    canvas.resize(1280, 720);
    canvas.show();
    QtVideoPlayer player;
    int painted = 0;
    QObject::connect(&player, &QtVideoPlayer::frameReady, [&](const QImage &frame) {
        canvas.setVideoFrame(frame);
        canvas.repaint(); // include the canvas draw in the measured cost
        ++painted;
    });
    QObject::connect(&player, &QtVideoPlayer::playbackFailed, [](const QString &message) {
        std::cerr << "playback failed: " << message.toStdString() << '\n';
    });
    canvas.setImage(QImage(16, 9, QImage::Format_RGB32));
    QElapsedTimer timer;
    timer.start();
    player.playFile(path);
    waitFor([] { return false; }, seconds * 1000);
    player.stop();
    std::cout << "painted " << painted << " frames in " << timer.elapsed() << " ms\n";
    return painted > 0 ? 0 : 1;
}

} // namespace

int main(int argc, char **argv)
{
    QApplication application(argc, argv);
    if (argc == 4 && QByteArray(argv[1]) == "--measure") {
        return measure(QString::fromLocal8Bit(argv[2]), QByteArray(argv[3]).toInt());
    }
    if (argc < 2) {
        std::cerr << "usage: ketupaview_qt_video_player_tests <fixture directory>\n";
        return 2;
    }
    const QDir fixtures(QString::fromLocal8Bit(argv[1]));
    bool ok = decoderDevicePolicy();
    ok &= canvasKeepsViewForFrames();
    ok &= canvasClickTogglesVideo();
    ok &= videoClickDefersWindowMove();
    ok &= doubleClickDoesNotPause();
    ok &= childControlClickDoesNotPause();
    ok &= canvasAwaitsFirstVideoFrame();
    ok &= transportState();
    ok &= decodesFile(fixtures.filePath(QStringLiteral("video_clip.mp4")), {320, 180});
    ok &= decodesFile(fixtures.filePath(QStringLiteral("video_clip_hevc_aac.mkv")), {160, 90});
    ok &= decodesFile(fixtures.filePath(QStringLiteral("video_clip_vp9_opus.webm")), {160, 90});
    // Qt's own FFmpeg builds (Windows, and the Linux SDK's that the Ubuntu
    // 24.04 system-library AppImage bundles) decode AV1 only in hardware. A
    // Linux package built with one sets the variable for its test runs.
#ifdef Q_OS_WIN
    const bool av1MayNeedHardware = true;
#else
    const bool av1MayNeedHardware =
        qEnvironmentVariableIntValue("KETUPAVIEW_TEST_AV1_MAY_NEED_HARDWARE") == 1;
#endif
    ok &= decodesFile(fixtures.filePath(QStringLiteral("video_clip_av1_opus.mp4")), {160, 90},
                      av1MayNeedHardware);
    // video_clip.mp4 remuxed with 90 degree display rotation metadata.
    ok &= decodesFile(fixtures.filePath(QStringLiteral("video_clip_rotated90.mp4")), {180, 320});
    ok &= decodesMemory(fixtures.filePath(QStringLiteral("video_clip.mp4")));
    ok &= spaceTogglesPause(fixtures.filePath(QStringLiteral("video_clip.mp4")));
    ok &= destroyingControllerDoesNotCallBack(fixtures.filePath(QStringLiteral("video_clip.mp4")));
    std::cout << (ok ? "ALL PASSED" : "FAILURES") << '\n';
    return ok ? 0 : 1;
}
