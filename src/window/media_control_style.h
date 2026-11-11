#pragma once

#include "theme/viewer_theme.h"

#include <QColor>
#include <QIcon>
#include <QString>

class QFrame;
class QHBoxLayout;
class QToolButton;
class QWidget;

// Turns a MediaControlTheme into widget styling for the floating media
// controls: style sheets, painted glyph icons, button and separator looks.
// MediaControlPanel and VideoTransportBar own behavior and layout; this file
// owns appearance, so every theme shares one widget tree.

namespace ketupaview::ui::media_controls {

using themes::ButtonMetrics;
using themes::MediaControlTheme;
using themes::PanelPosition;
using themes::RoundRadius;

// Fixed layout values that themes do not change.
inline constexpr int PanelTopInset = 8;
inline constexpr int ImageCounterMinimumWidth = 56;

enum class ControlGlyph {
    OpenImage,
    OpenFolder,
    ZoomIn,
    ZoomOut,
    Previous,
    Next,
    Locked,
    Unlocked,
};

[[nodiscard]] QString styleSheetColor(const QColor &color);
// Panel background, border and the image counter text.
[[nodiscard]] QString panelStyleSheet(const MediaControlTheme &theme);
[[nodiscard]] QString sliderStyleSheet(const MediaControlTheme &theme);
// Plain text labels inside the panel.
[[nodiscard]] QString labelStyleSheet(const MediaControlTheme &theme);

// Painted 32x32 glyph for the media control buttons.
[[nodiscard]] QIcon makeControlIcon(ControlGlyph glyph, const QColor &color);
// The platform refresh icon tinted `color`, mirrored for counter-clockwise.
[[nodiscard]] QIcon rotationIcon(QWidget *styleWidget, bool rotateLeft, const QColor &color,
                                 int size);

// Media-control tool button; its look comes from applyButtonTheme().
[[nodiscard]] QToolButton *makeButton(QWidget *parent, const QString &name,
                                      const QString &description);
void applyButtonTheme(QToolButton *button, const MediaControlTheme &theme,
                      const ButtonMetrics &metrics);

[[nodiscard]] QFrame *makeSeparator(QWidget *parent);
void applySeparatorTheme(QFrame *separator, const MediaControlTheme &theme);
[[nodiscard]] QHBoxLayout *makeHorizontalButtonRow(QToolButton *leftButton,
                                                   QToolButton *rightButton);

} // namespace ketupaview::ui::media_controls
