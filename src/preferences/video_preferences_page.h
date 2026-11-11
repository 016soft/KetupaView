#pragma once

#include <ketupaview/core/viewer_preferences.h>

#include <QWidget>

class QCheckBox;
class QSpinBox;

// Preferences → Video: turns video playback on or off, sets whether a click
// pauses a video, and the player's memory option (closing the player when
// leaving videos).
class VideoPreferencesPage final : public QWidget {
    Q_OBJECT

public:
    explicit VideoPreferencesPage(const ketupaview::ViewerPreferences &preferences,
                                  QWidget *parent = nullptr);

    void setPreferences(const ketupaview::ViewerPreferences &preferences);
    void applyTo(ketupaview::ViewerPreferences &preferences) const;

private:
    void updateState();

    QCheckBox *enablePlayback_ = nullptr;
    QCheckBox *pauseOnClick_ = nullptr;
    QCheckBox *unloadPlayer_ = nullptr;
    QSpinBox *unloadDelaySeconds_ = nullptr;
};
