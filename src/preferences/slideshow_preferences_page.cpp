#include "slideshow_preferences_page.h"

#include "wrapped_note.h"

#include <QCheckBox>
#include <QGroupBox>
#include <QLabel>
#include <QVBoxLayout>

SlideshowPreferencesPage::SlideshowPreferencesPage(
    const ketupaview::ViewerPreferences &preferences, QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    repeat_ = new QCheckBox(tr("Repeat slideshow at the end"), this);
    repeat_->setObjectName(QStringLiteral("slideshowRepeat"));
    random_ = new QCheckBox(tr("Choose images in random order"), this);
    random_->setObjectName(QStringLiteral("slideshowRandom"));
    layout->addWidget(repeat_);
    layout->addWidget(random_);

    auto *intervalGroup = new QGroupBox(tr("Additional menu intervals"), this);
    auto *intervalLayout = new QVBoxLayout(intervalGroup);
    auto *help = new QLabel(
        tr("Select which longer intervals to show in the Slideshow menu. "
           "No additional intervals are enabled by default."), intervalGroup);
    makeWrappedNote(help);
    intervalLayout->addWidget(help);
    for (const int seconds : ketupaview::AdditionalSlideshowIntervalsSeconds) {
        auto *checkBox = new QCheckBox(tr("%1 seconds").arg(seconds), intervalGroup);
        checkBox->setObjectName(QStringLiteral("slideshowInterval_%1").arg(seconds));
        intervalLayout->addWidget(checkBox);
        intervalEditors_.emplace_back(seconds, checkBox);
    }
    layout->addWidget(intervalGroup);
    layout->addStretch(1);
    setPreferences(preferences);
}

void SlideshowPreferencesPage::setPreferences(
    const ketupaview::ViewerPreferences &preferences)
{
    repeat_->setChecked(preferences.slideshowRepeat);
    random_->setChecked(preferences.slideshowRandom);
    for (const auto &[seconds, editor] : intervalEditors_) {
        editor->setChecked(preferences.slideshowAdditionalIntervalsSeconds.contains(seconds));
    }
}

void SlideshowPreferencesPage::applyTo(ketupaview::ViewerPreferences &preferences) const
{
    preferences.slideshowRepeat = repeat_->isChecked();
    preferences.slideshowRandom = random_->isChecked();
    preferences.slideshowAdditionalIntervalsSeconds.clear();
    for (const auto &[seconds, editor] : intervalEditors_) {
        if (editor->isChecked()) {
            preferences.slideshowAdditionalIntervalsSeconds.push_back(seconds);
        }
    }
}
