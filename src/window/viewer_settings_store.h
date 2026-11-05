#pragma once

#include <ketupaview/core/viewer_preferences.h>

#include <QByteArray>
#include <QSettings>
#include <QString>

#include <memory>

namespace ketupaview::ui {

// Persistence of the main window's settings file: preferences, window
// geometry, the last browsed directory and the location of per-collection
// page positions. An empty file path selects the per-user INI file; tests and
// portable runs pass an explicit file. Every write is synced immediately.
class ViewerSettingsStore final {
public:
    struct StartupState final {
        ViewerPreferences preferences;
        QByteArray geometry;
        // Last directory when remembered and still present, else home.
        QString lastDirectory;
        // Directory holding remembered collection positions.
        QString positionStoreDirectory;
    };

    explicit ViewerSettingsStore(QString filePath = {});

    // Reads everything needed at startup and removes obsolete keys.
    [[nodiscard]] StartupState loadStartupState() const;
    void savePreferences(const ViewerPreferences &preferences) const;
    // Window close: geometry, last directory (cleared when not remembered)
    // and preferences.
    void saveOnClose(const QByteArray &geometry, const QString &lastDirectory,
                     const ViewerPreferences &preferences) const;

private:
    [[nodiscard]] std::unique_ptr<QSettings> open() const;

    QString filePath_;
};

} // namespace ketupaview::ui
