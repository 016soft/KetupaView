// End-to-end check of the embedded mpv player on a real display. It needs
// OpenGL, so it reports "skipped" (exit code 77) on the offscreen platform
// or without a usable OpenGL context:
//
//   ketupaview_video_playback_check <video-file> [<zip> <member>]
//
// It plays the file through VideoPlaybackController with a temporary mpv
// configuration folder, then verifies through mpv's own properties that
// playback advances, input.conf was filtered, a free key reached mpv and a
// KetupaView-reserved key did not. With a ZIP it also plays a member from
// memory. Audio goes to mpv's null output. The application log must record
// the player's lifecycle, its first frame, and why a damaged file failed.
#include "video/mpv_video_widget.h"
#include "video/video_playback_controller.h"

#include <ketupaview/archive/archive_backend.h>
#include <ketupaview/core/application_log.h>
#include <ketupaview/core/viewer_preferences.h>

#include <QAction>
#include <QApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QKeyEvent>
#include <QOpenGLContext>
#include <QTemporaryDir>
#include <QThread>
#include <QVBoxLayout>
#include <QWidget>
#include <QWindow>

#include <cmath>
#include <functional>
#include <string>
#include <iostream>

namespace {

using ketupaview::ui::MpvVideoWidget;

bool check(bool condition, const std::string &description)
{
    std::cout << (condition ? "PASS: " : "FAIL: ") << description << std::endl;
    return condition;
}

bool waitFor(const std::function<bool()> &condition, int timeoutMs)
{
    QElapsedTimer timer;
    timer.start();
    while (!condition()) {
        if (timer.elapsed() > timeoutMs) {
            return false;
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(10);
    }
    return true;
}

void pressKey(QWidget *window, Qt::Key key, const QString &text)
{
    QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier, text);
    QCoreApplication::sendEvent(window, &press);
}

double timePosition(MpvVideoWidget *widget)
{
    return widget->propertyString("time-pos").toDouble();
}

} // namespace

int main(int argc, char **argv)
{
    QApplication application(argc, argv);
    constexpr int Skipped = 77;
    const QString platform = QGuiApplication::platformName();
    QOpenGLContext probe;
    if (platform == u"offscreen" || platform == u"minimal" || !probe.create()) {
        std::cout << "SKIP: no OpenGL display (platform " << platform.toStdString() << ")\n";
        return Skipped;
    }
    if (argc < 2) {
        std::cerr << "usage: ketupaview_video_playback_check <video> [<zip> <member>]\n";
        return 2;
    }
    QTemporaryDir logDirectory;
    const QString logFile = logDirectory.filePath(QStringLiteral("KetupaView.log"));
    ketupaview::ApplicationLog::install(
        ketupaview::ApplicationLog::optionsFor(logFile, ketupaview::LoggingSettings{}));
    const auto logText = [&logFile] {
        QFile file(logFile);
        return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
    };
    QTemporaryDir config;
    {
        QFile mpvConf(config.filePath(QStringLiteral("mpv.conf")));
        (void)mpvConf.open(QIODevice::WriteOnly);
        mpvConf.write("ao=null\nkeep-open=yes\n");
        QFile inputConf(config.filePath(QStringLiteral("input.conf")));
        (void)inputConf.open(QIODevice::WriteOnly);
        inputConf.write("r cycle-values video-rotate 0 90 180 270\nm cycle mute\n");
    }

    QWidget window;
    window.resize(640, 400);
    auto *layout = new QVBoxLayout(&window);
    layout->setContentsMargins(0, 0, 0, 0);
    auto *canvas = new QWidget(&window);
    layout->addWidget(canvas);
    // Stands in for KetupaView's "Rotate clockwise" shortcut.
    auto *rotate = new QAction(&window);
    rotate->setShortcut(QKeySequence(Qt::Key_R));
    window.addAction(rotate);
    window.show();

    QString lastError;
    ketupaview::ui::VideoPlaybackState lastState;
    bool playing = false;
    ketupaview::ui::VideoPlaybackController::Callbacks callbacks;
    callbacks.reportError = [&lastError](const QString &message) { lastError = message; };
    callbacks.playingChanged = [&playing](bool value) { playing = value; };
    callbacks.playbackStateChanged =
        [&lastState](const ketupaview::ui::VideoPlaybackState &state) { lastState = state; };
    QTemporaryDir settings;
    const QString settingsFile = settings.filePath(QStringLiteral("KetupaView.ini"));
    ketupaview::ui::VideoPlaybackController controller(canvas, settingsFile,
                                                       std::move(callbacks));
    auto preferences = ketupaview::ViewerPreferences::defaults();
    preferences.mpvConfigDirectory = config.path();
    controller.applyPreferences(preferences);

    ketupaview::ImageReference file;
    file.containerPath = QByteArray(argv[1]).toStdString();
    bool ok = check(controller.play(file, {}), "play() accepts the file");
    auto *widget = canvas->findChild<MpvVideoWidget *>();
    ok &= check(widget != nullptr && widget->isVisible(), "video view is shown in the canvas");
    ok &= check(widget != nullptr &&
                    widget->updateBehavior() == QOpenGLWidget::PartialUpdate,
                "libmpv widget preserves its framebuffer instead of invalidating it");
    if (widget == nullptr) {
        return 1;
    }
    const bool advanced = waitFor([&] { return timePosition(widget) > 0.5; }, 15000);
    const bool wasExposed =
        window.windowHandle() != nullptr && window.windowHandle()->isExposed();
    ok &= check(advanced, "playback advances (time-pos " +
                              widget->propertyString("time-pos").toStdString() + ")");
    controller.setBackgroundColor(QColor(0x12, 0x34, 0x56));
    // mpv 0.37 (Ubuntu 24.04) uses "background"; mpv >= 0.38 renamed
    // it to "background-color". Both must honor the canvas color.
    QString reportedBackground = widget->propertyString("background-color");
    if (reportedBackground.isEmpty()) {
        reportedBackground = widget->propertyString("background");
    }
    ok &= check(reportedBackground.contains(u"123456", Qt::CaseInsensitive),
                "canvas background follows the system libmpv version (" +
                    reportedBackground.toStdString() + ")");
    ok &= check(widget->propertyString("vo-configured") == u"yes",
                "video output is configured (vo-configured)");
    QFile filtered(widget->propertyString("input-conf"));
    ok &= check(filtered.open(QIODevice::ReadOnly) &&
                    filtered.readAll().contains("# [KetupaView shortcut] r cycle-values"),
                "mpv loaded the filtered input.conf");
    ok &= check(widget->filteredInputKeys() == QStringList{QStringLiteral("r")},
                "only the reserved r binding was filtered");

    ok &= check(playing, "playingChanged(true) reported");
    ok &= check(waitFor([&] { return lastState.durationSeconds > 1.0; }, 3000),
                "transport state reports the duration (" +
                    std::to_string(lastState.durationSeconds) + " s)");
    ok &= check(!widget->videoSize().isEmpty(), "video size is reported");

    // KetupaView view commands act on the video.
    ok &= check(controller.handleViewCommand(ketupaview::ViewerCommand::RotateClockwise),
                "rotate is handled while a video plays");
    ok &= check(waitFor([&] { return widget->propertyString("video-rotate") == u"90"; }, 2000),
                "rotate clockwise sets video-rotate=90");
    (void)controller.handleViewCommand(ketupaview::ViewerCommand::RotateCounterClockwise);
    ok &= check(waitFor([&] { return widget->propertyString("video-rotate") == u"0"; }, 2000),
                "rotate counter-clockwise returns to 0");
    (void)controller.handleViewCommand(ketupaview::ViewerCommand::ZoomIn);
    ok &= check(waitFor([&] { return widget->propertyString("video-zoom").toDouble() > 0.2; },
                        2000),
                "zoom in raises video-zoom");
    (void)controller.handleViewCommand(ketupaview::ViewerCommand::FitToWindow);
    ok &= check(waitFor([&] { return widget->propertyString("video-zoom").toDouble() == 0.0; },
                        2000),
                "fit to window resets video-zoom");
    (void)controller.handleViewCommand(ketupaview::ViewerCommand::FlipHorizontal);
    const bool flipped =
        waitFor([&] { return widget->propertyString("vf").contains(u"hflip"); }, 2000);
    ok &= check(flipped, "flip horizontally adds the hflip filter (" +
                             widget->propertyString("vf").toStdString() + ")");
    ok &= check(!controller.handleViewCommand(ketupaview::ViewerCommand::NextPage),
                "navigation commands stay with KetupaView");

    // Transport controls.
    controller.setVolume(35);
    ok &= check(waitFor([&] { return lastState.volumePercent == 35; }, 2000),
                "setVolume reaches mpv");
    controller.togglePause();
    ok &= check(waitFor([&] { return lastState.paused; }, 2000), "togglePause pauses");
    controller.seek(5.0, true);
    const bool sought =
        waitFor([&] { return std::abs(lastState.positionSeconds - 5.0) < 0.2; }, 3000);
    ok &= check(sought, "seek moves to 5 s (" + std::to_string(lastState.positionSeconds) + ")");
    controller.togglePause();

    pressKey(&window, Qt::Key_M, QStringLiteral("m"));
    ok &= check(waitFor([&] { return widget->propertyString("mute") == u"yes"; }, 3000),
                "free key m reached mpv (mute=yes)");
    pressKey(&window, Qt::Key_R, QStringLiteral("r"));
    waitFor([] { return false; }, 500);
    ok &= check(widget->propertyString("video-rotate") == u"0",
                "reserved key r did not reach mpv (video-rotate=0)");

    if (argc >= 4) {
        const QString zipPath = QString::fromLocal8Bit(argv[2]);
        const QString member = QString::fromLocal8Bit(argv[3]);
        const auto read = ketupaview::archive::readImageEntry(zipPath, member, 0);
        ok &= check(read.error.isEmpty() && !read.bytes.isEmpty(), "archive member read");
        ketupaview::ImageReference entry;
        entry.containerPath = zipPath.toStdString();
        entry.entryPath = member.toStdString();
        ok &= check(controller.play(entry, read.bytes), "play() accepts the archive member");
        const bool memoryPlayback = waitFor([&] {
            return widget->propertyString("path").startsWith(u"ketupa-memory://") &&
                   timePosition(widget) > 0.5;
        }, 15000);
        ok &= check(memoryPlayback, "archive member plays from memory (" +
                                        widget->propertyString("path").toStdString() + ")");
        ok &= check(widget->propertyString("seekable") == u"yes",
                    "the in-memory stream is seekable");
    }

    controller.stop();
    ok &= check(!widget->isVisible(), "stop() hides the video view");
    ok &= check(!playing, "playingChanged(false) reported");

    // A chosen decoder thread count restarts the player and wins over mpv.conf.
    {
        QFile mpvConf(config.filePath(QStringLiteral("mpv.conf")));
        (void)mpvConf.open(QIODevice::Append);
        mpvConf.write("vd-lavc-threads=7\n");
    }
    preferences.videoDecoderThreads = 2;
    controller.applyPreferences(preferences);
    ok &= check(controller.play(file, {}), "play() after changing decoder threads");
    auto *threadedWidget = canvas->findChild<MpvVideoWidget *>();
    ok &= check(threadedWidget != nullptr &&
                    waitFor([&] { return threadedWidget->propertyString("vd-lavc-threads") == u"2"; },
                            3000),
                "the decoder thread preference overrides mpv.conf (" +
                    (threadedWidget != nullptr
                         ? threadedWidget->propertyString("vd-lavc-threads").toStdString()
                         : std::string("no player")) +
                    ")");

    // Closing the idle player: kept while moving back to a video within the
    // delay, closed once the delay passes without one.
    preferences.unloadVideoPlayerWhenIdle = true;
    preferences.videoPlayerUnloadDelaySeconds = 1;
    controller.applyPreferences(preferences);
    controller.stop();
    ok &= check(controller.hasPlayer(), "the player stays open right after leaving a video");
    QElapsedTimer pause;
    pause.start();
    while (pause.elapsed() < 400) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    }
    ok &= check(controller.play(file, {}) &&
                    canvas->findChild<MpvVideoWidget *>() == threadedWidget,
                "returning to a video within the delay reuses the same player");
    controller.stop();
    ok &= check(waitFor([&] { return !controller.hasPlayer(); }, 4000) &&
                    canvas->findChild<MpvVideoWidget *>() == nullptr,
                "the idle player is closed after the delay");
    ok &= check(controller.play(file, {}) && controller.hasPlayer() &&
                    waitFor([&] {
                        auto *reopened = canvas->findChild<MpvVideoWidget *>();
                        return reopened != nullptr && timePosition(reopened) > 0.2;
                    }, 15000),
                "a closed player reopens for the next video");
    controller.stop();
    preferences.unloadVideoPlayerWhenIdle = false;
    preferences.videoDecoderThreads = 0;
    controller.applyPreferences(preferences);

    // Without a chosen folder, KetupaView's own folder is created and filled.
    preferences.mpvConfigDirectory.clear();
    controller.applyPreferences(preferences);
    const QString ownFolder = settings.filePath(QStringLiteral("mpv"));
    ok &= check(QFile::exists(ownFolder + QStringLiteral("/mpv.conf")) &&
                    QFile::exists(ownFolder + QStringLiteral("/input.conf")),
                "default mpv folder is created next to the settings file");
    ok &= check(lastError.isEmpty(), "no playback error reported (" + lastError.toStdString() + ")");

    // The log shows each step of a working playback and of player shutdown.
    const QString log = logText();
    for (const char *expected :
         {"ketupaview.video: Loaded libmpv", "ketupaview.video: OpenGL is usable for video",
          "ketupaview.video: mpv initialized: mpv", "ketupaview.video: mpv render context created",
          "ketupaview.video: mpv: file loaded", "ketupaview.video: mpv player terminated in",
          "ketupaview.mpv: [cplayer] info:"}) {
        ok &= check(log.contains(QLatin1StringView(expected)),
                    std::string("the log records \"") + expected + "\"");
    }
    // Frames are painted only into a window the system presents; a Windows
    // service/SSH session decodes and renders off-screen but never paints.
    if (wasExposed) {
        ok &= check(log.contains(QStringLiteral("ketupaview.video: First video frame rendered: ok")),
                    "the log records the first video frame drawn in the window");
    } else {
        std::cout << "SKIP: first-frame log check (the window was never exposed)" << std::endl;
    }
    ok &= check(!log.contains(QString::fromLocal8Bit(argv[1])),
                "the log does not contain the video's path");

    // A damaged file: the user sees an explanation and the log has mpv's reason.
    QFile damaged(config.filePath(QStringLiteral("damaged.mp4")));
    (void)damaged.open(QIODevice::WriteOnly);
    damaged.write(QByteArray(4096, '\x5a'));
    damaged.close();
    ketupaview::ImageReference broken;
    broken.containerPath = damaged.fileName().toStdString();
    (void)controller.play(broken, {});
    ok &= check(waitFor([&] { return !lastError.isEmpty(); }, 10000),
                "a damaged video reports an error (" + lastError.toStdString() + ")");
    const QString failureLog = logText();
    ok &= check(failureLog.contains(QStringLiteral("ketupaview.video: mpv could not play the file:")) &&
                    failureLog.contains(QStringLiteral("Video error shown to the user:")),
                "the log records mpv's playback error and the message shown");
    controller.stop();
    return ok ? 0 : 1;
}
