#pragma once

#include "viewer_theme.h"

#include <QString>

// theme.ini: user-defined themes, kept beside the KetupaView settings file.
// Each [section] is one theme. A section named after a built-in theme adjusts
// that theme; any other name adds a theme, starting from `base` (default: the
// default theme). Keys are grouped by what they style (controls.*,
// notification.*, information.*, counter.*). Unknown keys and invalid values
// are reported and ignored, so a typo never breaks the window.

namespace ketupaview::ui::themes {

[[nodiscard]] QString themeFilePath(const QString &settingsFilePath);

// Built-in themes with the file's changes applied; a missing file only
// yields the built-ins.
[[nodiscard]] ThemeCatalog loadThemes(const QString &filePath);
[[nodiscard]] ThemeCatalog parseThemes(const QString &text);

// A commented starting file that lists every key with the default theme's
// value. Nothing in it is active until a section is uncommented.
[[nodiscard]] QString themeFileTemplate();
// Writes the template when the file does not exist yet; false on failure.
[[nodiscard]] bool ensureThemeFile(const QString &filePath);

} // namespace ketupaview::ui::themes
