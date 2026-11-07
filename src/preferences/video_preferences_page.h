#pragma once

#include <ketupaview/core/viewer_preferences.h>

#include <QString>
#include <QWidget>

class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;

// Preferences → Video: turns the embedded mpv player on or off, selects the
// mpv configuration folder it loads and whether KetupaView's media controls
// stay visible during playback.
class VideoPreferencesPage final : public QWidget {
    Q_OBJECT

public:
    // `defaultConfigDirectory` is used when no folder is chosen; empty falls
    // back to mpv's standard folder (only in tests without a settings file).
    VideoPreferencesPage(const ketupaview::ViewerPreferences &preferences,
                         QString defaultConfigDirectory, QWidget *parent = nullptr);

    void setPreferences(const ketupaview::ViewerPreferences &preferences);
    void applyTo(ketupaview::ViewerPreferences &preferences) const;

private:
    [[nodiscard]] QString effectiveDirectory() const;
    void browseForConfigDirectory();
    void openConfigDirectory();
    void updateState();

    QString defaultConfigDirectory_;
    QCheckBox *enablePlayback_ = nullptr;
    QCheckBox *hideMediaControls_ = nullptr;
    QLineEdit *configDirectory_ = nullptr;
    QPushButton *browse_ = nullptr;
    QPushButton *useStandardFolder_ = nullptr;
    QPushButton *openFolder_ = nullptr;
    QLabel *configStatus_ = nullptr;
};
