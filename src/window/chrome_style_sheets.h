#pragma once

#include <ketupaview/core/viewer_preferences.h>

#include <QColor>
#include <QString>

namespace ketupaview::ui {

// Style sheets for the custom window chrome (title bar, menu bar, status
// bars) and the optional colored window border. Only colors and the border
// width come from preferences; geometry stays with WindowChrome. On Windows
// menus get the shared menu style per QMenu, elsewhere the menu bar sheet
// styles its menus too.
struct ChromeStyleSheets final {
    QString titleBar;
    QString menuBar;
    QString statusBar;
    // Windows only: applied to every QMenu of the menu bar.
    QString menu;
};

[[nodiscard]] ChromeStyleSheets chromeStyleSheets(AppearanceMode appearanceMode,
                                                  int chromeOpacityPercent);

struct WindowBorderStyle final {
    // Empty and 0 when the border is disabled.
    QString styleSheet;
    int width = 0;
};

// Border for the central container: the configured color while focused (or
// always when shown unfocused), else the window color or transparent.
[[nodiscard]] WindowBorderStyle windowBorderStyle(const ViewerPreferences &preferences,
                                                  bool focused, const QColor &windowColor);

} // namespace ketupaview::ui
