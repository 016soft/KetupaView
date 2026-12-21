#include "chrome_style_sheets.h"

#include "theme/application_theme.h"

#include <algorithm>

namespace ketupaview::ui {
namespace {

QString rgbaColor(const QColor &color)
{
    return QStringLiteral("rgba(%1, %2, %3, %4)")
        .arg(color.red())
        .arg(color.green())
        .arg(color.blue())
        .arg(color.alpha());
}

} // namespace

ChromeStyleSheets chromeStyleSheets(AppearanceMode appearanceMode, int chromeOpacityPercent)
{
    const ThemeColors colors = themeColors(appearanceMode);
    const QColor background = colors.surface;
    const int alpha = qRound(std::clamp(chromeOpacityPercent, 0, 100) * 255.0 / 100.0);
    const QString rgba = QStringLiteral("rgba(%1, %2, %3, %4)")
                             .arg(background.red())
                             .arg(background.green())
                             .arg(background.blue())
                             .arg(alpha);
    const QString foreground = colors.text.name();
    ChromeStyleSheets sheets;
    sheets.titleBar =
        QStringLiteral(
            "QWidget#ketupaviewTitleBar { background-color: %1; color: %2; }"
            "QWidget#ketupaviewTitleBar QToolButton { border: none; border-radius: 0px; "
            "padding: 0px; }")
            .arg(rgba, foreground);
#if defined(Q_OS_WIN)
    sheets.menuBar =
        QStringLiteral(
            "QMenuBar { background-color: %1; color: %2; }"
            "QMenuBar::item { background-color: transparent; color: %2; padding: 4px 8px; }"
            "QMenuBar::item:selected { background-color: %3; color: %2; }")
            .arg(rgba, foreground, rgbaColor(colors.hoverOverlay));
    sheets.menu = menuWidgetStyleSheet(appearanceMode);
#else
    const QString border = colors.border.name();
    const QString selection = colors.selection.name();
    const QString selectionText = colors.selectionText.name();
    sheets.menuBar =
        QStringLiteral(
            "QMenuBar { background-color: %1; color: %2; }"
            "QMenuBar::item { background-color: transparent; color: %2; padding: 4px 8px; }"
            "QMenuBar::item:selected { background-color: %3; color: %2; }"
            "QMenu { background-color: %1; color: %2; border: 1px solid %4; }"
            "QMenu::item { padding: 5px 24px 5px 24px; }"
            "QMenu::item:selected { background-color: %5; color: %6; }"
            "QMenu::separator { height: 1px; background-color: %4; margin: 4px 8px; }")
            .arg(rgba, foreground, rgbaColor(colors.hoverOverlay), border, selection,
                 selectionText);
#endif
    sheets.statusBar = QStringLiteral("QStatusBar { background-color: %1; color: %2; }")
                           .arg(rgba, foreground);
    return sheets;
}

WindowBorderStyle windowBorderStyle(const ViewerPreferences &preferences, bool focused,
                                    const QColor &windowColor)
{
    if (!preferences.showWindowBorder) {
        return {};
    }
    const int width = std::clamp(preferences.windowBorderWidth, 1, 30);
    const QColor configuredColor(preferences.windowBorderColor);
    QString borderColor;
    if (focused || preferences.showBorderWhenUnfocused) {
        borderColor = (configuredColor.isValid() ? configuredColor
                                                 : QColor(QStringLiteral("#00FFFF")))
                          .name();
    } else if (preferences.blendBorderIntoWindowWhenUnfocused) {
        borderColor = windowColor.name();
    } else {
        borderColor = QStringLiteral("transparent");
    }
    return {QStringLiteral("QWidget#ketupaviewCentralContainer { border: %1px solid %2; }")
                .arg(width)
                .arg(borderColor),
            width};
}

} // namespace ketupaview::ui
