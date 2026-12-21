// The General and View Preferences pages on their own: every option they own
// round-trips through setPreferences()/applyTo(), the controls that depend on
// another option follow it, and the automatic update check is written only
// when the dialog asks for it.

#include "preferences/general_preferences_page.h"
#include "preferences/view_preferences_page.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QLineEdit>
#include <QSpinBox>

#include <iostream>
#include <optional>

namespace {

using ketupaview::ViewerPreferences;

bool check(bool condition, const char *message)
{
    std::cout << (condition ? "PASS: " : "FAIL: ") << message << '\n';
    return condition;
}

template <typename T>
T *child(QWidget &page, const char *name)
{
    return page.findChild<T *>(QString::fromLatin1(name));
}

ViewerPreferences nonDefaultGeneral()
{
    ViewerPreferences preferences = ViewerPreferences::defaults(16 * 1024);
    preferences.rememberLastDirectory = !preferences.rememberLastDirectory;
    preferences.rememberCollectionPosition = !preferences.rememberCollectionPosition;
    preferences.rememberedPositionLimit = 25;
    preferences.alwaysOnTop = !preferences.alwaysOnTop;
    preferences.language = QStringLiteral("de");
    preferences.escapeBehavior = ketupaview::EscapeBehavior::CloseWindow;
    preferences.folderPageBoundary = ketupaview::NavigationBoundary::Wrap;
    preferences.archivePageBoundary = ketupaview::NavigationBoundary::Wrap;
    preferences.collectionBoundary = ketupaview::NavigationBoundary::Wrap;
    return preferences;
}

bool sameGeneral(const ViewerPreferences &a, const ViewerPreferences &b)
{
    return a.rememberLastDirectory == b.rememberLastDirectory &&
           a.rememberCollectionPosition == b.rememberCollectionPosition &&
           a.rememberedPositionLimit == b.rememberedPositionLimit &&
           a.alwaysOnTop == b.alwaysOnTop && a.language == b.language &&
           a.escapeBehavior == b.escapeBehavior &&
           a.folderPageBoundary == b.folderPageBoundary &&
           a.archivePageBoundary == b.archivePageBoundary &&
           a.collectionBoundary == b.collectionBoundary;
}

ViewerPreferences nonDefaultView()
{
    ViewerPreferences preferences = ViewerPreferences::defaults(16 * 1024);
    preferences.appearanceMode = ketupaview::AppearanceMode::Light;
    preferences.theme = QStringLiteral("ocean");
    preferences.borderlessWindow = !preferences.borderlessWindow;
    preferences.showWindowBorder = true;
    preferences.showBorderWhenUnfocused = !preferences.showBorderWhenUnfocused;
    preferences.blendBorderIntoWindowWhenUnfocused =
        !preferences.blendBorderIntoWindowWhenUnfocused;
    preferences.windowBorderWidth = 12;
    preferences.windowBorderColor = QStringLiteral("#123456");
    preferences.alwaysShowMenuBar = false;
    preferences.menuBarHideDelaySeconds = 7;
    preferences.chromeOpacityPercent = 40;
    preferences.imageOverlayOpacityPercent = 55;
    preferences.hideTitleBarWithMenuBar = !preferences.hideTitleBarWithMenuBar;
    preferences.hideStatusBarWithMenuBar = true;
    preferences.showCompactImageCounter = true;
    preferences.compactCounterPosition = ketupaview::CompactCounterPosition::TopRight;
    preferences.imageInformationPosition = ketupaview::ImageInformationPosition::TopRight;
    preferences.showStatusBar = !preferences.showStatusBar;
    preferences.showImageInformation = !preferences.showImageInformation;
    preferences.showZoomInformation = !preferences.showZoomInformation;
    preferences.showTooltips = !preferences.showTooltips;
    preferences.moveWindowByDraggingImage = true;
    preferences.enableImagePanningAfterZoom = !preferences.enableImagePanningAfterZoom;
    preferences.useCustomCanvasBackgroundColor = true;
    preferences.backgroundColor = QStringLiteral("#202020");
    return preferences;
}

bool sameView(const ViewerPreferences &a, const ViewerPreferences &b)
{
    return a.appearanceMode == b.appearanceMode && a.theme == b.theme &&
           a.borderlessWindow == b.borderlessWindow && a.showWindowBorder == b.showWindowBorder &&
           a.showBorderWhenUnfocused == b.showBorderWhenUnfocused &&
           a.blendBorderIntoWindowWhenUnfocused == b.blendBorderIntoWindowWhenUnfocused &&
           a.windowBorderWidth == b.windowBorderWidth &&
           a.windowBorderColor == b.windowBorderColor &&
           a.alwaysShowMenuBar == b.alwaysShowMenuBar &&
           a.menuBarHideDelaySeconds == b.menuBarHideDelaySeconds &&
           a.chromeOpacityPercent == b.chromeOpacityPercent &&
           a.imageOverlayOpacityPercent == b.imageOverlayOpacityPercent &&
           a.hideTitleBarWithMenuBar == b.hideTitleBarWithMenuBar &&
           a.hideStatusBarWithMenuBar == b.hideStatusBarWithMenuBar &&
           a.showCompactImageCounter == b.showCompactImageCounter &&
           a.compactCounterPosition == b.compactCounterPosition &&
           a.imageInformationPosition == b.imageInformationPosition &&
           a.showStatusBar == b.showStatusBar && a.showImageInformation == b.showImageInformation &&
           a.showZoomInformation == b.showZoomInformation && a.showTooltips == b.showTooltips &&
           a.moveWindowByDraggingImage == b.moveWindowByDraggingImage &&
           a.enableImagePanningAfterZoom == b.enableImagePanningAfterZoom &&
           a.useCustomCanvasBackgroundColor == b.useCustomCanvasBackgroundColor &&
           a.backgroundColor == b.backgroundColor;
}

bool testGeneralRoundTrip()
{
    const ViewerPreferences defaults = ViewerPreferences::defaults(16 * 1024);
    const ViewerPreferences custom = nonDefaultGeneral();
    GeneralPreferencesPage page(custom, {}, {});
    ViewerPreferences applied = defaults;
    page.applyTo(applied);
    bool ok = check(sameGeneral(applied, custom),
                    "General: every option shown on the page is applied back unchanged");
    page.setPreferences(defaults);
    applied = custom;
    page.applyTo(applied);
    ok &= check(sameGeneral(applied, defaults),
                "General: setPreferences() replaces every option");
    ok &= check(child<QCheckBox>(page, "automaticUpdateChecks") == nullptr,
                "General: no update check option without updater access");
    return ok;
}

bool testGeneralUpdateChecks()
{
    bool stored = false;
    std::optional<bool> written;
    AutomaticUpdateChecksAccess access{[&stored] { return stored; },
                                       [&written](bool enabled) { written = enabled; }};
    GeneralPreferencesPage page(ViewerPreferences::defaults(16 * 1024), {}, access);
    auto *option = child<QCheckBox>(page, "automaticUpdateChecks");
    bool ok = check(option != nullptr && !option->isChecked(),
                    "General: the update check option shows the updater's setting");
    if (option == nullptr) {
        return false;
    }
    option->setChecked(true);
    ok &= check(!written.has_value(), "General: toggling the option writes nothing yet");
    page.saveUpdateCheckChoice();
    ok &= check(written == true, "General: saveUpdateCheckChoice() stores the shown choice");
    option->setChecked(false);
    page.restoreDefaults();
    ok &= check(option->isChecked(), "General: restoring defaults turns update checks on");
    return ok;
}

bool testViewRoundTrip()
{
    const ViewerPreferences defaults = ViewerPreferences::defaults(16 * 1024);
    const ViewerPreferences custom = nonDefaultView();
    ViewPreferencesPage page(custom, {});
    ViewerPreferences applied = defaults;
    page.applyTo(applied);
    bool ok = check(sameView(applied, custom),
                    "View: every option shown on the page is applied back unchanged");
    page.setPreferences(defaults);
    applied = custom;
    page.applyTo(applied);
    ok &= check(sameView(applied, defaults), "View: setPreferences() replaces every option");
    return ok;
}

bool testViewDependentControls()
{
    ViewerPreferences preferences = ViewerPreferences::defaults(16 * 1024);
    preferences.showWindowBorder = false;
    preferences.alwaysShowMenuBar = true;
    preferences.hideStatusBarWithMenuBar = false;
    preferences.showCompactImageCounter = true;
    preferences.moveWindowByDraggingImage = false;
    preferences.useCustomCanvasBackgroundColor = false;
    ViewPreferencesPage page(preferences, {});
    auto *border = child<QCheckBox>(page, "showWindowBorder");
    auto *borderWidth = child<QSpinBox>(page, "windowBorderWidth");
    auto *borderColor = child<QLineEdit>(page, "windowBorderColor");
    auto *unfocused = child<QCheckBox>(page, "showBorderWhenUnfocused");
    auto *keepMenu = child<QCheckBox>(page, "keepMenuBarVisible");
    auto *menuDelay = child<QSpinBox>(page, "menuBarHideDelaySeconds");
    auto *hideStatus = child<QCheckBox>(page, "hideStatusBarWithMenuBar");
    auto *counter = child<QCheckBox>(page, "showCompactImageCounter");
    auto *counterPosition = child<QComboBox>(page, "compactCounterPosition");
    auto *moveWindow = child<QCheckBox>(page, "moveWindowByDraggingImage");
    auto *panning = child<QCheckBox>(page, "enableImagePanningAfterZoom");
    auto *customCanvas = child<QCheckBox>(page, "useCustomCanvasBackgroundColor");
    auto *canvasColor = child<QLineEdit>(page, "canvasBackgroundColor");
    if (!border || !borderWidth || !borderColor || !unfocused || !keepMenu || !menuDelay ||
        !hideStatus || !counter || !counterPosition || !moveWindow || !panning ||
        !customCanvas || !canvasColor) {
        return check(false, "View: every dependent control is found by its object name");
    }
    bool ok = check(!borderWidth->isEnabled() && !borderColor->isEnabled() &&
                        !unfocused->isEnabled() && !menuDelay->isEnabled() &&
                        !counter->isEnabled() && !counterPosition->isEnabled() &&
                        !panning->isEnabled() && !canvasColor->isEnabled(),
                    "View: dependent controls start disabled while their option is off");
    border->setChecked(true);
    keepMenu->setChecked(false);
    hideStatus->setChecked(true);
    moveWindow->setChecked(true);
    customCanvas->setChecked(true);
    ok &= check(borderWidth->isEnabled() && borderColor->isEnabled() && unfocused->isEnabled() &&
                    menuDelay->isEnabled() && counter->isEnabled() &&
                    counterPosition->isEnabled() && panning->isEnabled() &&
                    canvasColor->isEnabled(),
                "View: turning an option on enables its dependent controls");
    counter->setChecked(false);
    ok &= check(!counterPosition->isEnabled(),
                "View: the counter position needs the compact counter as well");
    page.setPreferences(preferences);
    ok &= check(!borderWidth->isEnabled() && !menuDelay->isEnabled() &&
                    !counter->isEnabled() && !panning->isEnabled() &&
                    !canvasColor->isEnabled(),
                "View: setPreferences() updates the dependent controls too");
    return ok;
}

} // namespace

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    bool ok = testGeneralRoundTrip();
    ok &= testGeneralUpdateChecks();
    ok &= testViewRoundTrip();
    ok &= testViewDependentControls();
    return ok ? 0 : 1;
}
