#pragma once

#include <ketupaview/core/viewer_preferences.h>

#include <QDialog>

#include <vector>

class QCheckBox;
class QComboBox;
class QLabel;
class QKeySequenceEdit;
class QLineEdit;
class QSpinBox;
class QTabWidget;
class QTableWidget;
class SlideshowPreferencesPage;
class OsIntegrationPage;

class PreferencesDialog final : public QDialog {
    Q_OBJECT

public:
    explicit PreferencesDialog(const ketupaview::ViewerPreferences &preferences,
                               QWidget *parent = nullptr);

    [[nodiscard]] ketupaview::ViewerPreferences preferences() const;

private:
    void createGeneralPage(const ketupaview::ViewerPreferences &preferences);
    void createViewPage(const ketupaview::ViewerPreferences &preferences);
    void createMediaControlsPage(const ketupaview::ViewerPreferences &preferences);
    void createSlideshowPage(const ketupaview::ViewerPreferences &preferences);
    void createKeyboardPage();
    void createMousePage();
    void createImageProcessingPage(const ketupaview::ViewerPreferences &preferences);
    void createOsIntegrationPage();
    void updateCacheBudgetControls();
    void restoreDefaults();
    void acceptIfValid();
    void populateKeyboardTable();
    void populateMouseTable();
    [[nodiscard]] bool keyboardBindingsValid();

    ketupaview::ViewerPreferences result_;
    QTabWidget *tabs_ = nullptr;
    QCheckBox *rememberDirectory_ = nullptr;
    QCheckBox *rememberCollectionPosition_ = nullptr;
    QCheckBox *alwaysOnTop_ = nullptr;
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
    QCheckBox *keepMenuBarVisible_ = nullptr;
    QSpinBox *menuBarHideDelaySeconds_ = nullptr;
    QCheckBox *hideTitleBarWithMenuBar_ = nullptr;
    QCheckBox *hideStatusBarWithMenuBar_ = nullptr;
    QCheckBox *showCompactImageCounter_ = nullptr;
    QCheckBox *showNavigationControls_ = nullptr;
    QCheckBox *enableNotifications_ = nullptr;
    QSpinBox *navigationControlHideDelaySeconds_ = nullptr;
    QSpinBox *mediaControlOpacityPercent_ = nullptr;
    QSpinBox *notificationOpacityPercent_ = nullptr;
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
    QCheckBox *autoOrientation_ = nullptr;
    SlideshowPreferencesPage *slideshowPage_ = nullptr;
    OsIntegrationPage *osIntegrationPage_ = nullptr;
    QComboBox *imageScalingMode_ = nullptr;
    QSpinBox *archiveImageEntryLimitMiB_ = nullptr;
    QCheckBox *advancedCacheSizeControls_ = nullptr;
    QSpinBox *overallCacheBudgetMiB_ = nullptr;
    QSpinBox *decodedImageCacheMiB_ = nullptr;
    QSpinBox *scaledImageCacheMiB_ = nullptr;
    QSpinBox *collectionListingCacheMiB_ = nullptr;
    QTableWidget *keyboardTable_ = nullptr;
    QTableWidget *mouseTable_ = nullptr;
    QLabel *keyboardConflict_ = nullptr;
    std::vector<QString> keyboardActionIds_;
    std::vector<QKeySequenceEdit *> keyboardEditors_;
    std::vector<QComboBox *> mouseEditors_;
};
