#include "media_controls_preferences_page.h"

#include <QCheckBox>
#include <QFormLayout>
#include <QSpinBox>

MediaControlsPreferencesPage::MediaControlsPreferencesPage(
    const ketupaview::ViewerPreferences &preferences, QWidget *parent)
    : QWidget(parent)
{
    auto *form = new QFormLayout(this);
    form->setLabelAlignment(Qt::AlignLeft);

    showNavigationControls_ = new QCheckBox(tr("Show navigation controls"), this);
    showNavigationControls_->setObjectName(QStringLiteral("showNavigationControls"));
    showNavigationControls_->setToolTip(
        tr("Show or hide the shared navigation panel and image sequence slider."));

    hideDelaySeconds_ = new QSpinBox(this);
    hideDelaySeconds_->setObjectName(QStringLiteral("navigationControlHideDelaySeconds"));
    hideDelaySeconds_->setRange(0, ketupaview::MaximumNavigationControlHideDelaySeconds);
    hideDelaySeconds_->setSpecialValueText(tr("Immediately"));
    hideDelaySeconds_->setSuffix(tr(" s"));
    hideDelaySeconds_->setToolTip(
        tr("How long the pointer must remain outside both controls before they hide when unlocked."));

    opacityPercent_ = new QSpinBox(this);
    opacityPercent_->setObjectName(QStringLiteral("mediaControlOpacityPercent"));
    opacityPercent_->setRange(0, 100);
    opacityPercent_->setSuffix(tr("%"));
    opacityPercent_->setToolTip(
        tr("Opacity shared by the navigation controls and image sequence slider."));

    enableNotifications_ = new QCheckBox(tr("Enable notifications"), this);
    enableNotifications_->setObjectName(QStringLiteral("enableNotifications"));
    notificationOpacityPercent_ = new QSpinBox(this);
    notificationOpacityPercent_->setObjectName(QStringLiteral("notificationOpacityPercent"));
    notificationOpacityPercent_->setRange(0, 100);
    notificationOpacityPercent_->setSuffix(tr("%"));
    notificationOpacityPercent_->setToolTip(
        tr("Sets the notification background opacity; the text remains fully opaque."));

    form->addRow(showNavigationControls_);
    form->addRow(tr("Delay before hiding both controls if unlocked"), hideDelaySeconds_);
    form->addRow(tr("Media control opacity"), opacityPercent_);
    form->addRow(enableNotifications_);
    form->addRow(tr("Notification opacity"), notificationOpacityPercent_);

    connect(showNavigationControls_, &QCheckBox::toggled, this,
            &MediaControlsPreferencesPage::updateEnabledState);
    connect(enableNotifications_, &QCheckBox::toggled, this,
            &MediaControlsPreferencesPage::updateEnabledState);
    setPreferences(preferences);
}

void MediaControlsPreferencesPage::setPreferences(const ketupaview::ViewerPreferences &preferences)
{
    showNavigationControls_->setChecked(preferences.showNavigationControls);
    hideDelaySeconds_->setValue(preferences.navigationControlHideDelaySeconds);
    opacityPercent_->setValue(preferences.mediaControlOpacityPercent);
    enableNotifications_->setChecked(preferences.enableNotifications);
    notificationOpacityPercent_->setValue(preferences.notificationOpacityPercent);
    updateEnabledState();
}

void MediaControlsPreferencesPage::applyTo(ketupaview::ViewerPreferences &preferences) const
{
    preferences.showNavigationControls = showNavigationControls_->isChecked();
    preferences.navigationControlHideDelaySeconds = hideDelaySeconds_->value();
    preferences.mediaControlOpacityPercent = opacityPercent_->value();
    preferences.enableNotifications = enableNotifications_->isChecked();
    preferences.notificationOpacityPercent = notificationOpacityPercent_->value();
}

void MediaControlsPreferencesPage::updateEnabledState()
{
    const bool shown = showNavigationControls_->isChecked();
    hideDelaySeconds_->setEnabled(shown);
    opacityPercent_->setEnabled(shown);
    notificationOpacityPercent_->setEnabled(enableNotifications_->isChecked());
}
