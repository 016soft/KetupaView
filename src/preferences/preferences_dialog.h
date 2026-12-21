#pragma once

#include "automatic_update_checks.h"
#include "remembered_positions_controls.h"
#include "thumbnails/thumbnail_cache_access.h"

#include "core/viewer_preferences.h"

#include <QDialog>

#include <vector>

class QCheckBox;
class QDialogButtonBox;
class QFormLayout;
class QComboBox;
class QLabel;
class QLineEdit;
class QSpinBox;
class DiagnosticsPreferencesPage;
class ImageProcessingPage;
class KeyboardBindingsPage;
class MediaControlsPreferencesPage;
class MouseBindingsPage;
class SlideshowPreferencesPage;
class ThemeSelector;
class OsIntegrationPage;
class PreferencesPageNavigator;
class VideoPreferencesPage;
class ThumbnailsPreferencesPage;

class PreferencesDialog final : public QDialog {
    Q_OBJECT

public:
    // `themeFile` is theme.ini beside the settings file;
    // `logFilePath` is the application log shown on the Diagnostics page.
    // `rememberedPositions` lets the General page count and forget the
    // remembered reading positions. `updateChecks`, when available, adds the
    // automatic update check option; it is saved when the dialog is accepted.
    // `thumbnailCache` lets the Thumbnails page show and clear the cache.
    explicit PreferencesDialog(const ketupaview::ViewerPreferences &preferences,
                               QWidget *parent = nullptr,
                               QString themeFile = {}, QString logFilePath = {},
                               RememberedPositionsAccess rememberedPositions = {},
                               AutomaticUpdateChecksAccess updateChecks = {},
                               ketupaview::ui::ThumbnailCacheAccess thumbnailCache = {});

    [[nodiscard]] ketupaview::ViewerPreferences preferences() const;

    // Sizes the dialog to show every page without scrolling when that fits
    // within 90 % of `availableArea` (a screen's free area), and to that limit
    // otherwise. The constructor applies it for the screen the dialog opens on.
    void fitToAvailableArea(const QSize &availableArea);

public slots:
    void reject() override;

private:
    void createUpdateCheckOption(QFormLayout *form, QWidget *page);
    void createGeneralPage(const ketupaview::ViewerPreferences &preferences,
                           RememberedPositionsAccess rememberedPositions);
    void createViewPage(const ketupaview::ViewerPreferences &preferences,
                        const QString &themeFile);
    void createMediaControlsPage(const ketupaview::ViewerPreferences &preferences);
    void createSlideshowPage(const ketupaview::ViewerPreferences &preferences);
    void createKeyboardPage();
    void createMousePage();
    void createImageProcessingPage(const ketupaview::ViewerPreferences &preferences);
    void createVideoPage(const ketupaview::ViewerPreferences &preferences);
    void createThumbnailsPage(const ketupaview::ViewerPreferences &preferences,
                              ketupaview::ui::ThumbnailCacheAccess cache);
    void createOsIntegrationPage(const ketupaview::ViewerPreferences &preferences);
    void createDiagnosticsPage(const ketupaview::ViewerPreferences &preferences,
                               const QString &logFilePath);
    void restoreDefaults();
    void acceptIfValid();

    ketupaview::ViewerPreferences result_;
    PreferencesPageNavigator *pages_ = nullptr;
    QDialogButtonBox *buttons_ = nullptr;
    QCheckBox *rememberDirectory_ = nullptr;
    QCheckBox *rememberCollectionPosition_ = nullptr;
    RememberedPositionsControls *rememberedPositions_ = nullptr;
    QCheckBox *alwaysOnTop_ = nullptr;
    AutomaticUpdateChecksAccess updateChecks_;
    QCheckBox *automaticUpdateChecks_ = nullptr;
    QComboBox *language_ = nullptr;
    QComboBox *escapeBehavior_ = nullptr;
    QComboBox *folderPageBoundary_ = nullptr;
    QComboBox *archivePageBoundary_ = nullptr;
    QComboBox *collectionBoundary_ = nullptr;
    QCheckBox *borderless_ = nullptr;
    QCheckBox *showWindowBorder_ = nullptr;
    QCheckBox *showBorderWhenUnfocused_ = nullptr;
    QCheckBox *blendBorderIntoWindowWhenUnfocused_ = nullptr;
    QSpinBox *windowBorderWidth_ = nullptr;
    QSpinBox *chromeOpacityPercent_ = nullptr;
    QSpinBox *imageOverlayOpacityPercent_ = nullptr;
    QLineEdit *windowBorderColor_ = nullptr;
    QComboBox *appearanceMode_ = nullptr;
    ThemeSelector *theme_ = nullptr;
    QCheckBox *keepMenuBarVisible_ = nullptr;
    QSpinBox *menuBarHideDelaySeconds_ = nullptr;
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
    SlideshowPreferencesPage *slideshowPage_ = nullptr;
    OsIntegrationPage *osIntegrationPage_ = nullptr;
    KeyboardBindingsPage *keyboardPage_ = nullptr;
    MouseBindingsPage *mousePage_ = nullptr;
    ImageProcessingPage *imageProcessingPage_ = nullptr;
    VideoPreferencesPage *videoPage_ = nullptr;
    ThumbnailsPreferencesPage *thumbnailsPage_ = nullptr;
    DiagnosticsPreferencesPage *diagnosticsPage_ = nullptr;
    MediaControlsPreferencesPage *mediaControlsPage_ = nullptr;
};
