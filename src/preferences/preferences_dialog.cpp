#include "preferences_dialog.h"

#include "slideshow_preferences_page.h"
#include "os_integration_page.h"
#include "ui/application_theme.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QScreen>
#include <QStyle>
#include <QTabBar>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QTableWidget>
#include <QVBoxLayout>

#include <QSet>

namespace {

using ketupaview::MouseAction;
using ketupaview::MouseInput;

QList<MouseInput> mouseInputs()
{
    return {MouseInput::LeftButton, MouseInput::MiddleButton, MouseInput::RightButton,
            MouseInput::BackButton, MouseInput::ForwardButton, MouseInput::WheelUp,
            MouseInput::WheelDown, MouseInput::DoubleClick, MouseInput::LeftSideClick,
            MouseInput::RightSideClick};
}

} // namespace

PreferencesDialog::PreferencesDialog(const ketupaview::ViewerPreferences &preferences,
                                     QWidget *parent)
    : QDialog(parent)
    , result_(preferences)
{
    setObjectName(QStringLiteral("ketupaviewPreferencesDialog"));
    setWindowTitle(tr("Preferences"));
    resize(760, 540);
    auto *layout = new QVBoxLayout(this);
    tabs_ = new QTabWidget(this);
    tabs_->setObjectName(QStringLiteral("preferencesTabs"));
    layout->addWidget(tabs_);

    createGeneralPage(preferences);
    createViewPage(preferences);
    createMediaControlsPage(preferences);
    createSlideshowPage(preferences);
    createKeyboardPage();
    createMousePage();
    createImageProcessingPage(preferences);
    createOsIntegrationPage();

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    QPushButton *restore = buttons->addButton(tr("Restore defaults"), QDialogButtonBox::ResetRole);
    connect(restore, &QPushButton::clicked, this, &PreferencesDialog::restoreDefaults);
    connect(buttons, &QDialogButtonBox::accepted, this, &PreferencesDialog::acceptIfValid);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    // The Linux desktop theme may select wider fonts than the AppImage's portal
    // theme. Fit the tab labels at startup when the available screen permits;
    // leave Qt's normal scroll buttons for smaller displays.
    const QMargins margins = layout->contentsMargins();
    const int frameWidth = style()->pixelMetric(QStyle::PM_DefaultFrameWidth, nullptr, tabs_);
    const int preferredWidth = tabs_->tabBar()->sizeHint().width() +
                               margins.left() + margins.right() + 2 * frameWidth;
    const QScreen *targetScreen = parent ? parent->screen() : screen();
    const int screenWidth = targetScreen ? targetScreen->availableGeometry().width()
                                        : preferredWidth;
    if (preferredWidth > width() && screenWidth > width()) {
        resize(qMin(preferredWidth, screenWidth), height());
    }
}

void PreferencesDialog::createOsIntegrationPage()
{
    osIntegrationPage_ = new OsIntegrationPage(tabs_);
    tabs_->addTab(osIntegrationPage_, tr("OS Integration"));
}

void PreferencesDialog::createGeneralPage(const ketupaview::ViewerPreferences &preferences)
{
    auto *generalPage = new QWidget(tabs_);
    auto *generalForm = new QFormLayout(generalPage);
    rememberDirectory_ = new QCheckBox(tr("Remember the last opened directory"), generalPage);
    rememberDirectory_->setChecked(preferences.rememberLastDirectory);
    rememberCollectionPosition_ = new QCheckBox(
        tr("Remember the last image when switching folders or archives"), generalPage);
    rememberCollectionPosition_->setObjectName(QStringLiteral("rememberCollectionPosition"));
    rememberCollectionPosition_->setToolTip(
        tr("When revisiting a folder or archive, reopen the image you last viewed there."));
    rememberCollectionPosition_->setChecked(preferences.rememberCollectionPosition);
    alwaysOnTop_ = new QCheckBox(tr("Keep KetupaView above other windows"), generalPage);
    alwaysOnTop_->setChecked(preferences.alwaysOnTop);
    language_ = new QComboBox(generalPage);
    language_->setObjectName(QStringLiteral("languageCombo"));
    language_->addItem(tr("System default"), QStringLiteral("system"));
    language_->addItem(tr("English"), QStringLiteral("en"));
    language_->addItem(QStringLiteral("Magyar"), QStringLiteral("hu"));
    language_->addItem(QStringLiteral("日本語"), QStringLiteral("ja"));
    language_->addItem(QStringLiteral("Deutsch"), QStringLiteral("de"));
    language_->addItem(QStringLiteral("Italiano"), QStringLiteral("it"));
    language_->setCurrentIndex(language_->findData(preferences.language));
    escapeBehavior_ = new QComboBox(generalPage);
    escapeBehavior_->addItem(tr("Exit fullscreen"), static_cast<int>(ketupaview::EscapeBehavior::ExitFullscreen));
    escapeBehavior_->addItem(tr("Close the window"), static_cast<int>(ketupaview::EscapeBehavior::CloseWindow));
    escapeBehavior_->addItem(tr("Do nothing"), static_cast<int>(ketupaview::EscapeBehavior::DoNothing));
    escapeBehavior_->setCurrentIndex(escapeBehavior_->findData(static_cast<int>(preferences.escapeBehavior)));
    folderPageBoundary_ = new QComboBox(generalPage);
    folderPageBoundary_->setObjectName(QStringLiteral("folderPageBoundary"));
    folderPageBoundary_->addItem(tr("Stop at the first/last image"),
                                 static_cast<int>(ketupaview::NavigationBoundary::Stop));
    folderPageBoundary_->addItem(tr("Wrap to the opposite image"),
                                 static_cast<int>(ketupaview::NavigationBoundary::Wrap));
    folderPageBoundary_->setCurrentIndex(
        folderPageBoundary_->findData(static_cast<int>(preferences.folderPageBoundary)));
    archivePageBoundary_ = new QComboBox(generalPage);
    archivePageBoundary_->setObjectName(QStringLiteral("archivePageBoundary"));
    archivePageBoundary_->addItem(tr("Stop at the first/last archive page"),
                                  static_cast<int>(ketupaview::NavigationBoundary::Stop));
    archivePageBoundary_->addItem(tr("Wrap within the archive"),
                                  static_cast<int>(ketupaview::NavigationBoundary::Wrap));
    archivePageBoundary_->setCurrentIndex(
        archivePageBoundary_->findData(static_cast<int>(preferences.archivePageBoundary)));
    collectionBoundary_ = new QComboBox(generalPage);
    collectionBoundary_->addItem(tr("Stop at the first/last collection"),
                                 static_cast<int>(ketupaview::NavigationBoundary::Stop));
    collectionBoundary_->addItem(tr("Wrap to the opposite collection"),
                                 static_cast<int>(ketupaview::NavigationBoundary::Wrap));
    collectionBoundary_->setCurrentIndex(
        collectionBoundary_->findData(static_cast<int>(preferences.collectionBoundary)));
    generalForm->addRow(rememberDirectory_);
    generalForm->addRow(rememberCollectionPosition_);
    generalForm->addRow(alwaysOnTop_);
    generalForm->addRow(tr("Language"), language_);
    generalForm->addRow(tr("Escape key"), escapeBehavior_);
    generalForm->addRow(tr("Folder image boundary"), folderPageBoundary_);
    generalForm->addRow(tr("Archive page boundary"), archivePageBoundary_);
    generalForm->addRow(tr("First/last folder/archive"), collectionBoundary_);
    tabs_->addTab(generalPage, tr("General"));
}

void PreferencesDialog::createViewPage(const ketupaview::ViewerPreferences &preferences)
{
    auto *viewPage = new QWidget(tabs_);
    auto *viewForm = new QFormLayout(viewPage);
    appearanceMode_ = new QComboBox(viewPage);
    appearanceMode_->setObjectName(QStringLiteral("appearanceMode"));
    appearanceMode_->addItem(tr("Dark"), static_cast<int>(ketupaview::AppearanceMode::Dark));
    appearanceMode_->addItem(tr("Light"), static_cast<int>(ketupaview::AppearanceMode::Light));
    appearanceMode_->setCurrentIndex(
        appearanceMode_->findData(static_cast<int>(preferences.appearanceMode)));
    borderless_ = new QCheckBox(tr("Borderless main window"), viewPage);
    borderless_->setChecked(preferences.borderlessWindow);
    showWindowBorder_ = new QCheckBox(tr("Show a colored border around the main window"), viewPage);
    showWindowBorder_->setObjectName(QStringLiteral("showWindowBorder"));
    showWindowBorder_->setChecked(preferences.showWindowBorder);
    showBorderWhenUnfocused_ = new QCheckBox(tr("Keep the border visible when unfocused"), viewPage);
    showBorderWhenUnfocused_->setObjectName(QStringLiteral("showBorderWhenUnfocused"));
    showBorderWhenUnfocused_->setChecked(preferences.showBorderWhenUnfocused);
    blendBorderIntoWindowWhenUnfocused_ = new QCheckBox(
        tr("Blend the border into the window background when unfocused"), viewPage);
    blendBorderIntoWindowWhenUnfocused_->setObjectName(
        QStringLiteral("blendBorderIntoWindowWhenUnfocused"));
    blendBorderIntoWindowWhenUnfocused_->setToolTip(
        tr("Keeps the border's space reserved but matches the window color while unfocused."));
    blendBorderIntoWindowWhenUnfocused_->setChecked(
        preferences.blendBorderIntoWindowWhenUnfocused);
    windowBorderWidth_ = new QSpinBox(viewPage);
    windowBorderWidth_->setObjectName(QStringLiteral("windowBorderWidth"));
    windowBorderWidth_->setRange(1, 30);
    windowBorderWidth_->setSuffix(tr(" px"));
    windowBorderWidth_->setValue(preferences.windowBorderWidth);
    windowBorderColor_ = new QLineEdit(preferences.windowBorderColor, viewPage);
    windowBorderColor_->setObjectName(QStringLiteral("windowBorderColor"));
    const auto updateBorderControls = [this] {
        const bool enabled = showWindowBorder_->isChecked();
        showBorderWhenUnfocused_->setEnabled(enabled);
        blendBorderIntoWindowWhenUnfocused_->setEnabled(enabled);
        windowBorderWidth_->setEnabled(enabled);
        windowBorderColor_->setEnabled(enabled);
    };
    connect(showWindowBorder_, &QCheckBox::toggled, this,
            [updateBorderControls] { updateBorderControls(); });
    updateBorderControls();
    keepMenuBarVisible_ = new QCheckBox(tr("Keep menu bar visible"), viewPage);
    keepMenuBarVisible_->setObjectName(QStringLiteral("keepMenuBarVisible"));
    keepMenuBarVisible_->setToolTip(
        tr("When unchecked, move the pointer into the top title/menu area to show the menu bar."));
    keepMenuBarVisible_->setChecked(preferences.alwaysShowMenuBar);
    menuBarHideDelaySeconds_ = new QSpinBox(viewPage);
    menuBarHideDelaySeconds_->setObjectName(QStringLiteral("menuBarHideDelaySeconds"));
    menuBarHideDelaySeconds_->setRange(0, ketupaview::MaximumMenuBarHideDelaySeconds);
    menuBarHideDelaySeconds_->setSpecialValueText(tr("Immediately"));
    menuBarHideDelaySeconds_->setSuffix(tr(" s"));
    menuBarHideDelaySeconds_->setValue(preferences.menuBarHideDelaySeconds);
    menuBarHideDelaySeconds_->setToolTip(
        tr("Wait this many seconds after moving away before hiding the menu bar."));
    menuBarHideDelaySeconds_->setEnabled(!preferences.alwaysShowMenuBar);
    connect(keepMenuBarVisible_, &QCheckBox::toggled, this,
            [this](bool checked) { menuBarHideDelaySeconds_->setEnabled(!checked); });
    chromeOpacityPercent_ = new QSpinBox(viewPage);
    chromeOpacityPercent_->setObjectName(QStringLiteral("chromeOpacityPercent"));
    chromeOpacityPercent_->setRange(0, 100);
    chromeOpacityPercent_->setSuffix(tr("%"));
    chromeOpacityPercent_->setValue(preferences.chromeOpacityPercent);
    chromeOpacityPercent_->setToolTip(
        tr("Sets the background opacity of the title, menu, and status bars. "
           "100% is fully opaque; 0% is fully transparent."));
    imageOverlayOpacityPercent_ = new QSpinBox(viewPage);
    imageOverlayOpacityPercent_->setObjectName(QStringLiteral("imageOverlayOpacityPercent"));
    imageOverlayOpacityPercent_->setRange(0, 100);
    imageOverlayOpacityPercent_->setSuffix(tr("%"));
    imageOverlayOpacityPercent_->setValue(preferences.imageOverlayOpacityPercent);
    imageOverlayOpacityPercent_->setToolTip(
        tr("Sets the background opacity of the compact image counter and EXIF information box. "
           "100% is fully opaque; 0% is fully transparent."));
    hideTitleBarWithMenuBar_ =
        new QCheckBox(tr("Hide title bar when menu bar is hidden"), viewPage);
    hideTitleBarWithMenuBar_->setObjectName(QStringLiteral("hideTitleBarWithMenuBar"));
    hideTitleBarWithMenuBar_->setToolTip(
        tr("When menu-bar auto-hide is enabled, hide the title bar too and reveal both near the top of the window."));
    hideTitleBarWithMenuBar_->setChecked(preferences.hideTitleBarWithMenuBar);
    hideStatusBarWithMenuBar_ =
        new QCheckBox(tr("Hide status bar when menu bar is hidden"), viewPage);
    hideStatusBarWithMenuBar_->setObjectName(QStringLiteral("hideStatusBarWithMenuBar"));
    hideStatusBarWithMenuBar_->setToolTip(
        tr("Hide the bottom status bar while the menu bar is auto-hidden."));
    hideStatusBarWithMenuBar_->setChecked(preferences.hideStatusBarWithMenuBar);
    showCompactImageCounter_ =
        new QCheckBox(tr("Show compact image counter when status bar is hidden"), viewPage);
    showCompactImageCounter_->setObjectName(QStringLiteral("showCompactImageCounter"));
    showCompactImageCounter_->setToolTip(
        tr("Show only the current image and image count, for example 1/2."));
    showCompactImageCounter_->setChecked(preferences.showCompactImageCounter);
    compactCounterPosition_ = new QComboBox(viewPage);
    compactCounterPosition_->setObjectName(QStringLiteral("compactCounterPosition"));
    compactCounterPosition_->addItem(
        tr("Bottom left"), static_cast<int>(ketupaview::CompactCounterPosition::BottomLeft));
    compactCounterPosition_->addItem(
        tr("Bottom right"), static_cast<int>(ketupaview::CompactCounterPosition::BottomRight));
    compactCounterPosition_->addItem(
        tr("Top left"), static_cast<int>(ketupaview::CompactCounterPosition::TopLeft));
    compactCounterPosition_->addItem(
        tr("Top right"), static_cast<int>(ketupaview::CompactCounterPosition::TopRight));
    compactCounterPosition_->setCurrentIndex(compactCounterPosition_->findData(
        static_cast<int>(preferences.compactCounterPosition)));
    imageInformationPosition_ = new QComboBox(viewPage);
    imageInformationPosition_->setObjectName(QStringLiteral("imageInformationPosition"));
    imageInformationPosition_->addItem(
        tr("Top left"), static_cast<int>(ketupaview::ImageInformationPosition::TopLeft));
    imageInformationPosition_->addItem(
        tr("Top right"), static_cast<int>(ketupaview::ImageInformationPosition::TopRight));
    imageInformationPosition_->setCurrentIndex(imageInformationPosition_->findData(
        static_cast<int>(preferences.imageInformationPosition)));
    const auto updateCounterControls = [this] {
        showCompactImageCounter_->setEnabled(hideStatusBarWithMenuBar_->isChecked());
        compactCounterPosition_->setEnabled(hideStatusBarWithMenuBar_->isChecked() &&
                                             showCompactImageCounter_->isChecked());
    };
    connect(hideStatusBarWithMenuBar_, &QCheckBox::toggled, this,
            [updateCounterControls] { updateCounterControls(); });
    connect(showCompactImageCounter_, &QCheckBox::toggled, this,
            [updateCounterControls] { updateCounterControls(); });
    updateCounterControls();
    showStatusBar_ = new QCheckBox(tr("Show bottom image information"), viewPage);
    showStatusBar_->setChecked(preferences.showStatusBar);
    showImageInfo_ = new QCheckBox(tr("Show filename and image information"), viewPage);
    showImageInfo_->setChecked(preferences.showImageInformation);
    showZoomInfo_ = new QCheckBox(tr("Show zoom information"), viewPage);
    showZoomInfo_->setChecked(preferences.showZoomInformation);
    showTooltips_ = new QCheckBox(tr("Show tooltips"), viewPage);
    showTooltips_->setObjectName(QStringLiteral("showTooltips"));
    showTooltips_->setChecked(preferences.showTooltips);
    moveWindowByDraggingImage_ =
        new QCheckBox(tr("Drag to move window instead of panning the image"), viewPage);
    moveWindowByDraggingImage_->setObjectName(QStringLiteral("moveWindowByDraggingImage"));
    moveWindowByDraggingImage_->setChecked(preferences.moveWindowByDraggingImage);
    enableImagePanningAfterZoom_ = new QCheckBox(
        tr("Enable image panning when image zoom is used"), viewPage);
    enableImagePanningAfterZoom_->setObjectName(QStringLiteral("enableImagePanningAfterZoom"));
    enableImagePanningAfterZoom_->setChecked(preferences.enableImagePanningAfterZoom);
    enableImagePanningAfterZoom_->setEnabled(preferences.moveWindowByDraggingImage);
    connect(moveWindowByDraggingImage_, &QCheckBox::toggled,
            enableImagePanningAfterZoom_, &QWidget::setEnabled);
    useCustomCanvasBackgroundColor_ =
        new QCheckBox(tr("Use a custom image canvas background color"), viewPage);
    useCustomCanvasBackgroundColor_->setObjectName(
        QStringLiteral("useCustomCanvasBackgroundColor"));
    useCustomCanvasBackgroundColor_->setChecked(preferences.useCustomCanvasBackgroundColor);
    backgroundColor_ = new QLineEdit(preferences.backgroundColor, viewPage);
    backgroundColor_->setObjectName(QStringLiteral("canvasBackgroundColor"));
    backgroundColor_->setEnabled(preferences.useCustomCanvasBackgroundColor);
    connect(useCustomCanvasBackgroundColor_, &QCheckBox::toggled,
            backgroundColor_, &QWidget::setEnabled);
    viewForm->addRow(tr("Appearance"), appearanceMode_);
    viewForm->addRow(borderless_);
    viewForm->addRow(showWindowBorder_);
    viewForm->addRow(showBorderWhenUnfocused_);
    viewForm->addRow(blendBorderIntoWindowWhenUnfocused_);
    viewForm->addRow(tr("Window border width"), windowBorderWidth_);
    viewForm->addRow(tr("Window border color (name or #RRGGBB)"), windowBorderColor_);
    viewForm->addRow(keepMenuBarVisible_);
    viewForm->addRow(tr("Delay before hiding the menubar"), menuBarHideDelaySeconds_);
    viewForm->addRow(tr("Image overlay opacity"), imageOverlayOpacityPercent_);
    viewForm->addRow(tr("Chrome background opacity"), chromeOpacityPercent_);
    viewForm->addRow(hideTitleBarWithMenuBar_);
    viewForm->addRow(hideStatusBarWithMenuBar_);
    viewForm->addRow(showCompactImageCounter_);
    viewForm->addRow(tr("Compact counter position"), compactCounterPosition_);
    viewForm->addRow(tr("Information overlay position"), imageInformationPosition_);
    viewForm->addRow(showStatusBar_);
    viewForm->addRow(showImageInfo_);
    viewForm->addRow(showZoomInfo_);
    viewForm->addRow(showTooltips_);
    viewForm->addRow(moveWindowByDraggingImage_);
    viewForm->addRow(enableImagePanningAfterZoom_);
    viewForm->addRow(useCustomCanvasBackgroundColor_);
    viewForm->addRow(tr("Image canvas color (name or #RRGGBB)"), backgroundColor_);
    tabs_->addTab(viewPage, tr("View"));
}

void PreferencesDialog::createMediaControlsPage(
    const ketupaview::ViewerPreferences &preferences)
{
    auto *controlsPage = new QWidget(tabs_);
    auto *controlsForm = new QFormLayout(controlsPage);

    showNavigationControls_ =
        new QCheckBox(tr("Show navigation controls"), controlsPage);
    showNavigationControls_->setObjectName(QStringLiteral("showNavigationControls"));
    showNavigationControls_->setChecked(preferences.showNavigationControls);
    showNavigationControls_->setToolTip(
        tr("Show or hide the shared navigation panel and image sequence slider."));

    navigationControlHideDelaySeconds_ = new QSpinBox(controlsPage);
    navigationControlHideDelaySeconds_->setObjectName(
        QStringLiteral("navigationControlHideDelaySeconds"));
    navigationControlHideDelaySeconds_->setRange(
        0, ketupaview::MaximumNavigationControlHideDelaySeconds);
    navigationControlHideDelaySeconds_->setSpecialValueText(tr("Immediately"));
    navigationControlHideDelaySeconds_->setSuffix(tr(" s"));
    navigationControlHideDelaySeconds_->setValue(
        preferences.navigationControlHideDelaySeconds);
    navigationControlHideDelaySeconds_->setToolTip(
        tr("How long the pointer must remain outside both controls before they hide when unlocked."));

    mediaControlOpacityPercent_ = new QSpinBox(controlsPage);
    mediaControlOpacityPercent_->setObjectName(QStringLiteral("mediaControlOpacityPercent"));
    mediaControlOpacityPercent_->setRange(0, 100);
    mediaControlOpacityPercent_->setSuffix(tr("%"));
    mediaControlOpacityPercent_->setValue(preferences.mediaControlOpacityPercent);
    mediaControlOpacityPercent_->setToolTip(
        tr("Opacity shared by the navigation controls and image sequence slider."));

    enableNotifications_ = new QCheckBox(tr("Enable notifications"), controlsPage);
    enableNotifications_->setObjectName(QStringLiteral("enableNotifications"));
    enableNotifications_->setChecked(preferences.enableNotifications);
    notificationOpacityPercent_ = new QSpinBox(controlsPage);
    notificationOpacityPercent_->setObjectName(QStringLiteral("notificationOpacityPercent"));
    notificationOpacityPercent_->setRange(0, 100);
    notificationOpacityPercent_->setSuffix(tr("%"));
    notificationOpacityPercent_->setValue(preferences.notificationOpacityPercent);
    notificationOpacityPercent_->setToolTip(
        tr("Sets the notification background opacity; the text remains fully opaque."));

    const auto updateMediaControlOptions = [this] {
        const bool enabled = showNavigationControls_->isChecked();
        navigationControlHideDelaySeconds_->setEnabled(enabled);
        mediaControlOpacityPercent_->setEnabled(enabled);
    };
    connect(showNavigationControls_, &QCheckBox::toggled, this,
            [updateMediaControlOptions] { updateMediaControlOptions(); });
    connect(enableNotifications_, &QCheckBox::toggled, notificationOpacityPercent_,
            &QWidget::setEnabled);

    controlsForm->addRow(showNavigationControls_);
    controlsForm->addRow(tr("Delay before hiding both controls if unlocked"),
                         navigationControlHideDelaySeconds_);
    controlsForm->addRow(tr("Media control opacity"), mediaControlOpacityPercent_);
    controlsForm->addRow(enableNotifications_);
    controlsForm->addRow(tr("Notification opacity"), notificationOpacityPercent_);
    notificationOpacityPercent_->setEnabled(preferences.enableNotifications);
    updateMediaControlOptions();
    tabs_->addTab(controlsPage, tr("Media Controls"));
}

void PreferencesDialog::createKeyboardPage()
{
    auto *keyboardPage = new QWidget(tabs_);
    auto *keyboardLayout = new QVBoxLayout(keyboardPage);
    keyboardTable_ = new QTableWidget(keyboardPage);
    keyboardTable_->setColumnCount(2);
    keyboardTable_->setHorizontalHeaderLabels({tr("Action"), tr("Shortcut")});
    keyboardTable_->horizontalHeader()->setStretchLastSection(true);
    keyboardTable_->verticalHeader()->hide();
    populateKeyboardTable();
    keyboardLayout->addWidget(keyboardTable_);
    keyboardConflict_ = new QLabel(keyboardPage);
    keyboardConflict_->setStyleSheet(QStringLiteral("color: #b00020"));
    keyboardLayout->addWidget(keyboardConflict_);
    tabs_->addTab(keyboardPage, tr("Keyboard"));
}

void PreferencesDialog::createSlideshowPage(const ketupaview::ViewerPreferences &preferences)
{
    slideshowPage_ = new SlideshowPreferencesPage(preferences, tabs_);
    tabs_->addTab(slideshowPage_, tr("Slideshow"));
}

void PreferencesDialog::createMousePage()
{
    auto *mousePage = new QWidget(tabs_);
    auto *mouseLayout = new QVBoxLayout(mousePage);
    auto *mouseNote = new QLabel(
        tr("Back/Forward use Qt's standard BackButton/ForwardButton events. Physical X/Y labels can vary by device."),
        mousePage);
    mouseNote->setWordWrap(true);
    mouseLayout->addWidget(mouseNote);
    mouseTable_ = new QTableWidget(mousePage);
    mouseTable_->setColumnCount(2);
    mouseTable_->setHorizontalHeaderLabels({tr("Mouse input"), tr("Action")});
    mouseTable_->horizontalHeader()->setStretchLastSection(true);
    mouseTable_->verticalHeader()->hide();
    populateMouseTable();
    mouseLayout->addWidget(mouseTable_);
    tabs_->addTab(mousePage, tr("Mouse"));
}

void PreferencesDialog::createImageProcessingPage(const ketupaview::ViewerPreferences &preferences)
{
    auto *imagePage = new QWidget(tabs_);
    auto *imageForm = new QFormLayout(imagePage);
    autoOrientation_ = new QCheckBox(tr("Apply EXIF orientation automatically"), imagePage);
    autoOrientation_->setChecked(preferences.autoOrientation);
    imageScalingMode_ = new QComboBox(imagePage);
    imageScalingMode_->setObjectName(QStringLiteral("imageScalingMode"));
    imageScalingMode_->addItem(tr("Fast (nearest neighbor)"),
                               static_cast<int>(ketupaview::ImageScalingMode::Fast));
    imageScalingMode_->addItem(tr("Smooth"),
                               static_cast<int>(ketupaview::ImageScalingMode::Smooth));
    imageScalingMode_->addItem(tr("High quality"),
                               static_cast<int>(ketupaview::ImageScalingMode::HighQuality));
    imageScalingMode_->setCurrentIndex(
        imageScalingMode_->findData(static_cast<int>(preferences.imageScalingMode)));
    archiveImageEntryLimitMiB_ = new QSpinBox(imagePage);
    archiveImageEntryLimitMiB_->setObjectName(QStringLiteral("archiveImageEntryLimitMiB"));
    archiveImageEntryLimitMiB_->setRange(
        0, ketupaview::MaximumArchiveImageEntryLimitMiB);
    archiveImageEntryLimitMiB_->setSpecialValueText(tr("Unlimited"));
    archiveImageEntryLimitMiB_->setSuffix(tr(" MiB"));
    archiveImageEntryLimitMiB_->setValue(preferences.archiveImageEntryLimitMiB);
    archiveImageEntryLimitMiB_->setToolTip(
        tr("Maximum uncompressed size of one image read from an archive. Unlimited may use "
           "substantial memory for very large entries."));
    advancedCacheSizeControls_ = new QCheckBox(
        tr("Enable advanced cache size controls"), imagePage);
    advancedCacheSizeControls_->setObjectName(QStringLiteral("advancedCacheSizeControls"));
    advancedCacheSizeControls_->setChecked(preferences.advancedCacheSizeControls);
    advancedCacheSizeControls_->setToolTip(
        tr("Set each cache limit separately instead of dividing the overall cache budget."));
    overallCacheBudgetMiB_ = new QSpinBox(imagePage);
    overallCacheBudgetMiB_->setObjectName(QStringLiteral("overallCacheBudgetMiB"));
    overallCacheBudgetMiB_->setRange(0, ketupaview::MaximumOverallCacheBudgetMiB);
    overallCacheBudgetMiB_->setSpecialValueText(tr("Disabled"));
    overallCacheBudgetMiB_->setSuffix(tr(" MiB"));
    overallCacheBudgetMiB_->setValue(preferences.overallCacheBudgetMiB);
    overallCacheBudgetMiB_->setToolTip(
        tr("Combined budget for decoded images, scaled images, and folder/archive listings. "
           "This does not limit temporary decoding memory or the image and scaled frame currently "
           "being viewed."));
    const auto allocations = ketupaview::imageCacheAllocationsMiBForOverallBudget(
        preferences.overallCacheBudgetMiB);
    decodedImageCacheMiB_ = new QSpinBox(imagePage);
    decodedImageCacheMiB_->setObjectName(QStringLiteral("decodedImageCacheMiB"));
    decodedImageCacheMiB_->setRange(0, ketupaview::MaximumOverallCacheBudgetMiB);
    decodedImageCacheMiB_->setSpecialValueText(tr("Disabled"));
    decodedImageCacheMiB_->setSuffix(tr(" MiB"));
    decodedImageCacheMiB_->setToolTip(tr("Maximum retained decoded image pixel data."));
    decodedImageCacheMiB_->setValue(preferences.advancedCacheSizeControls
                                        ? preferences.decodedImageCacheMiB
                                        : allocations.decodedImages);
    scaledImageCacheMiB_ = new QSpinBox(imagePage);
    scaledImageCacheMiB_->setObjectName(QStringLiteral("scaledImageCacheMiB"));
    scaledImageCacheMiB_->setRange(0, ketupaview::MaximumOverallCacheBudgetMiB);
    scaledImageCacheMiB_->setSpecialValueText(tr("Disabled"));
    scaledImageCacheMiB_->setSuffix(tr(" MiB"));
    scaledImageCacheMiB_->setToolTip(tr("Maximum retained high-quality scaled image data."));
    scaledImageCacheMiB_->setValue(preferences.advancedCacheSizeControls
                                       ? preferences.scaledImageCacheMiB
                                       : allocations.scaledImages);
    collectionListingCacheMiB_ = new QSpinBox(imagePage);
    collectionListingCacheMiB_->setObjectName(QStringLiteral("collectionListingCacheMiB"));
    collectionListingCacheMiB_->setRange(0, ketupaview::MaximumOverallCacheBudgetMiB);
    collectionListingCacheMiB_->setSpecialValueText(tr("Disabled"));
    collectionListingCacheMiB_->setSuffix(tr(" MiB"));
    collectionListingCacheMiB_->setToolTip(
        tr("Estimated maximum retained folder and archive image listings."));
    collectionListingCacheMiB_->setValue(preferences.advancedCacheSizeControls
                                             ? preferences.collectionListingCacheMiB
                                             : allocations.collectionListings);
    connect(advancedCacheSizeControls_, &QCheckBox::toggled, this, [this](bool enabled) {
        if (!enabled) {
            // Save manual values before the disabled fields start showing the
            // allocation derived from the overall budget.
            result_.decodedImageCacheMiB = decodedImageCacheMiB_->value();
            result_.scaledImageCacheMiB = scaledImageCacheMiB_->value();
            result_.collectionListingCacheMiB = collectionListingCacheMiB_->value();
            const auto allocations = ketupaview::imageCacheAllocationsMiBForOverallBudget(
                overallCacheBudgetMiB_->value());
            decodedImageCacheMiB_->setValue(allocations.decodedImages);
            scaledImageCacheMiB_->setValue(allocations.scaledImages);
            collectionListingCacheMiB_->setValue(allocations.collectionListings);
        } else {
            decodedImageCacheMiB_->setValue(result_.decodedImageCacheMiB);
            scaledImageCacheMiB_->setValue(result_.scaledImageCacheMiB);
            collectionListingCacheMiB_->setValue(result_.collectionListingCacheMiB);
        }
        updateCacheBudgetControls();
    });
    connect(overallCacheBudgetMiB_, &QSpinBox::valueChanged, this, [this](int) {
        if (!advancedCacheSizeControls_->isChecked()) {
            const auto updated = ketupaview::imageCacheAllocationsMiBForOverallBudget(
                overallCacheBudgetMiB_->value());
            decodedImageCacheMiB_->setValue(updated.decodedImages);
            scaledImageCacheMiB_->setValue(updated.scaledImages);
            collectionListingCacheMiB_->setValue(updated.collectionListings);
        }
    });
    imageForm->addRow(autoOrientation_);
    imageForm->addRow(tr("Image scaling"), imageScalingMode_);
    imageForm->addRow(tr("Maximum archive image size"), archiveImageEntryLimitMiB_);
    imageForm->addRow(advancedCacheSizeControls_);
    imageForm->addRow(tr("Overall cache budget"), overallCacheBudgetMiB_);
    imageForm->addRow(tr("Decoded image cache"), decodedImageCacheMiB_);
    imageForm->addRow(tr("Scaled image cache"), scaledImageCacheMiB_);
    imageForm->addRow(tr("Folder/archive listing cache"), collectionListingCacheMiB_);
    updateCacheBudgetControls();
    tabs_->addTab(imagePage, tr("Image Processing"));
}

void PreferencesDialog::updateCacheBudgetControls()
{
    const bool advanced = advancedCacheSizeControls_->isChecked();
    overallCacheBudgetMiB_->setEnabled(!advanced);
    decodedImageCacheMiB_->setEnabled(advanced);
    scaledImageCacheMiB_->setEnabled(advanced);
    collectionListingCacheMiB_->setEnabled(advanced);
}

ketupaview::ViewerPreferences PreferencesDialog::preferences() const
{
    return result_;
}

void PreferencesDialog::populateKeyboardTable()
{
    const QStringList additionalIds{
        QStringLiteral("openImageAction"), QStringLiteral("openFolderAction"),
        QStringLiteral("openNewInstanceAction"),
        QStringLiteral("closeCurrentSourceAction"),
        QStringLiteral("deleteCurrentFileAction"),
        QStringLiteral("preferencesAction"), QStringLiteral("showExifInformationAction"),
        QStringLiteral("previousPageAction"), QStringLiteral("nextPageAction"),
        QStringLiteral("previousCollectionAction"), QStringLiteral("nextCollectionAction"),
        QStringLiteral("fitWindowAction"), QStringLiteral("fitWidthAction"),
        QStringLiteral("actualSizeAction"), QStringLiteral("zoomInAction"),
        QStringLiteral("zoomOutAction"), QStringLiteral("rotateClockwiseAction"),
        QStringLiteral("rotateCounterClockwiseAction"), QStringLiteral("flipHorizontalAction"),
        QStringLiteral("flipVerticalAction"), QStringLiteral("toggleFullscreenAction"),
        QStringLiteral("leaveFullscreenAction"),
        QStringLiteral("slideshowStopAction"),
    };
    QStringList actionIds = additionalIds;
    for (int interval = 1; interval <= 9; ++interval) {
        actionIds.push_back(QStringLiteral("slideshowInterval%1Action").arg(interval));
    }
    keyboardActionIds_.clear();
    keyboardEditors_.clear();
    keyboardTable_->setRowCount(actionIds.size());
    for (int row = 0; row < actionIds.size(); ++row) {
        const QString id = actionIds.at(row);
        keyboardActionIds_.push_back(id);
        keyboardTable_->setItem(row, 0, new QTableWidgetItem(ketupaview::commandName(id)));
        auto *editor = new QKeySequenceEdit(
            QKeySequence(result_.keyboardShortcuts.value(id), QKeySequence::PortableText),
            keyboardTable_);
        editor->setObjectName(id + QStringLiteral("ShortcutEditor"));
        keyboardEditors_.push_back(editor);
        keyboardTable_->setCellWidget(row, 1, editor);
    }
}

void PreferencesDialog::populateMouseTable()
{
    const QList<MouseAction> actions{
        MouseAction::None, MouseAction::Pan, MouseAction::OpenImage, MouseAction::OpenFolder,
        MouseAction::PreviousPage, MouseAction::NextPage, MouseAction::PreviousCollection,
        MouseAction::NextCollection, MouseAction::ZoomIn, MouseAction::ZoomOut,
        MouseAction::FitToWindow, MouseAction::FitToWidth, MouseAction::ActualSize,
        MouseAction::ToggleFullscreen, MouseAction::RotateClockwise,
        MouseAction::RotateCounterClockwise, MouseAction::FlipHorizontal, MouseAction::FlipVertical,
    };
    const QList<MouseInput> inputs = mouseInputs();
    mouseEditors_.clear();
    mouseTable_->setRowCount(inputs.size());
    for (int row = 0; row < inputs.size(); ++row) {
        const MouseInput input = inputs.at(row);
        mouseTable_->setItem(row, 0, new QTableWidgetItem(ketupaview::mouseInputName(input)));
        auto *combo = new QComboBox(mouseTable_);
        combo->setObjectName(QStringLiteral("mouseAction_%1").arg(static_cast<int>(input)));
        for (const MouseAction action : actions) {
            combo->addItem(ketupaview::mouseActionName(action), static_cast<int>(action));
        }
        const int selected = combo->findData(static_cast<int>(
            ketupaview::mouseAction(result_, input)));
        combo->setCurrentIndex(selected < 0 ? 0 : selected);
        mouseEditors_.push_back(combo);
        mouseTable_->setCellWidget(row, 1, combo);
    }
}

void PreferencesDialog::restoreDefaults()
{
    result_ = ketupaview::ViewerPreferences::defaults();
    rememberDirectory_->setChecked(result_.rememberLastDirectory);
    rememberCollectionPosition_->setChecked(result_.rememberCollectionPosition);
    alwaysOnTop_->setChecked(result_.alwaysOnTop);
    language_->setCurrentIndex(language_->findData(result_.language));
    escapeBehavior_->setCurrentIndex(escapeBehavior_->findData(static_cast<int>(result_.escapeBehavior)));
    folderPageBoundary_->setCurrentIndex(
        folderPageBoundary_->findData(static_cast<int>(result_.folderPageBoundary)));
    archivePageBoundary_->setCurrentIndex(
        archivePageBoundary_->findData(static_cast<int>(result_.archivePageBoundary)));
    collectionBoundary_->setCurrentIndex(
        collectionBoundary_->findData(static_cast<int>(result_.collectionBoundary)));
    borderless_->setChecked(result_.borderlessWindow);
    showWindowBorder_->setChecked(result_.showWindowBorder);
    showBorderWhenUnfocused_->setChecked(result_.showBorderWhenUnfocused);
    blendBorderIntoWindowWhenUnfocused_->setChecked(
        result_.blendBorderIntoWindowWhenUnfocused);
    windowBorderWidth_->setValue(result_.windowBorderWidth);
    windowBorderColor_->setText(result_.windowBorderColor);
    keepMenuBarVisible_->setChecked(result_.alwaysShowMenuBar);
    menuBarHideDelaySeconds_->setValue(result_.menuBarHideDelaySeconds);
    chromeOpacityPercent_->setValue(result_.chromeOpacityPercent);
    imageOverlayOpacityPercent_->setValue(result_.imageOverlayOpacityPercent);
    showNavigationControls_->setChecked(result_.showNavigationControls);
    navigationControlHideDelaySeconds_->setValue(
        result_.navigationControlHideDelaySeconds);
    mediaControlOpacityPercent_->setValue(result_.mediaControlOpacityPercent);
    enableNotifications_->setChecked(result_.enableNotifications);
    notificationOpacityPercent_->setValue(result_.notificationOpacityPercent);
    notificationOpacityPercent_->setEnabled(result_.enableNotifications);
    navigationControlHideDelaySeconds_->setEnabled(result_.showNavigationControls);
    mediaControlOpacityPercent_->setEnabled(result_.showNavigationControls);
    hideTitleBarWithMenuBar_->setChecked(result_.hideTitleBarWithMenuBar);
    hideStatusBarWithMenuBar_->setChecked(result_.hideStatusBarWithMenuBar);
    showCompactImageCounter_->setChecked(result_.showCompactImageCounter);
    compactCounterPosition_->setCurrentIndex(compactCounterPosition_->findData(
        static_cast<int>(result_.compactCounterPosition)));
    imageInformationPosition_->setCurrentIndex(imageInformationPosition_->findData(
        static_cast<int>(result_.imageInformationPosition)));
    showBorderWhenUnfocused_->setEnabled(result_.showWindowBorder);
    blendBorderIntoWindowWhenUnfocused_->setEnabled(result_.showWindowBorder);
    windowBorderWidth_->setEnabled(result_.showWindowBorder);
    windowBorderColor_->setEnabled(result_.showWindowBorder);
    showStatusBar_->setChecked(result_.showStatusBar);
    showImageInfo_->setChecked(result_.showImageInformation);
    showZoomInfo_->setChecked(result_.showZoomInformation);
    showTooltips_->setChecked(result_.showTooltips);
    moveWindowByDraggingImage_->setChecked(result_.moveWindowByDraggingImage);
    enableImagePanningAfterZoom_->setChecked(result_.enableImagePanningAfterZoom);
    enableImagePanningAfterZoom_->setEnabled(result_.moveWindowByDraggingImage);
    appearanceMode_->setCurrentIndex(
        appearanceMode_->findData(static_cast<int>(result_.appearanceMode)));
    useCustomCanvasBackgroundColor_->setChecked(
        result_.useCustomCanvasBackgroundColor);
    backgroundColor_->setText(result_.backgroundColor);
    backgroundColor_->setEnabled(result_.useCustomCanvasBackgroundColor);
    autoOrientation_->setChecked(result_.autoOrientation);
    imageScalingMode_->setCurrentIndex(
        imageScalingMode_->findData(static_cast<int>(result_.imageScalingMode)));
    archiveImageEntryLimitMiB_->setValue(result_.archiveImageEntryLimitMiB);
    overallCacheBudgetMiB_->setValue(result_.overallCacheBudgetMiB);
    decodedImageCacheMiB_->setValue(result_.decodedImageCacheMiB);
    scaledImageCacheMiB_->setValue(result_.scaledImageCacheMiB);
    collectionListingCacheMiB_->setValue(result_.collectionListingCacheMiB);
    advancedCacheSizeControls_->setChecked(result_.advancedCacheSizeControls);
    if (!result_.advancedCacheSizeControls) {
        const auto allocations = ketupaview::imageCacheAllocationsMiBForOverallBudget(
            result_.overallCacheBudgetMiB);
        decodedImageCacheMiB_->setValue(allocations.decodedImages);
        scaledImageCacheMiB_->setValue(allocations.scaledImages);
        collectionListingCacheMiB_->setValue(allocations.collectionListings);
    }
    updateCacheBudgetControls();
    overallCacheBudgetMiB_->setValue(result_.overallCacheBudgetMiB);
    slideshowPage_->setPreferences(result_);
    populateKeyboardTable();
    populateMouseTable();
    keyboardConflict_->clear();
}

bool PreferencesDialog::keyboardBindingsValid()
{
    QSet<QString> assigned;
    for (const QKeySequenceEdit *editor : keyboardEditors_) {
        const QString sequence = editor->keySequence().toString(QKeySequence::PortableText);
        if (sequence.isEmpty()) {
            continue;
        }
        if (assigned.contains(sequence)) {
            keyboardConflict_->setText(tr("Shortcut conflict: %1 is assigned more than once.")
                                          .arg(sequence));
            return false;
        }
        assigned.insert(sequence);
    }
    keyboardConflict_->clear();
    return true;
}

void PreferencesDialog::acceptIfValid()
{
    if (!keyboardBindingsValid()) {
        tabs_->setCurrentIndex(tabs_->indexOf(keyboardTable_->parentWidget()));
        return;
    }
    if (osIntegrationPage_ != nullptr && !osIntegrationPage_->applyChanges()) {
        tabs_->setCurrentWidget(osIntegrationPage_);
        return;
    }
    ketupaview::ViewerPreferences updated = result_;
    updated.rememberLastDirectory = rememberDirectory_->isChecked();
    updated.rememberCollectionPosition = rememberCollectionPosition_->isChecked();
    updated.alwaysOnTop = alwaysOnTop_->isChecked();
    updated.language = language_->currentData().toString();
    updated.escapeBehavior = static_cast<ketupaview::EscapeBehavior>(
        escapeBehavior_->currentData().toInt());
    updated.folderPageBoundary = static_cast<ketupaview::NavigationBoundary>(
        folderPageBoundary_->currentData().toInt());
    updated.archivePageBoundary = static_cast<ketupaview::NavigationBoundary>(
        archivePageBoundary_->currentData().toInt());
    updated.collectionBoundary =
        static_cast<ketupaview::NavigationBoundary>(collectionBoundary_->currentData().toInt());
    updated.borderlessWindow = borderless_->isChecked();
    updated.showWindowBorder = showWindowBorder_->isChecked();
    updated.showBorderWhenUnfocused = showBorderWhenUnfocused_->isChecked();
    updated.blendBorderIntoWindowWhenUnfocused =
        blendBorderIntoWindowWhenUnfocused_->isChecked();
    updated.windowBorderWidth = windowBorderWidth_->value();
    updated.windowBorderColor = windowBorderColor_->text();
    updated.alwaysShowMenuBar = keepMenuBarVisible_->isChecked();
    updated.menuBarHideDelaySeconds = menuBarHideDelaySeconds_->value();
    updated.chromeOpacityPercent = chromeOpacityPercent_->value();
    updated.imageOverlayOpacityPercent = imageOverlayOpacityPercent_->value();
    updated.showNavigationControls = showNavigationControls_->isChecked();
    updated.navigationControlHideDelaySeconds = navigationControlHideDelaySeconds_->value();
    updated.mediaControlOpacityPercent = mediaControlOpacityPercent_->value();
    updated.enableNotifications = enableNotifications_->isChecked();
    updated.notificationOpacityPercent = notificationOpacityPercent_->value();
    updated.hideTitleBarWithMenuBar = hideTitleBarWithMenuBar_->isChecked();
    updated.hideStatusBarWithMenuBar = hideStatusBarWithMenuBar_->isChecked();
    updated.showCompactImageCounter = showCompactImageCounter_->isChecked();
    updated.compactCounterPosition = static_cast<ketupaview::CompactCounterPosition>(
        compactCounterPosition_->currentData().toInt());
    updated.imageInformationPosition = static_cast<ketupaview::ImageInformationPosition>(
        imageInformationPosition_->currentData().toInt());
    updated.showStatusBar = showStatusBar_->isChecked();
    updated.showImageInformation = showImageInfo_->isChecked();
    updated.showZoomInformation = showZoomInfo_->isChecked();
    updated.showTooltips = showTooltips_->isChecked();
    updated.moveWindowByDraggingImage = moveWindowByDraggingImage_->isChecked();
    updated.enableImagePanningAfterZoom = enableImagePanningAfterZoom_->isChecked();
    updated.appearanceMode = static_cast<ketupaview::AppearanceMode>(
        appearanceMode_->currentData().toInt());
    updated.useCustomCanvasBackgroundColor =
        useCustomCanvasBackgroundColor_->isChecked();
    updated.backgroundColor = backgroundColor_->text();
    updated.autoOrientation = autoOrientation_->isChecked();
    updated.imageScalingMode = static_cast<ketupaview::ImageScalingMode>(
        imageScalingMode_->currentData().toInt());
    updated.archiveImageEntryLimitMiB = archiveImageEntryLimitMiB_->value();
    updated.advancedCacheSizeControls = advancedCacheSizeControls_->isChecked();
    updated.overallCacheBudgetMiB = overallCacheBudgetMiB_->value();
    if (updated.advancedCacheSizeControls) {
        updated.decodedImageCacheMiB = decodedImageCacheMiB_->value();
        updated.scaledImageCacheMiB = scaledImageCacheMiB_->value();
        updated.collectionListingCacheMiB = collectionListingCacheMiB_->value();
    }
    updated.overallCacheBudgetMiB = overallCacheBudgetMiB_->value();
    slideshowPage_->applyTo(updated);
    for (std::size_t row = 0; row < keyboardActionIds_.size(); ++row) {
        updated.keyboardShortcuts[keyboardActionIds_[row]] =
            keyboardEditors_[row]->keySequence().toString(QKeySequence::PortableText);
    }
    const QList<MouseInput> inputs = mouseInputs();
    for (std::size_t row = 0; row < mouseEditors_.size(); ++row) {
        updated.mouseActions[static_cast<int>(inputs.at(static_cast<qsizetype>(row)))] =
            static_cast<MouseAction>(mouseEditors_[row]->currentData().toInt());
    }
    result_ = std::move(updated);
    accept();
}
