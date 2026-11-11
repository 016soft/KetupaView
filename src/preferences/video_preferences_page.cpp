#include "video_preferences_page.h"

#include "wrapped_note.h"

#include "video/video_formats.h"

#include <QCheckBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QSpinBox>
#include <QVBoxLayout>

VideoPreferencesPage::VideoPreferencesPage(const ketupaview::ViewerPreferences &preferences,
                                           QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    enablePlayback_ = new QCheckBox(tr("Play video files"), this);
    enablePlayback_->setObjectName(QStringLiteral("enableVideoPlayback"));
    layout->addWidget(enablePlayback_);
    if (!ketupaview::ui::videoPlaybackAvailable()) {
        auto *unavailable = new QLabel(
            tr("This build of KetupaView was made without video support, so videos cannot be "
               "played."),
            this);
        makeWrappedNote(unavailable);
        layout->addWidget(unavailable);
    }
    layout->addWidget(createWrappedNote(
        tr("Videos play in the image view: zoom, fit, rotate, flip and panning work as for "
           "images. Press Space to pause or resume, unless Space is assigned to another "
           "action. The media controls show the position, volume and mute."),
        this));

    auto *mouseGroup = new QGroupBox(tr("Mouse"), this);
    auto *mouseLayout = new QVBoxLayout(mouseGroup);
    pauseOnClick_ = new QCheckBox(tr("Click the video to pause or resume"), mouseGroup);
    pauseOnClick_->setObjectName(QStringLiteral("pauseVideoOnClick"));
    mouseLayout->addWidget(pauseOnClick_);
    mouseLayout->addWidget(createWrappedNote(
        tr("Applies while the left mouse button is set to Pan or to no action. Dragging still "
           "moves the window or pans a zoomed video. When a double click has an action (full "
           "screen by default), a click pauses only after the double-click time has passed. "
           "Turn this off if clicks should never pause a video."),
        mouseGroup));
    layout->addWidget(mouseGroup);

    auto *memoryGroup = new QGroupBox(tr("Memory use"), this);
    auto *memoryForm = new QFormLayout(memoryGroup);
    memoryForm->setLabelAlignment(Qt::AlignLeft);
    unloadPlayer_ = new QCheckBox(tr("Close the video player when leaving videos"), memoryGroup);
    unloadPlayer_->setObjectName(QStringLiteral("unloadVideoPlayer"));
    memoryForm->addRow(unloadPlayer_);
    unloadDelaySeconds_ = new QSpinBox(memoryGroup);
    unloadDelaySeconds_->setObjectName(QStringLiteral("videoPlayerUnloadDelaySeconds"));
    unloadDelaySeconds_->setRange(0, ketupaview::MaximumVideoPlayerUnloadDelaySeconds);
    unloadDelaySeconds_->setSpecialValueText(tr("Immediately"));
    unloadDelaySeconds_->setSuffix(tr(" s"));
    memoryForm->addRow(tr("Close after"), unloadDelaySeconds_);
    memoryForm->addRow(createWrappedNote(
        tr("Frees the player's memory once no video has been shown for this long. Moving "
           "between videos, or back to one within this time, keeps the player open; after it "
           "closes, the next video takes a moment longer to start."),
        memoryGroup));
    layout->addWidget(memoryGroup);
    layout->addStretch(1);

    connect(enablePlayback_, &QCheckBox::toggled, this, &VideoPreferencesPage::updateState);
    connect(unloadPlayer_, &QCheckBox::toggled, this, &VideoPreferencesPage::updateState);
    setPreferences(preferences);
}

void VideoPreferencesPage::setPreferences(const ketupaview::ViewerPreferences &preferences)
{
    enablePlayback_->setChecked(preferences.enableVideoPlayback);
    pauseOnClick_->setChecked(preferences.pauseVideoOnClick);
    unloadPlayer_->setChecked(preferences.unloadVideoPlayerWhenIdle);
    unloadDelaySeconds_->setValue(preferences.videoPlayerUnloadDelaySeconds);
    updateState();
}

void VideoPreferencesPage::applyTo(ketupaview::ViewerPreferences &preferences) const
{
    preferences.enableVideoPlayback = enablePlayback_->isChecked();
    preferences.pauseVideoOnClick = pauseOnClick_->isChecked();
    preferences.unloadVideoPlayerWhenIdle = unloadPlayer_->isChecked();
    preferences.videoPlayerUnloadDelaySeconds = unloadDelaySeconds_->value();
}

void VideoPreferencesPage::updateState()
{
    const bool available = ketupaview::ui::videoPlaybackAvailable();
    enablePlayback_->setEnabled(available);
    const bool editable = available && enablePlayback_->isChecked();
    pauseOnClick_->setEnabled(editable);
    unloadPlayer_->setEnabled(editable);
    unloadDelaySeconds_->setEnabled(editable && unloadPlayer_->isChecked());
}
