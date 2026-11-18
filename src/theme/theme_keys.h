#pragma once

#include "viewer_theme.h"

#include <QString>

#include <functional>
#include <vector>

namespace ketupaview::ui::themes {

// The schema of theme.ini: every key a theme section may set, how its value
// is read into a ViewerTheme and how it is written. The parser
// (theme_file.cpp) and the template written for new files both use this one
// table, so a key cannot be readable but undocumented.
struct ThemeKey final {
    QString name;
    // Comment line written above the key in the template; empty continues a group.
    const char *group;
    // Applies the value; false when it is invalid.
    std::function<bool(ViewerTheme &, const QString &)> apply;
    std::function<QString(const ViewerTheme &)> format;
};

[[nodiscard]] const std::vector<ThemeKey> &themeKeys();
[[nodiscard]] const ThemeKey *findKey(const QString &name);

} // namespace ketupaview::ui::themes
