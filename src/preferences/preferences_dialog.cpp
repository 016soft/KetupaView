#include "preferences_dialog.h"

#include "diagnostics_preferences_page.h"
#include "image_processing_page.h"
#include "keyboard_bindings_page.h"
#include "media_controls_preferences_page.h"
#include "mouse_bindings_page.h"
#include "slideshow_preferences_page.h"
#include "theme_selector.h"
#include "os_integration_page.h"
#include "preferences_page_navigator.h"
#include "video_preferences_page.h"
#include "thumbnails_preferences_page.h"
#include "theme/application_theme.h"

#include "core/supported_languages.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScreen>
#include <QSpinBox>
#include <QVBoxLayout>

#include <algorithm>

namespace {

QFormLayout *createPreferencesForm(QWidget *page)
{
    auto *form = new QFormLayout(page);
    form->setLabelAlignment(Qt::AlignLeft);
    return form;
}

} // namespace

PreferencesDialog::PreferencesDialog(const ketupaview::ViewerPreferences &preferences,
                                     QWidget *parent, QString themeFile,
                                     QString logFilePath,
                                     RememberedPositionsAccess rememberedPositions,
                                     AutomaticUpdateChecksAccess updateChecks,
                                     ketupaview::ui::ThumbnailCacheAccess thumbnailCache)
    : QDialog(parent)
    , result_(preferences)
    , updateChecks_(std::move(updateChecks))
{
    setObjectName(QStringLiteral("ketupaviewPreferencesDialog"));
    setWindowTitle(tr("Preferences"));
    auto *layout = new QVBoxLayout(this);
    pages_ = new PreferencesPageNavigator(this);
    layout->addWidget(pages_);

    createGeneralPage(preferences, std::move(rememberedPositions));
    createViewPage(preferences, themeFile);
    createMediaControlsPage(preferences);
    createSlideshowPage(preferences);
    createKeyboardPage();
    createMousePage();
    createImageProcessingPage(preferences);
    createVideoPage(preferences);
    createThumbnailsPage(preferences, std::move(thumbnailCache));
    // OS Integration stays last; it applies its changes on its own.
    createDiagnosticsPage(preferences, logFilePath);
    createOsIntegrationPage(preferences);

    buttons_ = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    QPushButton *restore = buttons_->addButton(tr("Restore defaults"), QDialogButtonBox::ResetRole);
    connect(restore, &QPushButton::clicked, this, &PreferencesDialog::restoreDefaults);
    connect(buttons_, &QDialogButtonBox::accepted, this, &PreferencesDialog::acceptIfValid);
    connect(buttons_, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons_);
    connect(osIntegrationPage_, &OsIntegrationPage::applyingChanged, buttons_,
            &QWidget::setDisabled);

    // A dialog opens on its parent's screen; Wayland gives no position, but
    // the screen's free area is known.
    const QScreen *screen = parent != nullptr ? parent->screen() : this->screen();
    if (screen != nullptr) {
        fitToAvailableArea(screen->availableGeometry().size());
    }
}

void PreferencesDialog::fitToAvailableArea(const QSize &availableArea)
{
    // The size used before pages could scroll; it stays the smallest
    // opening size wherever it fits.
    constexpr QSize DefaultSize(880, 560);
    // Room for the window frame and title bar, which a Wayland client cannot
    // measure before the window is shown, and for the desktop around it.
    const QSize limit = availableArea * 0.9;
    // Measure with the style applied: some styles (Windows 11) change
    // control sizes when they polish them, which otherwise happens at show.
    ensurePolished();
    layout()->activate();
    const QMargins margins = layout()->contentsMargins();
    const QSize buttons =
        findChild<QDialogButtonBox *>(QString(), Qt::FindDirectChildrenOnly)->sizeHint();
    const QSize pages = pages_->unscrolledSizeHint();
    const QSize natural(margins.left() + std::max(pages.width(), buttons.width()) + margins.right(),
                        margins.top() + pages.height() + layout()->spacing() + buttons.height() +
                            margins.bottom());
    resize(natural.expandedTo(DefaultSize).boundedTo(limit).expandedTo(minimumSizeHint()));
}

void PreferencesDialog::createOsIntegrationPage(const ketupaview::ViewerPreferences &preferences)
{
    osIntegrationPage_ = new OsIntegrationPage(preferences, pages_);
    pages_->addPage(osIntegrationPage_, tr("OS Integration"));
    // OS changes apply in the background. Meanwhile the dialog can neither be
    // accepted again nor closed (reject()); then it closes or shows the error.
    // Accepting validates again: other pages stayed editable meanwhile.
    connect(osIntegrationPage_, &OsIntegrationPage::changesApplied, this,
            &PreferencesDialog::acceptIfValid);
    connect(osIntegrationPage_, &OsIntegrationPage::needsAttention, this,
            [this] { pages_->setCurrentPage(osIntegrationPage_); });
}

void PreferencesDialog::reject()
{
    // Cancel, Escape, the close button: stay open to report a running apply.
    if (osIntegrationPage_ == nullptr || !osIntegrationPage_->isApplying()) {
        QDialog::reject();
    }
}

void PreferencesDialog::createDiagnosticsPage(const ketupaview::ViewerPreferences &preferences,
                                              const QString &logFilePath)
{
    diagnosticsPage_ = new DiagnosticsPreferencesPage(preferences, logFilePath, pages_);
    pages_->addPage(diagnosticsPage_, tr("Diagnostics"));
}

void PreferencesDialog::createGeneralPage(const ketupaview::ViewerPreferences &preferences,
                                          RememberedPositionsAccess rememberedPositions)
{
    auto *generalPage = new QWidget(pages_);
    auto *generalForm = createPreferencesForm(generalPage);
    rememberDirectory_ = new QCheckBox(tr("Remember the last opened directory"), generalPage);
    rememberDirectory_->setChecked(preferences.rememberLastDirectory);
    rememberCollectionPosition_ = new QCheckBox(
        tr("Remember the last image when switching folders or archives"), generalPage);
    rememberCollectionPosition_->setObjectName(QStringLiteral("rememberCollectionPosition"));
    rememberCollectionPosition_->setToolTip(
        tr("When revisiting a folder or archive, reopen the image you last viewed there."));
    rememberCollectionPosition_->setChecked(preferences.rememberCollectionPosition);
    rememberedPositions_ = new RememberedPositionsControls(
        rememberCollectionPosition_, preferences.rememberedPositionLimit,
        std::move(rememberedPositions), generalPage);
    alwaysOnTop_ = new QCheckBox(tr("Keep KetupaView above other windows"), generalPage);
    alwaysOnTop_->setChecked(preferences.alwaysOnTop);
    language_ = new QComboBox(generalPage);
    language_->setObjectName(QStringLiteral("languageCombo"));
    language_->addItem(tr("System default"), QStringLiteral("system"));
    for (const ketupaview::SupportedLanguage &language : ketupaview::SupportedLanguages) {
        const QString code = language.code.toString();
        language_->addItem(language.code == ketupaview::SourceLanguageCode
                               ? tr("English")
                               : language.nativeName.toString(),
                           code);
    }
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
    generalForm->addRow(tr("Remembered folders and archives"),
                        rememberedPositions_->limitBox());
    generalForm->addRow(rememberedPositions_->clearButton());
    generalForm->addRow(alwaysOnTop_);
    generalForm->addRow(tr("Language"), language_);
    generalForm->addRow(tr("Escape key"), escapeBehavior_);
    generalForm->addRow(tr("Folder image boundary"), folderPageBoundary_);
    generalForm->addRow(tr("Archive page boundary"), archivePageBoundary_);
    generalForm->addRow(tr("First/last folder/archive"), collectionBoundary_);
    createUpdateCheckOption(generalForm, generalPage);
    pages_->addPage(generalPage, tr("General"));
}

void PreferencesDialog::createUpdateCheckOption(QFormLayout *form, QWidget *page)
{
    if (!updateChecks_.available()) {
        return;
    }
    automaticUpdateChecks_ = new QCheckBox(tr("Check for updates automatically"), page);
    automaticUpdateChecks_->setObjectName(QStringLiteral("automaticUpdateChecks"));
    automaticUpdateChecks_->setToolTip(
        tr("Once a day, look for a newer KetupaView release. Nothing is installed "
           "without asking. Help > Check for updates works either way."));
    automaticUpdateChecks_->setChecked(updateChecks_.enabled());
    form->addRow(automaticUpdateChecks_);
}

void PreferencesDialog::createViewPage(const ketupaview::ViewerPreferences &preferences,
                                       const QString &themeFile)
{
    auto *viewPage = new QWidget(pages_);
    auto *viewForm = createPreferencesForm(viewPage);
    appearanceMode_ = new QComboBox(viewPage);
    appearanceMode_->setObjectName(QStringLiteral("appearanceMode"));
    appearanceMode_->addItem(tr("Dark"), static_cast<int>(ketupaview::AppearanceMode::Dark));
    appearanceMode_->addItem(tr("Light"), static_cast<int>(ketupaview::AppearanceMode::Light));
    appearanceMode_->setCurrentIndex(
        appearanceMode_->findData(static_cast<int>(preferences.appearanceMode)));
    theme_ = new ThemeSelector(themeFile, viewPage);
    theme_->setThemeId(preferences.theme);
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
    theme_->addToForm(viewForm, tr("Theme"));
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
    pages_->addPage(viewPage, tr("View"));
}

void PreferencesDialog::createMediaControlsPage(const ketupaview::ViewerPreferences &preferences)
{
    mediaControlsPage_ = new MediaControlsPreferencesPage(preferences, pages_);
    pages_->addPage(mediaControlsPage_, tr("Media Controls"));
}

void PreferencesDialog::createKeyboardPage()
{
    keyboardPage_ = new KeyboardBindingsPage(result_, pages_);
    pages_->addPage(keyboardPage_, tr("Keyboard"));
}

void PreferencesDialog::createSlideshowPage(const ketupaview::ViewerPreferences &preferences)
{
    slideshowPage_ = new SlideshowPreferencesPage(preferences, pages_);
    pages_->addPage(slideshowPage_, tr("Slideshow"));
}

void PreferencesDialog::createVideoPage(const ketupaview::ViewerPreferences &preferences)
{
    videoPage_ = new VideoPreferencesPage(preferences, pages_);
    pages_->addPage(videoPage_, tr("Video"));
}

void PreferencesDialog::createThumbnailsPage(const ketupaview::ViewerPreferences &preferences,
                                             ketupaview::ui::ThumbnailCacheAccess cache)
{
    thumbnailsPage_ = new ThumbnailsPreferencesPage(preferences, std::move(cache), pages_);
    pages_->addPage(thumbnailsPage_, tr("Thumbnails"));
}

void PreferencesDialog::createMousePage()
{
    mousePage_ = new MouseBindingsPage(result_, pages_);
    pages_->addPage(mousePage_, tr("Mouse"));
}

void PreferencesDialog::createImageProcessingPage(const ketupaview::ViewerPreferences &preferences)
{
    imageProcessingPage_ = new ImageProcessingPage(preferences, pages_);
    pages_->addPage(imageProcessingPage_, tr("Image Processing"));
}

ketupaview::ViewerPreferences PreferencesDialog::preferences() const
{
    return result_;
}

void PreferencesDialog::restoreDefaults()
{
    result_ = ketupaview::ViewerPreferences::defaults();
    rememberDirectory_->setChecked(result_.rememberLastDirectory);
    rememberCollectionPosition_->setChecked(result_.rememberCollectionPosition);
    rememberedPositions_->setLimit(result_.rememberedPositionLimit);
    alwaysOnTop_->setChecked(result_.alwaysOnTop);
    if (automaticUpdateChecks_ != nullptr) {
        automaticUpdateChecks_->setChecked(true);
    }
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
    mediaControlsPage_->setPreferences(result_);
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
    theme_->setThemeId(result_.theme);
    useCustomCanvasBackgroundColor_->setChecked(
        result_.useCustomCanvasBackgroundColor);
    backgroundColor_->setText(result_.backgroundColor);
    backgroundColor_->setEnabled(result_.useCustomCanvasBackgroundColor);
    imageProcessingPage_->setPreferences(result_);
    slideshowPage_->setPreferences(result_);
    keyboardPage_->setPreferences(result_);
    mousePage_->setPreferences(result_);
    videoPage_->setPreferences(result_);
    thumbnailsPage_->setPreferences(result_);
    diagnosticsPage_->setPreferences(result_);
    if (osIntegrationPage_ != nullptr) {
        osIntegrationPage_->setPreferences(result_);
    }
}

void PreferencesDialog::acceptIfValid()
{
    if (!keyboardPage_->validate()) {
        pages_->setCurrentPage(keyboardPage_);
        return;
    }
    // Applied in the background: changesApplied() accepts afterwards.
    if (osIntegrationPage_ != nullptr &&
        (osIntegrationPage_->isApplying() || osIntegrationPage_->startApplyingChanges())) {
        return;
    }
    ketupaview::ViewerPreferences updated = result_;
    updated.rememberLastDirectory = rememberDirectory_->isChecked();
    updated.rememberCollectionPosition = rememberCollectionPosition_->isChecked();
    updated.rememberedPositionLimit = rememberedPositions_->limit();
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
    mediaControlsPage_->applyTo(updated);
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
    updated.theme = theme_->themeId();
    updated.useCustomCanvasBackgroundColor =
        useCustomCanvasBackgroundColor_->isChecked();
    updated.backgroundColor = backgroundColor_->text();
    imageProcessingPage_->applyTo(updated);
    slideshowPage_->applyTo(updated);
    keyboardPage_->applyTo(updated);
    mousePage_->applyTo(updated);
    videoPage_->applyTo(updated);
    thumbnailsPage_->applyTo(updated);
    diagnosticsPage_->applyTo(updated);
    if (osIntegrationPage_ != nullptr) {
        osIntegrationPage_->applyTo(updated);
    }
    result_ = std::move(updated);
    if (automaticUpdateChecks_ != nullptr) {
        updateChecks_.setEnabled(automaticUpdateChecks_->isChecked());
    }
    accept();
}
