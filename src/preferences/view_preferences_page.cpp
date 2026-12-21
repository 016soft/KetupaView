#include "view_preferences_page.h"

#include "theme_selector.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QLineEdit>
#include <QSpinBox>

namespace {

QCheckBox *createCheckBox(const QString &text, const char *name, QWidget *page)
{
    auto *checkBox = new QCheckBox(text, page);
    checkBox->setObjectName(QString::fromLatin1(name));
    return checkBox;
}

QSpinBox *createPercentBox(const char *name, const QString &toolTip, QWidget *page)
{
    auto *box = new QSpinBox(page);
    box->setObjectName(QString::fromLatin1(name));
    box->setRange(0, 100);
    box->setSuffix(ViewPreferencesPage::tr("%"));
    box->setToolTip(toolTip);
    return box;
}

void selectData(QComboBox *combo, int data)
{
    combo->setCurrentIndex(combo->findData(data));
}

} // namespace

ViewPreferencesPage::ViewPreferencesPage(const ketupaview::ViewerPreferences &preferences,
                                         const QString &themeFile, QWidget *parent)
    : QWidget(parent)
{
    appearanceMode_ = new QComboBox(this);
    appearanceMode_->setObjectName(QStringLiteral("appearanceMode"));
    appearanceMode_->addItem(tr("Dark"), static_cast<int>(ketupaview::AppearanceMode::Dark));
    appearanceMode_->addItem(tr("Light"), static_cast<int>(ketupaview::AppearanceMode::Light));
    theme_ = new ThemeSelector(themeFile, this);
    createWindowControls();
    createMenuBarControls();
    createBarAndOverlayControls();
    createImageControls();

    auto *form = new QFormLayout(this);
    form->setLabelAlignment(Qt::AlignLeft);
    form->addRow(tr("Appearance"), appearanceMode_);
    theme_->addToForm(form, tr("Theme"));
    form->addRow(borderless_);
    form->addRow(showWindowBorder_);
    form->addRow(showBorderWhenUnfocused_);
    form->addRow(blendBorderIntoWindowWhenUnfocused_);
    form->addRow(tr("Window border width"), windowBorderWidth_);
    form->addRow(tr("Window border color (name or #RRGGBB)"), windowBorderColor_);
    form->addRow(keepMenuBarVisible_);
    form->addRow(tr("Delay before hiding the menubar"), menuBarHideDelaySeconds_);
    form->addRow(tr("Image overlay opacity"), imageOverlayOpacityPercent_);
    form->addRow(tr("Chrome background opacity"), chromeOpacityPercent_);
    form->addRow(hideTitleBarWithMenuBar_);
    form->addRow(hideStatusBarWithMenuBar_);
    form->addRow(showCompactImageCounter_);
    form->addRow(tr("Compact counter position"), compactCounterPosition_);
    form->addRow(tr("Information overlay position"), imageInformationPosition_);
    form->addRow(showStatusBar_);
    form->addRow(showImageInfo_);
    form->addRow(showZoomInfo_);
    form->addRow(showTooltips_);
    form->addRow(moveWindowByDraggingImage_);
    form->addRow(enableImagePanningAfterZoom_);
    form->addRow(useCustomCanvasBackgroundColor_);
    form->addRow(tr("Image canvas color (name or #RRGGBB)"), backgroundColor_);

    for (QCheckBox *option : {showWindowBorder_, keepMenuBarVisible_, hideStatusBarWithMenuBar_,
                              showCompactImageCounter_, moveWindowByDraggingImage_,
                              useCustomCanvasBackgroundColor_}) {
        connect(option, &QCheckBox::toggled, this, &ViewPreferencesPage::updateDependentControls);
    }
    setPreferences(preferences);
}

void ViewPreferencesPage::createWindowControls()
{
    borderless_ = new QCheckBox(tr("Borderless main window"), this);
    showWindowBorder_ = createCheckBox(tr("Show a colored border around the main window"),
                                       "showWindowBorder", this);
    showBorderWhenUnfocused_ = createCheckBox(tr("Keep the border visible when unfocused"),
                                              "showBorderWhenUnfocused", this);
    blendBorderIntoWindowWhenUnfocused_ =
        createCheckBox(tr("Blend the border into the window background when unfocused"),
                       "blendBorderIntoWindowWhenUnfocused", this);
    blendBorderIntoWindowWhenUnfocused_->setToolTip(
        tr("Keeps the border's space reserved but matches the window color while unfocused."));
    windowBorderWidth_ = new QSpinBox(this);
    windowBorderWidth_->setObjectName(QStringLiteral("windowBorderWidth"));
    windowBorderWidth_->setRange(1, 30);
    windowBorderWidth_->setSuffix(tr(" px"));
    windowBorderColor_ = new QLineEdit(this);
    windowBorderColor_->setObjectName(QStringLiteral("windowBorderColor"));
}

void ViewPreferencesPage::createMenuBarControls()
{
    keepMenuBarVisible_ = createCheckBox(tr("Keep menu bar visible"), "keepMenuBarVisible", this);
    keepMenuBarVisible_->setToolTip(
        tr("When unchecked, move the pointer into the top title/menu area to show the menu bar."));
    menuBarHideDelaySeconds_ = new QSpinBox(this);
    menuBarHideDelaySeconds_->setObjectName(QStringLiteral("menuBarHideDelaySeconds"));
    menuBarHideDelaySeconds_->setRange(0, ketupaview::MaximumMenuBarHideDelaySeconds);
    menuBarHideDelaySeconds_->setSpecialValueText(tr("Immediately"));
    menuBarHideDelaySeconds_->setSuffix(tr(" s"));
    menuBarHideDelaySeconds_->setToolTip(
        tr("Wait this many seconds after moving away before hiding the menu bar."));
}

void ViewPreferencesPage::createBarAndOverlayControls()
{
    chromeOpacityPercent_ = createPercentBox(
        "chromeOpacityPercent",
        tr("Sets the background opacity of the title, menu, and status bars. "
           "100% is fully opaque; 0% is fully transparent."),
        this);
    imageOverlayOpacityPercent_ = createPercentBox(
        "imageOverlayOpacityPercent",
        tr("Sets the background opacity of the compact image counter and EXIF information box. "
           "100% is fully opaque; 0% is fully transparent."),
        this);
    hideTitleBarWithMenuBar_ = createCheckBox(tr("Hide title bar when menu bar is hidden"),
                                              "hideTitleBarWithMenuBar", this);
    hideTitleBarWithMenuBar_->setToolTip(
        tr("When menu-bar auto-hide is enabled, hide the title bar too and reveal both near the top of the window."));
    hideStatusBarWithMenuBar_ = createCheckBox(tr("Hide status bar when menu bar is hidden"),
                                               "hideStatusBarWithMenuBar", this);
    hideStatusBarWithMenuBar_->setToolTip(
        tr("Hide the bottom status bar while the menu bar is auto-hidden."));
    showCompactImageCounter_ =
        createCheckBox(tr("Show compact image counter when status bar is hidden"),
                       "showCompactImageCounter", this);
    showCompactImageCounter_->setToolTip(
        tr("Show only the current image and image count, for example 1/2."));
    compactCounterPosition_ = new QComboBox(this);
    compactCounterPosition_->setObjectName(QStringLiteral("compactCounterPosition"));
    using ketupaview::CompactCounterPosition;
    compactCounterPosition_->addItem(tr("Bottom left"),
                                     static_cast<int>(CompactCounterPosition::BottomLeft));
    compactCounterPosition_->addItem(tr("Bottom right"),
                                     static_cast<int>(CompactCounterPosition::BottomRight));
    compactCounterPosition_->addItem(tr("Top left"),
                                     static_cast<int>(CompactCounterPosition::TopLeft));
    compactCounterPosition_->addItem(tr("Top right"),
                                     static_cast<int>(CompactCounterPosition::TopRight));
    imageInformationPosition_ = new QComboBox(this);
    imageInformationPosition_->setObjectName(QStringLiteral("imageInformationPosition"));
    using ketupaview::ImageInformationPosition;
    imageInformationPosition_->addItem(tr("Top left"),
                                       static_cast<int>(ImageInformationPosition::TopLeft));
    imageInformationPosition_->addItem(tr("Top right"),
                                       static_cast<int>(ImageInformationPosition::TopRight));
    showStatusBar_ = new QCheckBox(tr("Show bottom image information"), this);
    showImageInfo_ = new QCheckBox(tr("Show filename and image information"), this);
    showZoomInfo_ = new QCheckBox(tr("Show zoom information"), this);
    showTooltips_ = createCheckBox(tr("Show tooltips"), "showTooltips", this);
}

void ViewPreferencesPage::createImageControls()
{
    moveWindowByDraggingImage_ =
        createCheckBox(tr("Drag to move window instead of panning the image"),
                       "moveWindowByDraggingImage", this);
    enableImagePanningAfterZoom_ =
        createCheckBox(tr("Enable image panning when image zoom is used"),
                       "enableImagePanningAfterZoom", this);
    useCustomCanvasBackgroundColor_ =
        createCheckBox(tr("Use a custom image canvas background color"),
                       "useCustomCanvasBackgroundColor", this);
    backgroundColor_ = new QLineEdit(this);
    backgroundColor_->setObjectName(QStringLiteral("canvasBackgroundColor"));
}

void ViewPreferencesPage::updateDependentControls()
{
    const bool border = showWindowBorder_->isChecked();
    showBorderWhenUnfocused_->setEnabled(border);
    blendBorderIntoWindowWhenUnfocused_->setEnabled(border);
    windowBorderWidth_->setEnabled(border);
    windowBorderColor_->setEnabled(border);
    menuBarHideDelaySeconds_->setEnabled(!keepMenuBarVisible_->isChecked());
    const bool statusBarHides = hideStatusBarWithMenuBar_->isChecked();
    showCompactImageCounter_->setEnabled(statusBarHides);
    compactCounterPosition_->setEnabled(statusBarHides && showCompactImageCounter_->isChecked());
    enableImagePanningAfterZoom_->setEnabled(moveWindowByDraggingImage_->isChecked());
    backgroundColor_->setEnabled(useCustomCanvasBackgroundColor_->isChecked());
}

void ViewPreferencesPage::setPreferences(const ketupaview::ViewerPreferences &preferences)
{
    selectData(appearanceMode_, static_cast<int>(preferences.appearanceMode));
    theme_->setThemeId(preferences.theme);
    borderless_->setChecked(preferences.borderlessWindow);
    showWindowBorder_->setChecked(preferences.showWindowBorder);
    showBorderWhenUnfocused_->setChecked(preferences.showBorderWhenUnfocused);
    blendBorderIntoWindowWhenUnfocused_->setChecked(preferences.blendBorderIntoWindowWhenUnfocused);
    windowBorderWidth_->setValue(preferences.windowBorderWidth);
    windowBorderColor_->setText(preferences.windowBorderColor);
    keepMenuBarVisible_->setChecked(preferences.alwaysShowMenuBar);
    menuBarHideDelaySeconds_->setValue(preferences.menuBarHideDelaySeconds);
    chromeOpacityPercent_->setValue(preferences.chromeOpacityPercent);
    imageOverlayOpacityPercent_->setValue(preferences.imageOverlayOpacityPercent);
    hideTitleBarWithMenuBar_->setChecked(preferences.hideTitleBarWithMenuBar);
    hideStatusBarWithMenuBar_->setChecked(preferences.hideStatusBarWithMenuBar);
    showCompactImageCounter_->setChecked(preferences.showCompactImageCounter);
    selectData(compactCounterPosition_, static_cast<int>(preferences.compactCounterPosition));
    selectData(imageInformationPosition_, static_cast<int>(preferences.imageInformationPosition));
    showStatusBar_->setChecked(preferences.showStatusBar);
    showImageInfo_->setChecked(preferences.showImageInformation);
    showZoomInfo_->setChecked(preferences.showZoomInformation);
    showTooltips_->setChecked(preferences.showTooltips);
    moveWindowByDraggingImage_->setChecked(preferences.moveWindowByDraggingImage);
    enableImagePanningAfterZoom_->setChecked(preferences.enableImagePanningAfterZoom);
    useCustomCanvasBackgroundColor_->setChecked(preferences.useCustomCanvasBackgroundColor);
    backgroundColor_->setText(preferences.backgroundColor);
    updateDependentControls();
}

void ViewPreferencesPage::applyTo(ketupaview::ViewerPreferences &preferences) const
{
    preferences.appearanceMode =
        static_cast<ketupaview::AppearanceMode>(appearanceMode_->currentData().toInt());
    preferences.theme = theme_->themeId();
    preferences.borderlessWindow = borderless_->isChecked();
    preferences.showWindowBorder = showWindowBorder_->isChecked();
    preferences.showBorderWhenUnfocused = showBorderWhenUnfocused_->isChecked();
    preferences.blendBorderIntoWindowWhenUnfocused =
        blendBorderIntoWindowWhenUnfocused_->isChecked();
    preferences.windowBorderWidth = windowBorderWidth_->value();
    preferences.windowBorderColor = windowBorderColor_->text();
    preferences.alwaysShowMenuBar = keepMenuBarVisible_->isChecked();
    preferences.menuBarHideDelaySeconds = menuBarHideDelaySeconds_->value();
    preferences.chromeOpacityPercent = chromeOpacityPercent_->value();
    preferences.imageOverlayOpacityPercent = imageOverlayOpacityPercent_->value();
    preferences.hideTitleBarWithMenuBar = hideTitleBarWithMenuBar_->isChecked();
    preferences.hideStatusBarWithMenuBar = hideStatusBarWithMenuBar_->isChecked();
    preferences.showCompactImageCounter = showCompactImageCounter_->isChecked();
    preferences.compactCounterPosition = static_cast<ketupaview::CompactCounterPosition>(
        compactCounterPosition_->currentData().toInt());
    preferences.imageInformationPosition = static_cast<ketupaview::ImageInformationPosition>(
        imageInformationPosition_->currentData().toInt());
    preferences.showStatusBar = showStatusBar_->isChecked();
    preferences.showImageInformation = showImageInfo_->isChecked();
    preferences.showZoomInformation = showZoomInfo_->isChecked();
    preferences.showTooltips = showTooltips_->isChecked();
    preferences.moveWindowByDraggingImage = moveWindowByDraggingImage_->isChecked();
    preferences.enableImagePanningAfterZoom = enableImagePanningAfterZoom_->isChecked();
    preferences.useCustomCanvasBackgroundColor = useCustomCanvasBackgroundColor_->isChecked();
    preferences.backgroundColor = backgroundColor_->text();
}
