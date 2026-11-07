#pragma once

#include <QColor>
#include <QIcon>
#include <QString>

class QFrame;
class QHBoxLayout;
class QToolButton;
class QWidget;

// Look of the floating media controls over the canvas: layout metrics, the
// fixed dark panel colors (independent of the Dark/Light theme so the panel
// reads over any image), painted glyph icons and the button factories.
// MediaControlPanel owns behavior and layout; this file owns appearance.

namespace ketupaview::ui::media_controls {

namespace MediaControlStyle {

struct ButtonMetrics final {
    int diameter;
    int iconDiameter;
};

inline constexpr int PanelHeight = 84;
// Extra panel height for the video transport row.
inline constexpr int VideoRowHeight = 30;
inline constexpr int PanelMaximumWidth = 520;
inline constexpr int CanvasEdgeMargin = 10;
inline constexpr int PanelBottomInset = 18;
inline constexpr int PanelTopInset = 8;
inline constexpr int PanelHorizontalPadding = 16;
inline constexpr int PanelVerticalPadding = 8;
inline constexpr int PanelItemSpacing = 8;
inline constexpr int SideButtonSpacing = 4;
inline constexpr int CenterRowSpacing = 4;
inline constexpr int SeparatorHeight = 56;
inline constexpr int ScrubberMinimumWidth = 100;
inline constexpr int ScrubberMaximumWidth = 320;
inline constexpr int ScrubberHeight = 22;
inline constexpr int ImageCounterMinimumWidth = 56;
inline constexpr ButtonMetrics PrimaryButton{42, 28};
inline constexpr ButtonMetrics UtilityButton{32, 20};
inline constexpr int RotationIconSize = 22;
inline const QColor IconColor{238, 240, 244};

inline constexpr char PanelStyleTemplate[] =
    "QWidget#mediaControlPanel { background-color: %1; border: 2px solid %2; "
    "border-radius: %3px; }"
    "QLabel#mediaImageCounter { color: #f3f4f6; font-weight: 600; "
    "background: transparent; border: 0; padding: 0 3px; }";
inline constexpr char PanelBackground[] = "rgba(22, 25, 31, 245)";
inline constexpr char PanelBorder[] = "#000000";
inline constexpr char ButtonStyleTemplate[] =
    "QToolButton { background-color: %1; border: 1px solid %2; "
    "border-radius: %3px; }"
    "QToolButton:hover { background-color: %4; border-color: %5; }"
    "QToolButton:pressed, QToolButton:checked { background-color: %6; }"
    "QToolButton:disabled { background-color: transparent; border-color: transparent; }";
inline constexpr char ButtonBackground[] = "rgba(255, 255, 255, 10)";
inline constexpr char ButtonBorder[] = "#000000";
inline constexpr char ButtonHoverBackground[] = "rgba(255, 255, 255, 30)";
inline constexpr char ButtonHoverBorder[] = "#000000";
inline constexpr char ButtonPressedBackground[] = "rgba(255, 255, 255, 48)";
inline constexpr char ScrubberStyle[] =
    "QSlider::groove:horizontal { height: 8px; background: #55585d; border-radius: 4px; }"
    "QSlider::sub-page:horizontal { background: #a8abb0; border-radius: 4px; }"
    "QSlider::handle:horizontal { width: 14px; height: 14px; margin: -4px 0; "
    "background: #f5f5f5; border: 1px solid #aaa; border-radius: 7px; }";

} // namespace MediaControlStyle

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

// Painted 32x32 light-on-dark glyph for the media control buttons.
[[nodiscard]] QIcon makeControlIcon(ControlGlyph glyph, const QColor &color);
// Round tool button with the shared media-control look.
[[nodiscard]] QToolButton *makeButton(QWidget *parent, const QString &name,
                                      const QString &description,
                                      MediaControlStyle::ButtonMetrics metrics =
                                          MediaControlStyle::UtilityButton);
[[nodiscard]] QToolButton *makeGlyphButton(QWidget *parent, const QString &name,
                                           const QString &description, ControlGlyph glyph,
                                           MediaControlStyle::ButtonMetrics metrics =
                                               MediaControlStyle::UtilityButton);
// The platform refresh icon tinted to match, mirrored for counter-clockwise.
[[nodiscard]] QIcon rotationIcon(QWidget *styleWidget, bool rotateLeft);
[[nodiscard]] QFrame *makeSeparator(QWidget *parent);
[[nodiscard]] QHBoxLayout *makeHorizontalButtonRow(QToolButton *leftButton,
                                                   QToolButton *rightButton);

} // namespace ketupaview::ui::media_controls
