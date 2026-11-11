#pragma once

#include <QColor>
#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

// The look of everything KetupaView draws over the image: the media controls,
// notifications (toasts and the loading indicator), the EXIF information box
// and the compact page counter. A theme only changes appearance and placement,
// never behavior. The Dark/Light appearance (ui/application_theme.h) still
// styles the window itself; theme colors left on `auto` follow it.
// Built-in themes are in viewer_theme.cpp; users adjust or add themes in
// theme.ini (see theme_file.h).

namespace ketupaview::ui::themes {

inline constexpr char DefaultThemeId[] = "compact";

// A radius of this value makes the shape fully round (a pill or a circle).
inline constexpr int RoundRadius = -1;

enum class PanelPosition {
    BottomCenter,
    BottomLeft,
    BottomRight,
    TopCenter,
    TopLeft,
    TopRight,
};

struct ButtonMetrics final {
    int diameter;
    int iconDiameter;

    friend bool operator==(const ButtonMetrics &, const ButtonMetrics &) = default;
};

struct MediaControlTheme final {
    // Placement on the canvas.
    PanelPosition position = PanelPosition::BottomCenter;
    // Smallest distance from the canvas sides; also the offset of left/right positions.
    int edgeMargin = 10;
    // Distance from the bottom (or top) edge of the canvas.
    int verticalInset = 18;
    // Measure the inset from the status bar (bottom positions) or the title
    // and menu bars (top positions) when they are drawn over the image, so
    // they never cover the controls. Off: from the canvas edge itself.
    bool avoidWindowBars = true;
    int maximumWidth = 520;

    // Panel.
    int height = 84;
    // Added to the height while a video plays: the seek bar row and the
    // transport buttons row below it.
    int videoRowHeight = 62;
    QColor background{22, 25, 31, 245};
    QColor borderColor{0, 0, 0};
    int borderWidth = 2;
    int cornerRadius = RoundRadius;
    int horizontalPadding = 16;
    int verticalPadding = 8;
    int itemSpacing = 8;
    int rowSpacing = 4;

    // Vertical lines between the button groups.
    bool showSeparators = true;
    QColor separatorColor{255, 255, 255, 65};
    // As tall as the primary buttons, so the slider row above adds no height.
    int separatorHeight = 42;

    // Buttons. Primary: open and previous/next; the others are utility buttons.
    ButtonMetrics primaryButton{42, 28};
    ButtonMetrics utilityButton{32, 20};
    int buttonSpacing = 4;
    int buttonRadius = RoundRadius;
    int buttonBorderWidth = 1;
    QColor buttonBackground{255, 255, 255, 10};
    QColor buttonBorderColor{0, 0, 0};
    QColor buttonHoverBackground{255, 255, 255, 30};
    QColor buttonHoverBorderColor{0, 0, 0};
    QColor buttonPressedBackground{255, 255, 255, 48};
    QColor iconColor{238, 240, 244};
    QColor textColor{243, 244, 246};

    // Image sequence slider, video seek bar and volume.
    // Full width (every built-in theme): the image slider and the video seek
    // bar each get a row across the whole panel, for finer seeking. Off: the
    // image slider sits between the button groups and the seek bar shares
    // its row with the transport buttons.
    bool fullWidthSliders = true;
    int sliderHeight = 22;
    int sliderMinimumWidth = 100;
    int sliderMaximumWidth = 320;
    int grooveHeight = 8;
    int handleSize = 14;
    QColor grooveColor{85, 88, 93};
    QColor fillColor{168, 171, 176};
    QColor handleColor{245, 245, 245};
    QColor handleBorderColor{170, 170, 170};

    friend bool operator==(const MediaControlTheme &, const MediaControlTheme &) = default;
};

enum class NotificationPosition {
    TopLeft,
    TopCenter,
    TopRight,
};

// Toasts and the loading indicator, which stacks below a visible toast.
// The background alpha is scaled by the notification opacity preference.
struct NotificationTheme final {
    NotificationPosition position = NotificationPosition::TopRight;
    int edgeInset = 18;
    int maximumWidth = 420;
    QColor background{22, 25, 31};
    QColor borderColor{0, 0, 0};
    int borderWidth = 2;
    int cornerRadius = 10;
    int horizontalPadding = 14;
    int verticalPadding = 10;
    QColor textColor{243, 244, 246};
    // Second line of the loading indicator (the file being loaded).
    QColor detailTextColor{196, 200, 207};
    QColor spinnerColor{243, 244, 246};

    friend bool operator==(const NotificationTheme &, const NotificationTheme &) = default;
};

// A box drawn over the image: the EXIF information box and the compact page
// counter. Unset colors follow the Dark/Light appearance; the background
// alpha is scaled by the image overlay opacity preference. Their positions
// stay preferences (Preferences > View).
struct OverlayBoxTheme final {
    std::optional<QColor> background;
    std::optional<QColor> textColor;
    // Information box only: the 1px text shadow that keeps text readable.
    std::optional<QColor> shadowColor;
    int cornerRadius = 5;
    int horizontalPadding = 8;
    int verticalPadding = 8;
    // Distance from the canvas edges.
    int margin = 12;

    friend bool operator==(const OverlayBoxTheme &, const OverlayBoxTheme &) = default;
};

struct ViewerTheme final {
    QString id;
    QString name;
    MediaControlTheme controls;
    NotificationTheme notifications;
    OverlayBoxTheme information;
    OverlayBoxTheme counter{std::nullopt, std::nullopt, std::nullopt, 4, 7, 3, 12};

    friend bool operator==(const ViewerTheme &, const ViewerTheme &) = default;
};

// Built-in themes in menu order; the first is the default ("Compact").
// Names are translated in the "ViewerTheme" context.
[[nodiscard]] QList<ViewerTheme> builtInThemes();
[[nodiscard]] bool isBuiltInTheme(const QString &id);

// Built-in and file-defined themes together with the problems found while
// reading the file.
struct ThemeCatalog final {
    QList<ViewerTheme> themes;
    QStringList warnings;
    bool fileExists = false;

    // The theme with `id`, else the default theme.
    [[nodiscard]] ViewerTheme theme(const QString &id) const;
    [[nodiscard]] bool contains(const QString &id) const;
};

} // namespace ketupaview::ui::themes
