// Tests for the video row of the media controls: it appears only in video
// mode, shows the player's reported state and sends the user's changes back.
// Set KETUPAVIEW_TEST_SCREENSHOT_DIR to also save a picture of the panel.
#include "media_controls/media_control_panel.h"
#include "media_controls/video_transport_bar.h"

#include <QApplication>
#include <QDir>
#include <QLabel>
#include <QSlider>
#include <QToolButton>

#include <iostream>

namespace {

bool check(bool condition, const char *description)
{
    std::cout << (condition ? "PASS: " : "FAIL: ") << description << '\n';
    return condition;
}

bool timeFormatting()
{
    bool ok = true;
    ok &= check(VideoTransportBar::formatTime(0, 8) == u"0:00", "zero");
    ok &= check(VideoTransportBar::formatTime(65.9, 120) == u"1:05", "minutes, seconds floor");
    ok &= check(VideoTransportBar::formatTime(65, 4000) == u"0:01:05",
                "hours shown for videos of an hour or more");
    ok &= check(VideoTransportBar::formatTime(3725, 3725) == u"1:02:05", "hours");
    ok &= check(VideoTransportBar::formatTime(-3, 10) == u"0:00", "negative clamps");
    return ok;
}

bool panelVideoMode()
{
    QWidget canvas;
    canvas.resize(900, 600);
    int pauseToggles = 0;
    int muteToggles = 0;
    int volume = -1;
    MediaControlPanel::Callbacks callbacks;
    callbacks.video.togglePause = [&pauseToggles] { ++pauseToggles; };
    callbacks.video.toggleMute = [&muteToggles] { ++muteToggles; };
    callbacks.video.setVolume = [&volume](int percent) { volume = percent; };
    auto *panel = new MediaControlPanel(&canvas, callbacks);
    canvas.show();
    panel->show();
    auto *bar = panel->findChild<VideoTransportBar *>();
    bool ok = check(bar != nullptr && !bar->isVisibleTo(panel), "video row hidden for images");
    const int imageHeight = panel->height();

    panel->setVideoMode(true);
    ok &= check(bar->isVisibleTo(panel), "video row shown in video mode");
    ok &= check(panel->height() > imageHeight, "panel grows for the video row");
    ok &= check(panel->geometry().bottom() < canvas.height(), "panel stays inside the canvas");

    ketupaview::ui::VideoPlaybackState state;
    state.positionSeconds = 5.4;
    state.durationSeconds = 83.0;
    state.volumePercent = 40;
    panel->updateVideoState(state);
    auto *elapsed = bar->findChild<QLabel *>(QStringLiteral("videoElapsedTime"));
    auto *duration = bar->findChild<QLabel *>(QStringLiteral("videoDuration"));
    auto *position = bar->findChild<QSlider *>(QStringLiteral("videoPositionSlider"));
    auto *volumeSlider = bar->findChild<QSlider *>(QStringLiteral("videoVolumeSlider"));
    ok &= check(elapsed->text() == u"0:05" && duration->text() == u"1:23",
                "elapsed time and length are shown");
    ok &= check(position->maximum() == 830 && position->value() == 54,
                "seek bar spans the video in tenths of a second");
    ok &= check(volumeSlider->value() == 40 && volume == -1,
                "the reported volume is shown without echoing it back");

    bar->findChild<QToolButton *>(QStringLiteral("videoPlayPauseButton"))->click();
    bar->findChild<QToolButton *>(QStringLiteral("videoMuteButton"))->click();
    volumeSlider->setValue(70);
    ok &= check(pauseToggles == 1 && muteToggles == 1 && volume == 70,
                "buttons and the volume slider call back");

    const QString screenshotDirectory = qEnvironmentVariable("KETUPAVIEW_TEST_SCREENSHOT_DIR");
    if (!screenshotDirectory.isEmpty()) {
        panel->grab().save(QDir(screenshotDirectory).filePath(QStringLiteral("video-panel.png")));
    }

    panel->setVideoMode(false);
    ok &= check(!bar->isVisibleTo(panel) && panel->height() == imageHeight,
                "image mode restores the panel");
    return ok;
}

} // namespace

int main(int argc, char **argv)
{
    QApplication application(argc, argv);
    bool ok = timeFormatting();
    ok &= panelVideoMode();
    return ok ? 0 : 1;
}
