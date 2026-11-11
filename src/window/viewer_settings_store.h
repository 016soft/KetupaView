#pragma once

#include <ketupaview/core/viewer_preferences.h>

#include <QByteArray>
#include <QSettings>
#include <QString>
#include <QVariantMap>

#include <memory>
#include <optional>

namespace ketupaview::ui {

// Persistence of the main window's settings file: preferences, window
// geometry, the last browsed directory and the location of per-collection
// page positions. An empty file path selects the per-user INI file; tests and
// portable runs pass an explicit file. Every write is synced immediately.
//
// Several KetupaView processes ("Open as new instance") share the file, and
// each window keeps the preferences it loaded. The store therefore remembers
// the values this window last loaded or saved and writes only preferences that
// changed since then, so it never reverts another window's newer changes.
class ViewerSettingsStore final {
public:
    struct StartupState final {
        ViewerPreferences preferences;
        QByteArray geometry;
        // Last directory when remembered and still present, else home.
        QString lastDirectory;
        // Directory holding remembered collection positions.
        QString positionStoreDirectory;
        // Per-installation random key the position file names derive from
        // (32 bytes); created and saved on first use.
        QByteArray positionStoreKey;
    };

    explicit ViewerSettingsStore(QString filePath = {});

    // Reads everything needed at startup and removes obsolete keys. The loaded
    // preferences become the baseline for later savePreferences() calls.
    [[nodiscard]] StartupState loadStartupState();
    // Writes the preferences that differ from the baseline (all of them when
    // nothing was loaded yet), then makes them the new baseline.
    void savePreferences(const ViewerPreferences &preferences);
    // Window close: geometry and last directory (cleared when not remembered).
    // Preferences are not written here; they are saved as they change.
    void saveOnClose(const QByteArray &geometry, const QString &lastDirectory,
                     bool rememberLastDirectory) const;

    // The settings file in use (the per-user INI file when none was given).
    [[nodiscard]] QString filePath() const;

private:
    [[nodiscard]] std::unique_ptr<QSettings> open() const;

    QString filePath_;
    std::optional<QVariantMap> savedPreferenceValues_;
};

} // namespace ketupaview::ui
