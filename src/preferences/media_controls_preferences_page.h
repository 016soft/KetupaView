#pragma once

#include <ketupaview/core/viewer_preferences.h>

#include <QWidget>

class QCheckBox;
class QSpinBox;

// Preferences → Media Controls: whether the floating controls show, when they
// hide and their opacity, plus the notification options. Their look is the
// overlay theme on the View page.
class MediaControlsPreferencesPage final : public QWidget {
    Q_OBJECT

public:
    explicit MediaControlsPreferencesPage(const ketupaview::ViewerPreferences &preferences,
                                          QWidget *parent = nullptr);

    void setPreferences(const ketupaview::ViewerPreferences &preferences);
    void applyTo(ketupaview::ViewerPreferences &preferences) const;

private:
    void updateEnabledState();

    QCheckBox *showNavigationControls_ = nullptr;
    QSpinBox *hideDelaySeconds_ = nullptr;
    QSpinBox *opacityPercent_ = nullptr;
    QCheckBox *enableNotifications_ = nullptr;
    QSpinBox *notificationOpacityPercent_ = nullptr;
};
