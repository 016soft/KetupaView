#pragma once

#include "core/viewer_preferences.h"

#include <QWidget>

class QCheckBox;
class QComboBox;
class QLineEdit;
class QSpinBox;
class ThemeSelector;

// Preferences → View: Dark/Light appearance and the overlay theme, the
// window border, when the menu, title and status bars hide, overlay and
// chrome opacity, the compact counter and information overlay, dragging the
// window instead of panning, and the image canvas color. Controls that only
// matter with another option on (the border's width and color, the menu
// bar delay, ...) are disabled while it is off.
class ViewPreferencesPage final : public QWidget {
    Q_OBJECT

public:
    // `themeFile` is theme.ini beside the settings file; empty offers only
    // the built-in themes.
    ViewPreferencesPage(const ketupaview::ViewerPreferences &preferences,
                        const QString &themeFile, QWidget *parent = nullptr);

    void setPreferences(const ketupaview::ViewerPreferences &preferences);
    void applyTo(ketupaview::ViewerPreferences &preferences) const;

private:
    void createWindowControls();
    void createMenuBarControls();
    void createBarAndOverlayControls();
    void createImageControls();
    void updateDependentControls();

    QComboBox *appearanceMode_ = nullptr;
    ThemeSelector *theme_ = nullptr;
    QCheckBox *borderless_ = nullptr;
    QCheckBox *showWindowBorder_ = nullptr;
    QCheckBox *showBorderWhenUnfocused_ = nullptr;
    QCheckBox *blendBorderIntoWindowWhenUnfocused_ = nullptr;
    QSpinBox *windowBorderWidth_ = nullptr;
    QLineEdit *windowBorderColor_ = nullptr;
    QCheckBox *keepMenuBarVisible_ = nullptr;
    QSpinBox *menuBarHideDelaySeconds_ = nullptr;
    QSpinBox *chromeOpacityPercent_ = nullptr;
    QSpinBox *imageOverlayOpacityPercent_ = nullptr;
    QCheckBox *hideTitleBarWithMenuBar_ = nullptr;
    QCheckBox *hideStatusBarWithMenuBar_ = nullptr;
    QCheckBox *showCompactImageCounter_ = nullptr;
    QComboBox *compactCounterPosition_ = nullptr;
    QComboBox *imageInformationPosition_ = nullptr;
    QCheckBox *showStatusBar_ = nullptr;
    QCheckBox *showImageInfo_ = nullptr;
    QCheckBox *showZoomInfo_ = nullptr;
    QCheckBox *showTooltips_ = nullptr;
    QCheckBox *moveWindowByDraggingImage_ = nullptr;
    QCheckBox *enableImagePanningAfterZoom_ = nullptr;
    QCheckBox *useCustomCanvasBackgroundColor_ = nullptr;
    QLineEdit *backgroundColor_ = nullptr;
};
