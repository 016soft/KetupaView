// Video diagnostics without a display: mpv's messages reach the application
// log (rate limited, without the played file's path), libmpv errors are
// logged with mpv's text, and without OpenGL the player is never added to
// the window; the user gets an explanation that is also logged.
#include "video/mpv_diagnostics.h"
#include "video/mpv_library.h"
#include "video/mpv_video_widget.h"
#include "video/video_playback_controller.h"

#include <ketupaview/core/application_log.h>
#include <ketupaview/core/viewer_preferences.h>

#include <mpv/client.h>

#include <QApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QTemporaryDir>
#include <QThread>
#include <QWidget>

#include <iostream>

namespace {

bool check(bool condition, const std::string &description)
{
    std::cout << (condition ? "PASS: " : "FAIL: ") << description << std::endl;
    return condition;
}

mpv_event_log_message logMessage(const char *prefix, const char *level, mpv_log_level numeric,
                                 const char *text)
{
    mpv_event_log_message message{};
    message.prefix = prefix;
    message.level = level;
    message.text = text;
    message.log_level = numeric;
    return message;
}

} // namespace

int main(int argc, char **argv)
{
    // Simulates a system without OpenGL; read when the probe first runs.
    qputenv("KETUPAVIEW_TEST_DISABLE_OPENGL", "1");
    QApplication application(argc, argv);
    QTemporaryDir directory;
    const QString logFile = directory.filePath(QStringLiteral("KetupaView.log"));
    ketupaview::ApplicationLog::install(
        ketupaview::ApplicationLog::optionsFor(logFile, ketupaview::LoggingSettings{}));
    const auto logText = [&logFile] {
        QFile file(logFile);
        return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
    };
    bool ok = true;

    ketupaview::ui::MpvLogForwarder forwarder;
    for (int index = 0; index < 100; ++index) {
        forwarder.forward(logMessage("ffmpeg", "warn", MPV_LOG_LEVEL_WARN, "repeated frame warning\n"));
    }
    ok &= check(logText().count(QStringLiteral("ketupaview.mpv: [ffmpeg] warn: repeated frame warning")) ==
                    ketupaview::ui::MpvLogForwarder::MaximumPerSecond,
                "a flood of mpv messages is limited per second");
    QThread::msleep(1100);
    forwarder.forward(logMessage("cplayer", "info", MPV_LOG_LEVEL_INFO,
                                 "Playing: /home/someone/private/holiday.mp4"));
    forwarder.forward(logMessage("vd", "v", MPV_LOG_LEVEL_V, "verbose detail"));
    forwarder.forward(logMessage("vo", "error", MPV_LOG_LEVEL_ERROR, "render failure"));
    const QString text = logText();
    ok &= check(text.contains(QStringLiteral("60 further mpv messages were not logged")),
                "the number of dropped mpv messages is reported");
    ok &= check(text.contains(QStringLiteral("[cplayer] info: Playing: (path not logged)")) &&
                    !text.contains(QStringLiteral("holiday")),
                "mpv's \"Playing:\" line is logged without the file path");
    ok &= check(!text.contains(QStringLiteral("verbose detail")) &&
                    text.contains(QStringLiteral("critical [")) &&
                    text.contains(QStringLiteral("[vo] error: render failure")),
                "mpv levels map to log levels (verbose hidden at Info, errors critical)");
    ok &= check(QString::fromLatin1(ketupaview::ui::mpvLogRequestLevel()) == u"info",
                "mpv is asked for info messages at the Info log level");
    const QString media =
        ketupaview::ui::describeMediaForLog(QStringLiteral("/home/someone/Secret Clip.MKV"), 2048);
    ok &= check(media.startsWith(QStringLiteral("mkv, ")) && !media.contains(u"Secret"),
                "media is described by type and size only (" + media.toStdString() + ")");

    QWidget window;
    auto *canvas = new QWidget(&window);
    QString lastError;
    ketupaview::ui::VideoPlaybackController::Callbacks callbacks;
    callbacks.reportError = [&lastError](const QString &message) { lastError = message; };
    ketupaview::ui::VideoPlaybackController controller(
        canvas, directory.filePath(QStringLiteral("KetupaView.ini")), std::move(callbacks));
    controller.applyPreferences(ketupaview::ViewerPreferences::defaults());
    ketupaview::ImageReference video;
    video.containerPath = "clip.mp4";
    const bool played = controller.play(video, {});
    ok &= check(!played && !controller.isPlaying() &&
                    canvas->findChild<ketupaview::ui::MpvVideoWidget *>() == nullptr,
                "without OpenGL no video widget joins the window");
    const QString afterPlay = logText();
    if (ketupaview::ui::mpvLibraryLoaded()) {
        ok &= check(lastError.contains(QStringLiteral("OpenGL")) &&
                        afterPlay.contains(QStringLiteral("OpenGL is not usable, video playback is disabled")),
                    "the missing OpenGL is explained to the user and logged");
        ketupaview::ui::logMpvResult("test operation", MPV_ERROR_LOADING_FAILED);
        ok &= check(logText().contains(QStringLiteral("test operation failed: loading failed (-13)")),
                    "failed libmpv calls are logged with mpv's error text");
    } else {
        ok &= check(lastError.contains(QStringLiteral("KetupaView.log")) &&
                        afterPlay.contains(QStringLiteral("libmpv could not be loaded")),
                    "a missing libmpv is explained, pointing to the log");
    }
    ok &= check(afterPlay.contains(QStringLiteral("Video error shown to the user:")),
                "the message shown to the user is logged");
    return ok ? 0 : 1;
}
