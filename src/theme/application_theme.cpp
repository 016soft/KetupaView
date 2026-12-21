#include "application_theme.h"

#include <QApplication>
#include <QGuiApplication>
#include <QStyle>
#include <QStyleHints>

namespace ketupaview::ui {

// Resolve both widget palette roles and explicit colors from the same mode.
QPalette ThemeColors::applicationPalette() const
{
    QPalette result;
    for (const QPalette::ColorGroup group : {QPalette::Active, QPalette::Inactive}) {
        result.setColor(group, QPalette::Window, surface);
        result.setColor(group, QPalette::WindowText, text);
        result.setColor(group, QPalette::Base, surface);
        result.setColor(group, QPalette::AlternateBase, alternateSurface);
        result.setColor(group, QPalette::ToolTipBase, alternateSurface);
        result.setColor(group, QPalette::ToolTipText, text);
        result.setColor(group, QPalette::Text, text);
        result.setColor(group, QPalette::Button, surface);
        result.setColor(group, QPalette::ButtonText, text);
        result.setColor(group, QPalette::BrightText, closeHover);
        result.setColor(group, QPalette::Light, alternateSurface.lighter(115));
        result.setColor(group, QPalette::Midlight, hoverOverlay);
        result.setColor(group, QPalette::Dark, border.darker(115));
        result.setColor(group, QPalette::Mid, border);
        result.setColor(group, QPalette::Shadow, border.darker(140));
        result.setColor(group, QPalette::Highlight, selection);
        result.setColor(group, QPalette::HighlightedText, selectionText);
        result.setColor(group, QPalette::Link, selection);
        result.setColor(group, QPalette::LinkVisited, selection);
        result.setColor(group, QPalette::PlaceholderText, mutedText);
    }
    result.setColor(QPalette::Disabled, QPalette::Window, surface);
    result.setColor(QPalette::Disabled, QPalette::WindowText, mutedText);
    result.setColor(QPalette::Disabled, QPalette::Base, surface);
    result.setColor(QPalette::Disabled, QPalette::AlternateBase, alternateSurface);
    result.setColor(QPalette::Disabled, QPalette::ToolTipBase, alternateSurface);
    result.setColor(QPalette::Disabled, QPalette::ToolTipText, mutedText);
    result.setColor(QPalette::Disabled, QPalette::Text, mutedText);
    result.setColor(QPalette::Disabled, QPalette::Button, surface);
    result.setColor(QPalette::Disabled, QPalette::ButtonText, mutedText);
    result.setColor(QPalette::Disabled, QPalette::BrightText, mutedText);
    result.setColor(QPalette::Disabled, QPalette::Light, alternateSurface);
    result.setColor(QPalette::Disabled, QPalette::Midlight, alternateSurface);
    result.setColor(QPalette::Disabled, QPalette::Dark, border);
    result.setColor(QPalette::Disabled, QPalette::Mid, border);
    result.setColor(QPalette::Disabled, QPalette::Shadow, border);
    result.setColor(QPalette::Disabled, QPalette::Highlight, selection);
    result.setColor(QPalette::Disabled, QPalette::HighlightedText, selectionText);
    result.setColor(QPalette::Disabled, QPalette::Link, mutedText);
    result.setColor(QPalette::Disabled, QPalette::LinkVisited, mutedText);
    result.setColor(QPalette::Disabled, QPalette::PlaceholderText, mutedText);
    return result;
}

ThemeColors themeColors(AppearanceMode mode)
{
    if (mode == AppearanceMode::Light) {
        return {
            QColor(QStringLiteral("#F2F2F2")),
            QColor(QStringLiteral("#202124")),
            QColor(QStringLiteral("#E8E8E8")),
            QColor(QStringLiteral("#666666")),
            QColor(QStringLiteral("#C6C6C6")),
            QColor(0, 0, 0, 24),
            QColor(QStringLiteral("#3B78D8")),
            QColor(QStringLiteral("#FFFFFF")),
            QColor(QStringLiteral("#E81123")),
            QColor(QStringLiteral("#C50F1F")),
        };
    }
    return {
        QColor(QStringLiteral("#202020")),
        QColor(QStringLiteral("#F2F3F5")),
        QColor(QStringLiteral("#2A2A2A")),
        QColor(QStringLiteral("#A0A0A0")),
        QColor(QStringLiteral("#3D3D3D")),
        QColor(255, 255, 255, 32),
        QColor(QStringLiteral("#3B78D8")),
        QColor(QStringLiteral("#FFFFFF")),
        QColor(QStringLiteral("#E81123")),
        QColor(QStringLiteral("#C50F1F")),
    };
}

ThemeColors applyApplicationAppearance(AppearanceMode mode)
{
    const ThemeColors colors = themeColors(mode);
#if defined(Q_OS_WIN)
    QGuiApplication::styleHints()->setColorScheme(
        mode == AppearanceMode::Light ? Qt::ColorScheme::Light : Qt::ColorScheme::Dark);
#endif
    QApplication::setPalette(colors.applicationPalette());
    return colors;
}

QString menuWidgetStyleSheet(AppearanceMode mode)
{
#if defined(Q_OS_WIN)
    if (mode == AppearanceMode::Dark) {
        return contextMenuStyleSheet(mode);
    }

    const ThemeColors colors = themeColors(mode);
    return QStringLiteral(
               "QMenu { background-color: %1; color: %2; border: 1px solid %3; }"
               "QMenu::item { padding: 5px 24px; }"
               "QMenu::item:selected { background-color: %4; color: %5; }"
               "QMenu::item:disabled { color: %6; }"
               "QMenu::separator { height: 1px; background-color: %3; margin: 4px 8px; }")
        .arg(colors.surface.name(), colors.text.name(), colors.border.name(),
             colors.selection.name(), colors.selectionText.name(), colors.mutedText.name());
#else
    Q_UNUSED(mode)
    return {};
#endif
}

QString contextMenuStyleSheet(AppearanceMode mode)
{
#if defined(Q_OS_WIN)
    const ThemeColors colors = themeColors(mode);
    if (mode == AppearanceMode::Dark) {
        return QStringLiteral(
                   "QMenu { background-color: %1; color: %2; border: 1px solid %3;"
                   " border-radius: 0px; }"
                   "QMenu::item { padding: 5px 24px; }"
                   "QMenu::item:selected { background-color: %4; color: %5; }"
                   "QMenu::item:disabled { color: %6; }"
                   "QMenu::separator { height: 1px; background-color: %3; margin: 4px 8px; }")
            .arg(colors.surface.name(), colors.text.name(), colors.border.name(),
                 colors.selection.name(), colors.selectionText.name(), colors.mutedText.name());
    }
    return menuWidgetStyleSheet(mode);
#else
    Q_UNUSED(mode)
    return {};
#endif
}

void applyPaletteAwareWindowsStyleFallback(QApplication &application)
{
#if defined(Q_OS_WIN)
    // QWindowsVistaStyle uses native light assets that do not honor a dark palette.
    // Keep Fusion for both appearance modes so switching modes changes colors only.
    if (QString::fromLatin1(application.style()->metaObject()->className()) ==
        QStringLiteral("QWindowsVistaStyle")) {
        application.setStyle(QStringLiteral("Fusion"));
    }
#else
    Q_UNUSED(application)
#endif
}

} // namespace ketupaview::ui
