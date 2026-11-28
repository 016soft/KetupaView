#pragma once

#include "../preferences/automatic_update_checks.h"
#include "../preferences/remembered_positions_controls.h"
#include "../thumbnails/thumbnail_cache_access.h"

#include <ketupaview/core/viewer_preferences.h>

#include <QString>

#include <optional>

class QWidget;

namespace ketupaview::i18n {
class ApplicationLanguageManager;
}

namespace ketupaview::ui {

// Modal dialog flows started from the main window. Each returns the user's
// decision; applying it stays with the caller. Dialogs are parented to
// `parent` so tests can find them by object name.

// "Delete this file?" (or the whole archive for an archive member). Defaults
// to No so an accidental Enter never deletes.
[[nodiscard]] bool confirmCurrentFileDeletion(QWidget *parent, const QString &targetPath,
                                              bool deletingArchive);

// Asks for an archive password and submits it to the archive password
// session. `retry` tells the user the previous password was wrong.
[[nodiscard]] bool promptForArchivePassword(QWidget *parent, const QString &archivePath,
                                            bool retry);

// Runs the Preferences dialog. On acceptance the chosen language is activated
// (when a manager is given) and, if it is unavailable, replaced by the
// effective one; nullopt when cancelled.
[[nodiscard]] std::optional<ViewerPreferences> editPreferences(
    QWidget *parent, const ViewerPreferences &current,
    ketupaview::i18n::ApplicationLanguageManager *languageManager,
    const QString &themeFile = {}, const QString &logFilePath = {},
    RememberedPositionsAccess rememberedPositions = {},
    AutomaticUpdateChecksAccess updateChecks = {}, ThumbnailCacheAccess thumbnailCache = {});

} // namespace ketupaview::ui
