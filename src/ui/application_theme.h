#pragma once

#include <ketupaview/core/viewer_preferences.h>

#include <QColor>
#include <QPalette>
#include <QString>

namespace ketupaview::ui {

// Shared palette values keep standard controls and custom-painted UI in sync.
struct ThemeColors final {
    QColor surface;
    QColor text;
    QColor alternateSurface;
    QColor mutedText;
    QColor border;
    QColor hoverOverlay;
    QColor selection;
    QColor selectionText;
    QColor closeHover;
    QColor closePressed;

    [[nodiscard]] QPalette applicationPalette() const;
};

[[nodiscard]] ThemeColors themeColors(AppearanceMode mode);
[[nodiscard]] QString menuWidgetStyleSheet(AppearanceMode mode);
[[nodiscard]] QString contextMenuStyleSheet(AppearanceMode mode);

} // namespace ketupaview::ui
