#include "preferences/preferences_dialog.h"
#include "os_integration_page_wait.h"
#include "preferences/preferences_page_navigator.h"
#include "theme/application_theme.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QFormLayout>
#include <QGuiApplication>
#include <QLabel>
#include <QFont>
#include <QTabWidget>
#include <QKeySequenceEdit>
#include <QLineEdit>
#include <QLayout>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QStyleHints>

#include <algorithm>
#include <iostream>

namespace {

bool check(bool condition, const char *message)
{
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        return false;
    }
    std::cout << "PASS: " << message << '\n';
    return condition;
}

struct AppearanceRestore final {
    QPalette palette;
    Qt::ColorScheme colorScheme;

    ~AppearanceRestore()
    {
        QGuiApplication::styleHints()->setColorScheme(colorScheme);
        QApplication::setPalette(palette);
    }
};

void setDarkAppearance()
{
#if defined(Q_OS_WIN)
    QGuiApplication::styleHints()->setColorScheme(Qt::ColorScheme::Dark);
#endif
    QApplication::setPalette(ketupaview::ui::themeColors(ketupaview::AppearanceMode::Dark)
                                 .applicationPalette());
}

// Wrapped information and status texts must get the height their text needs
// under the current style and font, also when a desktop uses larger text.
bool wrappedLabelsFitWithLargeFont(const ketupaview::ViewerPreferences &preferences,
                                   QApplication &app)
{
    // A realistic, long theme.ini path: the note under the theme list shows
    // it, and a path has no spaces to wrap at.
    const QString themeFile =
        QDir::homePath() +
        QStringLiteral("/.config/KetupaView-portable-settings-folder/profiles/default/theme.ini");
    PreferencesDialog dialog(preferences, nullptr, themeFile);
    QFont large = dialog.font();
    large.setPointSizeF(std::max(16.0, large.pointSizeF() * 1.6));
    dialog.setFont(large);
    dialog.show();
    app.processEvents();
    auto *pages = dialog.findChild<PreferencesPageNavigator *>(QStringLiteral("preferencesPages"));
    if (pages == nullptr) {
        return false;
    }
    bool fits = true;
    int checked = 0;
    const QString screenshotDirectory = qEnvironmentVariable("KETUPAVIEW_TEST_SCREENSHOT_DIR");
    for (int index = 0; index < pages->count(); ++index) {
        pages->setCurrentIndex(index);
        // Layout requests can chain (page, scroll area, labels); let them settle.
        for (int pass = 0; pass < 5; ++pass) {
            app.processEvents();
        }
        if (!screenshotDirectory.isEmpty()) {
            dialog.grab().save(QDir(screenshotDirectory)
                                   .filePath(QStringLiteral("preferences-large-%1.png").arg(index)));
        }
        for (QLabel *label : pages->page(index)->findChildren<QLabel *>()) {
            if (!label->wordWrap() || !label->isVisible() || label->text().isEmpty()) {
                continue;
            }
            ++checked;
            QWidget *page = pages->page(index);
            const QRect area(label->mapTo(page, QPoint(0, 0)), label->size());
            const int needed = label->heightForWidth(label->width());
            bool overlaps = false;
            for (QWidget *other : page->findChildren<QWidget *>()) {
                if (other == label || !other->isVisible() || other->isAncestorOf(label) ||
                    label->isAncestorOf(other) || other->isWindow()) {
                    continue;
                }
                const QRect otherArea(other->mapTo(page, QPoint(0, 0)), other->size());
                // Only leaf controls: containers legitimately enclose the label.
                if (other->findChildren<QWidget *>().isEmpty() && otherArea.intersects(area)) {
                    overlaps = true;
                }
            }
            // Text wider than the label (an unbreakable path) is cut off.
            const bool tooWide = label->minimumSizeHint().width() > label->width();
            // Nor much taller than its text: a stale minimum height leaves a gap.
            const bool tooTall = label->height() > needed + label->fontMetrics().height();
            if (label->height() < needed || !page->rect().contains(area) || overlaps ||
                tooWide || tooTall) {
                fits = false;
                std::cout << "  clipped: " << pages->pageTitle(index).toStdString() << " / "
                          << label->text().left(30).toStdString() << " height "
                          << label->height() << " needed " << needed << " area "
                          << area.y() << "+" << area.height() << " page " << page->height()
                          << " minimum " << label->minimumHeight() << " width "
                          << label->width() << " hint "
                          << label->minimumSizeHint().width() << " page " << page->width()
                          << (overlaps ? " overlaps" : "") << '\n';
            }
        }
    }
    // A note whose text changes later (Reload, an integration error) grows too.
    pages->setCurrentIndex(1);
    app.processEvents();
    auto *status = pages->page(1)->findChild<QLabel *>(QStringLiteral("themeStatus"));
    if (status == nullptr) {
        return false;
    }
    status->setText(status->text() + QStringLiteral(" ") + status->text() +
                    QStringLiteral(" ") + status->text());
    for (int pass = 0; pass < 5; ++pass) {
        app.processEvents();
    }
    const int needed = status->heightForWidth(status->width());
    if (status->height() != needed) {
        std::cout << "  changed text: height " << status->height() << " needed " << needed << '\n';
        fits = false;
    }
    return fits && checked > 0;
}

// The automatic update check option exists only for packages that update
// themselves, shows the stored value, and is saved only on OK.
bool testAutomaticUpdateChecksOption(const ketupaview::ViewerPreferences &defaults)
{
    bool ok = true;
    {
        PreferencesDialog dialog(defaults);
        ok &= check(dialog.findChild<QCheckBox *>(QStringLiteral("automaticUpdateChecks")) == nullptr,
                    "no automatic update option for a package that cannot update itself");
    }
    bool stored = false;
    int writes = 0;
    const auto access = [&] {
        return AutomaticUpdateChecksAccess{[&] { return stored; },
                                           [&](bool enabled) {
                                               stored = enabled;
                                               ++writes;
                                           }};
    };
    {
        PreferencesDialog dialog(defaults, nullptr, {}, {}, {}, access());
        auto *option = dialog.findChild<QCheckBox *>(QStringLiteral("automaticUpdateChecks"));
        ok &= check(option != nullptr && !option->isChecked(),
                    "the automatic update option shows the stored setting");
        if (option != nullptr) {
            option->setChecked(true);
        }
        dialog.reject();
        ok &= check(writes == 0 && !stored, "Cancel does not change the update setting");
    }
    {
        PreferencesDialog dialog(defaults, nullptr, {}, {}, {}, access());
        auto *option = dialog.findChild<QCheckBox *>(QStringLiteral("automaticUpdateChecks"));
        QPushButton *restore = nullptr;
        for (QPushButton *button : dialog.findChildren<QPushButton *>()) {
            if (button->text() == QStringLiteral("Restore defaults")) {
                restore = button;
            }
        }
        if (restore != nullptr) {
            restore->click();
        }
        ok &= check(option != nullptr && option->isChecked(),
                    "Restore defaults turns automatic update checks back on");
        auto *buttons = dialog.findChild<QDialogButtonBox *>();
        if (buttons != nullptr) {
            buttons->button(QDialogButtonBox::Ok)->click();
        }
        ok &= check(dialog.result() == QDialog::Accepted && writes == 1 && stored,
                    "OK saves the automatic update setting");
    }
    return ok;
}

// The Linux-only file picker choice on OS Integration: shows the stored
// mode, saves a change on OK, and Restore defaults selects Automatic.
bool testFilePickerOption(const ketupaview::ViewerPreferences &defaults)
{
    bool ok = true;
    ketupaview::ViewerPreferences stored = defaults;
    stored.filePicker = ketupaview::FilePickerMode::BuiltIn;
    PreferencesDialog dialog(stored);
    auto *picker = dialog.findChild<QComboBox *>(QStringLiteral("filePickerMode"));
#if defined(Q_OS_LINUX)
    ok &= check(picker != nullptr && picker->count() == 3 &&
                    picker->currentData().toInt() ==
                        static_cast<int>(ketupaview::FilePickerMode::BuiltIn) &&
                    dialog.findChild<QLabel *>(QStringLiteral("filePickerAutomaticStatus")) !=
                        nullptr,
                "OS Integration shows the stored file picker and what Automatic chooses");
    if (picker == nullptr) {
        return false;
    }
    QPushButton *restore = nullptr;
    for (QPushButton *button : dialog.findChildren<QPushButton *>()) {
        if (button->text() == QStringLiteral("Restore defaults")) {
            restore = button;
        }
    }
    if (restore != nullptr) {
        restore->click();
    }
    ok &= check(restore != nullptr &&
                    picker->currentData().toInt() ==
                        static_cast<int>(ketupaview::FilePickerMode::Automatic),
                "Restore defaults selects the Automatic file picker");
    picker->setCurrentIndex(
        picker->findData(static_cast<int>(ketupaview::FilePickerMode::System)));
    if (auto *buttons = dialog.findChild<QDialogButtonBox *>()) {
        buttons->button(QDialogButtonBox::Ok)->click();
    }
    ok &= check(dialog.result() == QDialog::Accepted &&
                    dialog.preferences().filePicker == ketupaview::FilePickerMode::System,
                "OK saves the chosen file picker");
#else
    ok &= check(picker == nullptr, "the file picker choice is shown on Linux only");
#endif
    return ok;
}

} // namespace

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    bool ok = true;
    // A machine with enough RAM for the full default cache budgets.
    const auto defaults = ketupaview::ViewerPreferences::defaults(16 * 1024);
    const AppearanceRestore restoreAppearance{app.palette(),
                                               QGuiApplication::styleHints()->colorScheme()};
    const ketupaview::ui::ThemeColors darkColors =
        ketupaview::ui::themeColors(ketupaview::AppearanceMode::Dark);
    setDarkAppearance();
    PreferencesDialog dialog(defaults);
    ok &= check(dialog.styleSheet().isEmpty() && app.styleSheet().isEmpty() &&
                    dialog.palette().color(QPalette::Window) == darkColors.surface &&
                    dialog.palette().color(QPalette::WindowText) == darkColors.text,
                "Preferences inherits the centralized Dark palette without a stylesheet");
    dialog.show();
    app.processEvents();
    ok &= check(preferences_test::waitForOsIntegrationIdle(dialog),
                "OS integration state is read in the background");

#if defined(Q_OS_LINUX)
    // Check the four real Preferences forms, regardless of whether the test
    // machine has Breeze, Fusion, or another Qt widget style installed.
    bool formLabelsLeftAligned = true;
    for (const char *fieldName :
         {"languageCombo", "appearanceMode", "mediaControlOpacityPercent",
          "imageScalingMode"}) {
        auto *field = dialog.findChild<QWidget *>(QString::fromLatin1(fieldName));
        auto *form = field != nullptr
            ? qobject_cast<QFormLayout *>(field->parentWidget()->layout())
            : nullptr;
        formLabelsLeftAligned &= form != nullptr &&
            (form->labelAlignment() & Qt::AlignHorizontal_Mask) == Qt::AlignLeft &&
            form->labelForField(field) != nullptr;
    }
    ok &= check(formLabelsLeftAligned,
                "all four Linux Preferences forms explicitly left-align field labels");
#endif

    // An OS integration error can contain several lines. Verify the actual
    // label geometry under the selected Qt style, not just its size hint.
    if (auto *tabs = dialog.findChild<PreferencesPageNavigator *>(QStringLiteral("preferencesPages"))) {
        tabs->setCurrentIndex(tabs->count() - 1);
        app.processEvents();
        const auto statuses = dialog.findChildren<QLabel *>();
        bool statusHeightsFit = true;
        int checked = 0;
        for (QLabel *status : statuses) {
            if (!status->objectName().startsWith(QStringLiteral("osIntegration")) ||
                !status->objectName().endsWith(QStringLiteral("Status"))) {
                continue;
            }
            const QString original = status->text();
            status->setText(original + QStringLiteral(" — Long diagnostic information repeated")
                                      + QStringLiteral(" to check font-dependent wrapping."));
            status->updateGeometry();
            ++checked;
        }
        dialog.layout()->activate();
        app.processEvents();
        for (QLabel *status : statuses) {
            if (!status->objectName().startsWith(QStringLiteral("osIntegration")) ||
                !status->objectName().endsWith(QStringLiteral("Status"))) {
                continue;
            }
            const int requiredHeight = status->heightForWidth(status->width());
            statusHeightsFit &= requiredHeight >= 0 && status->height() >= requiredHeight;
        }
        ok &= check(checked == 4 && statusHeightsFit,
                    "OS integration status labels expand to their wrapped text height");
        tabs->setCurrentIndex(0);
        app.processEvents();
    }

    ok &= testAutomaticUpdateChecksOption(defaults);
    ok &= testFilePickerOption(defaults);
    ok &= check(wrappedLabelsFitWithLargeFont(defaults, app),
                "wrapped Preferences notes grow to their text height with a large font");

    auto *nextPage = dialog.findChild<QKeySequenceEdit *>(
        QStringLiteral("nextPageActionShortcutEditor"));
    auto *previousPage = dialog.findChild<QKeySequenceEdit *>(
        QStringLiteral("previousPageActionShortcutEditor"));
    auto *nextCollection = dialog.findChild<QKeySequenceEdit *>(
        QStringLiteral("nextCollectionActionShortcutEditor"));
    auto *showExifInformationShortcut = dialog.findChild<QKeySequenceEdit *>(
        QStringLiteral("showExifInformationActionShortcutEditor"));
    auto *deleteCurrentFileShortcut = dialog.findChild<QKeySequenceEdit *>(
        QStringLiteral("deleteCurrentFileActionShortcutEditor"));
    auto *openNewInstanceShortcut = dialog.findChild<QKeySequenceEdit *>(
        QStringLiteral("openNewInstanceActionShortcutEditor"));
    auto *closeCurrentSourceShortcut = dialog.findChild<QKeySequenceEdit *>(
        QStringLiteral("closeCurrentSourceActionShortcutEditor"));
    auto *slideshowStopShortcut = dialog.findChild<QKeySequenceEdit *>(
        QStringLiteral("slideshowStopActionShortcutEditor"));
    auto *slideshowInterval1Shortcut = dialog.findChild<QKeySequenceEdit *>(
        QStringLiteral("slideshowInterval1ActionShortcutEditor"));
    auto *slideshowInterval9Shortcut = dialog.findChild<QKeySequenceEdit *>(
        QStringLiteral("slideshowInterval9ActionShortcutEditor"));
    auto *zoomInShortcut =
        dialog.findChild<QKeySequenceEdit *>(QStringLiteral("zoomInActionShortcutEditor"));
    auto *zoomOutShortcut =
        dialog.findChild<QKeySequenceEdit *>(QStringLiteral("zoomOutActionShortcutEditor"));
    auto *folderBoundary = dialog.findChild<QComboBox *>(QStringLiteral("folderPageBoundary"));
    auto *archiveBoundary = dialog.findChild<QComboBox *>(QStringLiteral("archivePageBoundary"));
    auto *backButton = dialog.findChild<QComboBox *>(QStringLiteral("mouseAction_3"));
    auto *forwardButton = dialog.findChild<QComboBox *>(QStringLiteral("mouseAction_4"));
    auto *moveWindow = dialog.findChild<QCheckBox *>(
        QStringLiteral("moveWindowByDraggingImage"));
    auto *panAfterZoom = dialog.findChild<QCheckBox *>(
        QStringLiteral("enableImagePanningAfterZoom"));
    auto *rememberPosition = dialog.findChild<QCheckBox *>(
        QStringLiteral("rememberCollectionPosition"));
    auto *slideshowRepeat = dialog.findChild<QCheckBox *>(QStringLiteral("slideshowRepeat"));
    auto *slideshowRandom = dialog.findChild<QCheckBox *>(QStringLiteral("slideshowRandom"));
    auto *slideshow10Seconds =
        dialog.findChild<QCheckBox *>(QStringLiteral("slideshowInterval_10"));
    auto *slideshow15Seconds =
        dialog.findChild<QCheckBox *>(QStringLiteral("slideshowInterval_15"));
    auto *showWindowBorder = dialog.findChild<QCheckBox *>(QStringLiteral("showWindowBorder"));
    auto *showBorderUnfocused = dialog.findChild<QCheckBox *>(
        QStringLiteral("showBorderWhenUnfocused"));
    auto *blendBorderUnfocused = dialog.findChild<QCheckBox *>(
        QStringLiteral("blendBorderIntoWindowWhenUnfocused"));
    auto *borderWidth = dialog.findChild<QSpinBox *>(QStringLiteral("windowBorderWidth"));
    auto *chromeOpacity =
        dialog.findChild<QSpinBox *>(QStringLiteral("chromeOpacityPercent"));
    auto *imageOverlayOpacity =
        dialog.findChild<QSpinBox *>(QStringLiteral("imageOverlayOpacityPercent"));
    auto *showNavigationControls =
        dialog.findChild<QCheckBox *>(QStringLiteral("showNavigationControls"));
    auto *navigationHideDelay = dialog.findChild<QSpinBox *>(
        QStringLiteral("navigationControlHideDelaySeconds"));
    auto *mediaControlOpacity =
        dialog.findChild<QSpinBox *>(QStringLiteral("mediaControlOpacityPercent"));
    auto *enableNotifications =
        dialog.findChild<QCheckBox *>(QStringLiteral("enableNotifications"));
    auto *notificationOpacity =
        dialog.findChild<QSpinBox *>(QStringLiteral("notificationOpacityPercent"));
    auto *scalingMode = dialog.findChild<QComboBox *>(QStringLiteral("imageScalingMode"));
    auto *archiveImageLimit =
        dialog.findChild<QSpinBox *>(QStringLiteral("archiveImageEntryLimitMiB"));
    auto *overallCacheBudget =
        dialog.findChild<QSpinBox *>(QStringLiteral("overallCacheBudgetMiB"));
    auto *advancedCacheControls =
        dialog.findChild<QCheckBox *>(QStringLiteral("advancedCacheSizeControls"));
    auto *decodedCacheBudget =
        dialog.findChild<QSpinBox *>(QStringLiteral("decodedImageCacheMiB"));
    auto *scaledCacheBudget =
        dialog.findChild<QSpinBox *>(QStringLiteral("scaledImageCacheMiB"));
    auto *listingCacheBudget =
        dialog.findChild<QSpinBox *>(QStringLiteral("collectionListingCacheMiB"));
    auto *showTooltips = dialog.findChild<QCheckBox *>(QStringLiteral("showTooltips"));
    auto *keepMenuBarVisible =
        dialog.findChild<QCheckBox *>(QStringLiteral("keepMenuBarVisible"));
    auto *menuBarDelay =
        dialog.findChild<QSpinBox *>(QStringLiteral("menuBarHideDelaySeconds"));
    auto *hideTitleBarWithMenuBar =
        dialog.findChild<QCheckBox *>(QStringLiteral("hideTitleBarWithMenuBar"));
    auto *hideStatusBarWithMenuBar =
        dialog.findChild<QCheckBox *>(QStringLiteral("hideStatusBarWithMenuBar"));
    auto *showCompactImageCounter =
        dialog.findChild<QCheckBox *>(QStringLiteral("showCompactImageCounter"));
    auto *compactCounterPosition =
        dialog.findChild<QComboBox *>(QStringLiteral("compactCounterPosition"));
    auto *imageInformationPosition =
        dialog.findChild<QComboBox *>(QStringLiteral("imageInformationPosition"));
    auto *appearanceMode = dialog.findChild<QComboBox *>(QStringLiteral("appearanceMode"));
    auto *languageCombo = dialog.findChild<QComboBox *>(QStringLiteral("languageCombo"));
    auto *useCustomCanvasBackground = dialog.findChild<QCheckBox *>(
        QStringLiteral("useCustomCanvasBackgroundColor"));
    auto *canvasBackgroundColor =
        dialog.findChild<QLineEdit *>(QStringLiteral("canvasBackgroundColor"));
    auto *buttonBox = dialog.findChild<QDialogButtonBox *>();
    auto *integrationImageTypes =
        dialog.findChild<QCheckBox *>(QStringLiteral("osIntegrationImagesCbz"));
    auto *integrationArchives =
        dialog.findChild<QCheckBox *>(QStringLiteral("osIntegrationZip7z"));
    auto *integrationFolders =
        dialog.findChild<QCheckBox *>(QStringLiteral("osIntegrationFolders"));
    ok &= check(nextPage && previousPage && nextCollection && showExifInformationShortcut &&
                    slideshowStopShortcut && slideshowInterval1Shortcut &&
                    slideshowInterval9Shortcut && slideshowRepeat && slideshowRandom &&
                    slideshow10Seconds && slideshow15Seconds &&
                    zoomInShortcut && zoomOutShortcut && deleteCurrentFileShortcut &&
                    openNewInstanceShortcut && closeCurrentSourceShortcut &&
                    folderBoundary && archiveBoundary &&
                    backButton && forwardButton && moveWindow && panAfterZoom && rememberPosition &&
                    showWindowBorder && showBorderUnfocused && blendBorderUnfocused &&
                    borderWidth && chromeOpacity && imageOverlayOpacity &&
                    showNavigationControls && navigationHideDelay &&
                    mediaControlOpacity && enableNotifications && notificationOpacity && scalingMode &&
                    archiveImageLimit && overallCacheBudget && advancedCacheControls &&
                    decodedCacheBudget && scaledCacheBudget && listingCacheBudget && showTooltips &&
                    keepMenuBarVisible && menuBarDelay && hideTitleBarWithMenuBar && hideStatusBarWithMenuBar &&
                    showCompactImageCounter && compactCounterPosition &&
                    imageInformationPosition && appearanceMode && languageCombo &&
                     useCustomCanvasBackground && canvasBackgroundColor && buttonBox &&
                     integrationImageTypes && integrationArchives && integrationFolders &&
                    defaults.moveWindowByDraggingImage && !defaults.rememberCollectionPosition &&
                    !rememberPosition->isChecked() && !defaults.showWindowBorder &&
                    !showWindowBorder->isChecked() && borderWidth->value() == 5 &&
                    defaults.menuBarHideDelaySeconds == 1 && menuBarDelay->value() == 1 &&
                    menuBarDelay->minimum() == 0 && menuBarDelay->maximum() == 60 &&
                    !menuBarDelay->isEnabled() &&
                    defaults.chromeOpacityPercent == 100 && chromeOpacity->value() == 100 &&
                    defaults.imageOverlayOpacityPercent == 70 &&
                    imageOverlayOpacity->value() == 70 &&
                    defaults.showNavigationControls && showNavigationControls->isChecked() &&
                    defaults.navigationControlHideDelaySeconds == 3 &&
                    navigationHideDelay->value() == 3 && navigationHideDelay->isEnabled() &&
                    defaults.mediaControlOpacityPercent == 90 &&
                    mediaControlOpacity->value() == 90 && mediaControlOpacity->isEnabled() &&
                    defaults.enableNotifications && enableNotifications->isChecked() &&
                    defaults.notificationOpacityPercent == 90 &&
                    notificationOpacity->value() == 90 && notificationOpacity->isEnabled() &&
                    defaults.blendBorderIntoWindowWhenUnfocused &&
                    blendBorderUnfocused->isChecked() &&
                    defaults.imageScalingMode == ketupaview::ImageScalingMode::HighQuality &&
                    defaults.archiveImageEntryLimitMiB == 256 &&
                    defaults.overallCacheBudgetMiB == 352 &&
                    !defaults.advancedCacheSizeControls &&
                    defaults.decodedImageCacheMiB == 256 &&
                    defaults.scaledImageCacheMiB == 64 &&
                    defaults.collectionListingCacheMiB == 32 &&
                    archiveImageLimit->value() == 256 &&
                    overallCacheBudget->value() == 352 &&
                    !advancedCacheControls->isChecked() && overallCacheBudget->isEnabled() &&
                    !decodedCacheBudget->isEnabled() && decodedCacheBudget->value() == 256 &&
                    !scaledCacheBudget->isEnabled() && scaledCacheBudget->value() == 64 &&
                    !listingCacheBudget->isEnabled() && listingCacheBudget->value() == 32 &&
                    archiveImageLimit->specialValueText() == QStringLiteral("Unlimited") &&
                    zoomInShortcut->keySequence() == QKeySequence(Qt::Key_Plus) &&
                    zoomOutShortcut->keySequence() == QKeySequence(Qt::Key_Minus) &&
                    slideshowStopShortcut->keySequence() == QKeySequence(QStringLiteral("Ctrl+0")) &&
                    slideshowInterval1Shortcut->keySequence() ==
                        QKeySequence(QStringLiteral("Ctrl+1")) &&
                    slideshowInterval9Shortcut->keySequence() ==
                        QKeySequence(QStringLiteral("Ctrl+9")) &&
                     deleteCurrentFileShortcut->keySequence() == QKeySequence(Qt::Key_Delete) &&
                     openNewInstanceShortcut->keySequence().isEmpty() &&
                     closeCurrentSourceShortcut->keySequence().isEmpty() &&
                    !slideshowRepeat->isChecked() && !slideshowRandom->isChecked() &&
                    !slideshow10Seconds->isChecked() && !slideshow15Seconds->isChecked() &&
                    scalingMode->currentData().toInt() ==
                        static_cast<int>(ketupaview::ImageScalingMode::HighQuality) &&
                    moveWindow->isChecked() && defaults.enableImagePanningAfterZoom &&
                    panAfterZoom->isChecked() && panAfterZoom->isEnabled() &&
                    !defaults.showTooltips &&
                    !showTooltips->isChecked() &&
                    defaults.hideTitleBarWithMenuBar && hideTitleBarWithMenuBar->isChecked() &&
                    defaults.hideStatusBarWithMenuBar && hideStatusBarWithMenuBar->isChecked() &&
                    defaults.showCompactImageCounter && showCompactImageCounter->isChecked() &&
                    compactCounterPosition->currentData().toInt() ==
                        static_cast<int>(ketupaview::CompactCounterPosition::BottomLeft) &&
                    imageInformationPosition->currentData().toInt() ==
                        static_cast<int>(ketupaview::ImageInformationPosition::TopLeft) &&
                    defaults.appearanceMode == ketupaview::AppearanceMode::Dark &&
                    appearanceMode->currentData().toInt() ==
                        static_cast<int>(ketupaview::AppearanceMode::Dark) &&
                    !defaults.useCustomCanvasBackgroundColor &&
                    !useCustomCanvasBackground->isChecked() &&
                    !canvasBackgroundColor->isEnabled() &&
                    defaults.alwaysShowMenuBar && keepMenuBarVisible->isChecked(),
                  "preferences editor exposes navigation, mouse, menu-bar, and integration controls");
    if (!ok) {
        return 1;
    }

    const QStringList expectedLanguageCodes{QStringLiteral("system"), QStringLiteral("en"),
                                            QStringLiteral("hu"), QStringLiteral("ja"),
                                            QStringLiteral("de"), QStringLiteral("it")};
    const QStringList expectedLanguageNames{QStringLiteral("System default"),
                                            QStringLiteral("English"), QStringLiteral("Magyar"),
                                            QStringLiteral("日本語"), QStringLiteral("Deutsch"),
                                            QStringLiteral("Italiano")};
    QStringList actualLanguageCodes;
    QStringList actualLanguageNames;
    for (int index = 0; index < languageCombo->count(); ++index) {
        actualLanguageCodes.push_back(languageCombo->itemData(index).toString());
        actualLanguageNames.push_back(languageCombo->itemText(index));
    }
    ok &= check(languageCombo->objectName() == QStringLiteral("languageCombo") &&
                    actualLanguageCodes == expectedLanguageCodes &&
                    actualLanguageNames == expectedLanguageNames &&
                    languageCombo->currentData().toString() == QStringLiteral("system"),
                "General language selector stores stable codes and native language names");

    moveWindow->setChecked(false);
    ok &= check(!panAfterZoom->isEnabled() && panAfterZoom->isChecked(),
                "panning-after-zoom option is disabled when window dragging is off");
    moveWindow->setChecked(true);
    ok &= check(panAfterZoom->isEnabled(),
                "panning-after-zoom option is re-enabled with window dragging");

    showNavigationControls->setChecked(false);
    ok &= check(!navigationHideDelay->isEnabled() && !mediaControlOpacity->isEnabled(),
                "hide delay and opacity are disabled when media controls are off");
    showNavigationControls->setChecked(true);
    ok &= check(navigationHideDelay->isEnabled() && mediaControlOpacity->isEnabled(),
                "hide delay and opacity are re-enabled when media controls are shown");
    enableNotifications->setChecked(false);
    ok &= check(!notificationOpacity->isEnabled(),
                "notification opacity is disabled when notifications are off");
    enableNotifications->setChecked(true);
    ok &= check(notificationOpacity->isEnabled(),
                "notification opacity is re-enabled with notifications");

    nextPage->setKeySequence(previousPage->keySequence());
    buttonBox->button(QDialogButtonBox::Ok)->click();
    ok &= check(dialog.isVisible(), "duplicate keyboard shortcuts are rejected with a conflict");

    nextPage->setKeySequence(QKeySequence(QStringLiteral("Alt+N")));
    nextCollection->setKeySequence(QKeySequence(QStringLiteral("Alt+Right")));
    showExifInformationShortcut->setKeySequence(QKeySequence(QStringLiteral("Alt+I")));
    deleteCurrentFileShortcut->setKeySequence(QKeySequence(QStringLiteral("Alt+Delete")));
    openNewInstanceShortcut->setKeySequence(QKeySequence(QStringLiteral("Alt+M")));
    closeCurrentSourceShortcut->setKeySequence(QKeySequence(QStringLiteral("Alt+W")));
    slideshowStopShortcut->setKeySequence(QKeySequence(QStringLiteral("Alt+0")));
    slideshowInterval1Shortcut->setKeySequence(QKeySequence(QStringLiteral("Alt+1")));
    slideshowRepeat->setChecked(true);
    slideshowRandom->setChecked(true);
    slideshow10Seconds->setChecked(true);
    slideshow15Seconds->setChecked(true);
    folderBoundary->setCurrentIndex(folderBoundary->findData(
        static_cast<int>(ketupaview::NavigationBoundary::Wrap)));
    archiveBoundary->setCurrentIndex(archiveBoundary->findData(
        static_cast<int>(ketupaview::NavigationBoundary::Stop)));
    backButton->setCurrentIndex(backButton->findData(
        static_cast<int>(ketupaview::MouseAction::NextPage)));
    forwardButton->setCurrentIndex(forwardButton->findData(
        static_cast<int>(ketupaview::MouseAction::PreviousCollection)));
    moveWindow->setChecked(true);
    panAfterZoom->setChecked(false);
    rememberPosition->setChecked(true);
    showWindowBorder->setChecked(true);
    showBorderUnfocused->setChecked(true);
    blendBorderUnfocused->setChecked(false);
    borderWidth->setValue(8);
    chromeOpacity->setValue(63);
    imageOverlayOpacity->setValue(42);
    navigationHideDelay->setValue(11);
    mediaControlOpacity->setValue(54);
    enableNotifications->setChecked(false);
    notificationOpacity->setValue(61);
    scalingMode->setCurrentIndex(
        scalingMode->findData(static_cast<int>(ketupaview::ImageScalingMode::Smooth)));
    archiveImageLimit->setValue(0);
    overallCacheBudget->setValue(512);
    ok &= check(!advancedCacheControls->isChecked() && overallCacheBudget->isEnabled() &&
                    !decodedCacheBudget->isEnabled() && decodedCacheBudget->value() == 372 &&
                    !scaledCacheBudget->isEnabled() && scaledCacheBudget->value() == 93 &&
                    !listingCacheBudget->isEnabled() && listingCacheBudget->value() == 47,
                "overall budget updates disabled per-cache fields proportionally");
    advancedCacheControls->setChecked(true);
    ok &= check(!overallCacheBudget->isEnabled() && decodedCacheBudget->isEnabled() &&
                    scaledCacheBudget->isEnabled() && listingCacheBudget->isEnabled() &&
                    decodedCacheBudget->value() == 256 && scaledCacheBudget->value() == 64 &&
                    listingCacheBudget->value() == 32,
                "advanced mode enables manual limits and disables the overall budget");
    decodedCacheBudget->setValue(128);
    scaledCacheBudget->setValue(32);
    listingCacheBudget->setValue(16);
    advancedCacheControls->setChecked(false);
    ok &= check(overallCacheBudget->isEnabled() && !decodedCacheBudget->isEnabled() &&
                    !scaledCacheBudget->isEnabled() && !listingCacheBudget->isEnabled(),
                "overall mode enables the aggregate and disables individual limits");
    ok &= check(decodedCacheBudget->value() == 372 && scaledCacheBudget->value() == 93 &&
                    listingCacheBudget->value() == 47,
                "switching to overall mode displays its proportional allocation");
    advancedCacheControls->setChecked(true);
    ok &= check(decodedCacheBudget->value() == 128 && scaledCacheBudget->value() == 32 &&
                    listingCacheBudget->value() == 16,
                "manual cache limits survive switching between modes");
    keepMenuBarVisible->setChecked(false);
    ok &= check(menuBarDelay->isEnabled(),
                "menu hide delay is enabled only when auto-hide is enabled");
    menuBarDelay->setValue(5);
    hideTitleBarWithMenuBar->setChecked(false);
    compactCounterPosition->setCurrentIndex(compactCounterPosition->findData(
        static_cast<int>(ketupaview::CompactCounterPosition::TopRight)));
    imageInformationPosition->setCurrentIndex(imageInformationPosition->findData(
        static_cast<int>(ketupaview::ImageInformationPosition::TopRight)));
    showCompactImageCounter->setChecked(false);
    hideStatusBarWithMenuBar->setChecked(false);
    showNavigationControls->setChecked(false);
    appearanceMode->setCurrentIndex(
        appearanceMode->findData(static_cast<int>(ketupaview::AppearanceMode::Light)));
    languageCombo->setCurrentIndex(languageCombo->findData(QStringLiteral("it")));
    useCustomCanvasBackground->setChecked(true);
    canvasBackgroundColor->setText(QStringLiteral("#334455"));
    buttonBox->button(QDialogButtonBox::Ok)->click();
    const auto edited = dialog.preferences();
    ok &= check(dialog.result() == QDialog::Accepted &&
                    edited.keyboardShortcuts.value(QStringLiteral("nextPageAction")) ==
                        QStringLiteral("Alt+N") &&
                    edited.keyboardShortcuts.value(QStringLiteral("nextCollectionAction")) ==
                        QStringLiteral("Alt+Right") &&
                    edited.keyboardShortcuts.value(
                        QStringLiteral("showExifInformationAction")) == QStringLiteral("Alt+I") &&
                    edited.keyboardShortcuts.value(
                        QStringLiteral("deleteCurrentFileAction")) ==
                        QKeySequence(QStringLiteral("Alt+Delete"))
                            .toString(QKeySequence::PortableText) &&
                    edited.keyboardShortcuts.value(
                        QStringLiteral("openNewInstanceAction")) == QStringLiteral("Alt+M") &&
                    edited.keyboardShortcuts.value(
                        QStringLiteral("closeCurrentSourceAction")) == QStringLiteral("Alt+W") &&
                    edited.keyboardShortcuts.value(QStringLiteral("slideshowStopAction")) ==
                        QStringLiteral("Alt+0") &&
                    edited.keyboardShortcuts.value(QStringLiteral("slideshowInterval1Action")) ==
                        QStringLiteral("Alt+1"),
                "keyboard editor applies distinct page and collection shortcuts");
    ok &= check(edited.slideshowRepeat && edited.slideshowRandom &&
                    edited.slideshowAdditionalIntervalsSeconds == QList<int>{10, 15},
                "slideshow repeat, random, and optional longer intervals are configurable");
    ok &= check(edited.folderPageBoundary == ketupaview::NavigationBoundary::Wrap &&
                    edited.archivePageBoundary == ketupaview::NavigationBoundary::Stop,
                "folder and archive end behavior are independently configurable");
    ok &= check(edited.moveWindowByDraggingImage,
                "view preference enables moving the window by dragging the image");
    ok &= check(!edited.enableImagePanningAfterZoom,
                "panning-after-zoom preference can be turned off");
    ok &= check(edited.rememberCollectionPosition && edited.showWindowBorder &&
                    edited.showBorderWhenUnfocused && edited.windowBorderWidth == 8 &&
                    edited.chromeOpacityPercent == 63 &&
                    edited.imageOverlayOpacityPercent == 42 &&
                    !edited.showNavigationControls &&
                    edited.navigationControlHideDelaySeconds == 11 &&
                    edited.mediaControlOpacityPercent == 54 &&
                    !edited.enableNotifications && edited.notificationOpacityPercent == 61 &&
                    !edited.blendBorderIntoWindowWhenUnfocused &&
                     edited.imageScalingMode == ketupaview::ImageScalingMode::Smooth &&
                     edited.archiveImageEntryLimitMiB == 0 &&
                     edited.overallCacheBudgetMiB == 512 &&
                     edited.advancedCacheSizeControls &&
                     edited.decodedImageCacheMiB == 128 &&
                     edited.scaledImageCacheMiB == 32 &&
                     edited.collectionListingCacheMiB == 16,
                "collection, window, scaling, archive, and cache settings are configurable");
    ok &= check(!edited.alwaysShowMenuBar && edited.menuBarHideDelaySeconds == 5,
                "menu bar auto-hide delay is configurable in whole seconds");
    ok &= check(!edited.hideTitleBarWithMenuBar,
                "title-bar auto-hide preference is independently configurable");
    ok &= check(!edited.hideStatusBarWithMenuBar && !edited.showCompactImageCounter &&
                    edited.compactCounterPosition ==
                        ketupaview::CompactCounterPosition::TopRight &&
                    edited.imageInformationPosition ==
                        ketupaview::ImageInformationPosition::TopRight,
                "status-bar auto-hide, compact counter, and its position are configurable");
    ok &= check(edited.appearanceMode == ketupaview::AppearanceMode::Light &&
                    edited.language == QStringLiteral("it") &&
                    edited.useCustomCanvasBackgroundColor &&
                    edited.backgroundColor == QStringLiteral("#334455"),
                "light appearance and custom canvas color are configurable");
    ok &= check(ketupaview::mouseAction(edited, ketupaview::MouseInput::BackButton) ==
                    ketupaview::MouseAction::NextPage &&
                    ketupaview::mouseAction(edited, ketupaview::MouseInput::ForwardButton) ==
                        ketupaview::MouseAction::PreviousCollection,
                "mouse editor applies independent X/Y actions");

    if (keepMenuBarVisible != nullptr && menuBarDelay != nullptr &&
        imageOverlayOpacity != nullptr && chromeOpacity != nullptr) {
        auto *viewForm = qobject_cast<QFormLayout *>(menuBarDelay->parentWidget()->layout());
        int menuRow = -1;
        int delayRow = -1;
        int imageOverlayRow = -1;
        int chromeRow = -1;
        if (viewForm != nullptr) {
            QFormLayout::ItemRole role;
            viewForm->getWidgetPosition(keepMenuBarVisible, &menuRow, &role);
            viewForm->getWidgetPosition(menuBarDelay, &delayRow, &role);
            viewForm->getWidgetPosition(imageOverlayOpacity, &imageOverlayRow, &role);
            viewForm->getWidgetPosition(chromeOpacity, &chromeRow, &role);
        }
        ok &= check(viewForm != nullptr && delayRow == menuRow + 1 &&
                        imageOverlayRow == delayRow + 1 &&
                        chromeRow == imageOverlayRow + 1,
                    "View places image overlay opacity before chrome background opacity");
    }

    PreferencesDialog resetDialog(defaults);
    ok &= check(preferences_test::waitForOsIntegrationIdle(resetDialog),
                "OS integration state is read in the background for a new dialog");
    auto *resetLanguage = resetDialog.findChild<QComboBox *>(QStringLiteral("languageCombo"));
    auto *resetMenuDelay = resetDialog.findChild<QSpinBox *>(
        QStringLiteral("menuBarHideDelaySeconds"));
    auto *resetKeepMenu = resetDialog.findChild<QCheckBox *>(
        QStringLiteral("keepMenuBarVisible"));
    if (resetKeepMenu != nullptr && resetMenuDelay != nullptr) {
        resetKeepMenu->setChecked(false);
        resetMenuDelay->setValue(12);
    }
    auto *resetButtons = resetDialog.findChild<QDialogButtonBox *>();
    auto *resetFolders = resetDialog.findChild<QCheckBox *>(QStringLiteral("osIntegrationFolders"));
    resetLanguage->setCurrentIndex(resetLanguage->findData(QStringLiteral("de")));
    if (resetFolders != nullptr && resetFolders->isEnabled()) {
        resetFolders->setChecked(!resetFolders->isChecked());
    }
    QPushButton *restoreDefaultsButton = nullptr;
    for (QPushButton *button : resetButtons->findChildren<QPushButton *>()) {
        if (button->text() == QStringLiteral("Restore defaults")) {
            restoreDefaultsButton = button;
            break;
        }
    }
    ok &= check(restoreDefaultsButton != nullptr,
                "Restore defaults button remains available");
    if (restoreDefaultsButton != nullptr) {
        restoreDefaultsButton->click();
    }
    ok &= check(restoreDefaultsButton != nullptr &&
                    resetLanguage->currentData().toString() == QStringLiteral("system") &&
                    resetMenuDelay != nullptr && resetMenuDelay->value() == 1 &&
                    !resetMenuDelay->isEnabled() && resetDialog.result() == 0,
                "Restore defaults selects system language without accepting the dialog");
    resetButtons->button(QDialogButtonBox::Cancel)->click();
    ok &= check(resetDialog.result() == QDialog::Rejected,
                "Cancel after Restore defaults still rejects the pending preference changes");
    const QString dataHome = qEnvironmentVariable("XDG_DATA_HOME");
    const QString folderServiceMenu = dataHome +
        QStringLiteral("/kio/servicemenus/ketupaview-folders.desktop");
    ok &= check(!QFileInfo::exists(folderServiceMenu),
                "Cancel and Restore defaults do not write or remove OS integration files");
    // ImageProcessingPage keeps manual per-cache values while advanced cache
    // controls are off: the fields show the derived split, the saved values
    // stay the user's, and re-enabling shows them again.
    {
        auto stashed = ketupaview::ViewerPreferences::defaults();
        PreferencesDialog stashDialog(stashed);
        auto *advanced =
            stashDialog.findChild<QCheckBox *>(QStringLiteral("advancedCacheSizeControls"));
        auto *decoded = stashDialog.findChild<QSpinBox *>(QStringLiteral("decodedImageCacheMiB"));
        auto *overall = stashDialog.findChild<QSpinBox *>(QStringLiteral("overallCacheBudgetMiB"));
        auto *stashButtons = stashDialog.findChild<QDialogButtonBox *>();
        bool stashOk = advanced != nullptr && decoded != nullptr && overall != nullptr &&
                       stashButtons != nullptr;
        if (stashOk) {
            advanced->setChecked(true);
            decoded->setValue(77);
            advanced->setChecked(false);
            const bool showsDerived = decoded->value() != 77 && !decoded->isEnabled() &&
                                      overall->isEnabled();
            advanced->setChecked(true);
            const bool restoresManual = decoded->value() == 77 && decoded->isEnabled();
            advanced->setChecked(false);
            stashButtons->button(QDialogButtonBox::Ok)->click();
            const auto saved = stashDialog.preferences();
            stashOk = showsDerived && restoresManual && !saved.advancedCacheSizeControls &&
                      saved.decodedImageCacheMiB == 77;
        }
        ok &= check(stashOk,
                    "manual cache sizes survive toggling advanced cache controls off and on");
    }

    // Diagnostics page: shows the stored logging settings, the log location,
    // writes edits back on OK, and Restore defaults resets them.
    {
        QTemporaryDir logDirectory;
        auto loggingPreferences = ketupaview::ViewerPreferences::defaults();
        loggingPreferences.logging = {true, ketupaview::LogLevel::Warning, 9, 5};
        const QString logFile = logDirectory.filePath(QStringLiteral("KetupaView.log"));
        PreferencesDialog loggingDialog(loggingPreferences, nullptr, {}, logFile);
        auto *enabled = loggingDialog.findChild<QCheckBox *>(QStringLiteral("loggingEnabled"));
        auto *level = loggingDialog.findChild<QComboBox *>(QStringLiteral("loggingLevel"));
        auto *size = loggingDialog.findChild<QSpinBox *>(QStringLiteral("loggingMaxFileSizeMiB"));
        auto *backups = loggingDialog.findChild<QSpinBox *>(QStringLiteral("loggingBackupCount"));
        auto *location = loggingDialog.findChild<QLabel *>(QStringLiteral("loggingFilePath"));
        auto *openFolder = loggingDialog.findChild<QPushButton *>(QStringLiteral("openLogFolder"));
        auto *performance =
            loggingDialog.findChild<QCheckBox *>(QStringLiteral("performanceDiagnosticsEnabled"));
        auto *reportFolder =
            loggingDialog.findChild<QLabel *>(QStringLiteral("performanceReportFolder"));
        auto *openReportFolder =
            loggingDialog.findChild<QPushButton *>(QStringLiteral("openPerformanceReportFolder"));
        const bool found = enabled != nullptr && level != nullptr && size != nullptr &&
                           backups != nullptr && location != nullptr && openFolder != nullptr &&
                           performance != nullptr && reportFolder != nullptr &&
                           openReportFolder != nullptr;
        ok &= check(found, "Diagnostics page offers the logging controls and log location");
        if (found) {
            ok &= check(enabled->isChecked() &&
                            level->currentData().toInt() ==
                                static_cast<int>(ketupaview::LogLevel::Warning) &&
                            size->value() == 9 && backups->value() == 5 &&
                            location->text() == QDir::toNativeSeparators(logFile) &&
                            openFolder->isEnabled(),
                        "Diagnostics page shows the stored logging settings");
            ok &= check(!performance->isChecked() &&
                            reportFolder->text() ==
                                QDir::toNativeSeparators(
                                    logDirectory.filePath(QStringLiteral("diagnostics"))) &&
                            !openReportFolder->isEnabled(),
                        "performance diagnostics start off; their report folder is shown beside "
                        "the log and can be opened once it exists");
            performance->setChecked(true);
            enabled->setChecked(false);
            ok &= check(!level->isEnabled() && !size->isEnabled() && !backups->isEnabled(),
                        "turning logging off disables its options");
            enabled->setChecked(true);
            level->setCurrentIndex(level->findData(static_cast<int>(ketupaview::LogLevel::Debug)));
            size->setValue(1000);
            backups->setValue(0);
            loggingDialog.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
            const auto saved = loggingDialog.preferences().logging;
            ok &= check(saved.enabled && saved.level == ketupaview::LogLevel::Debug &&
                            saved.maxFileSizeMiB == ketupaview::MaximumLogFileSizeMiB &&
                            saved.backupCount == 0 && saved.performanceDiagnostics,
                        "edited logging settings are returned on OK, within their limits");
        }
        auto measuringPreferences = loggingPreferences;
        measuringPreferences.logging.performanceDiagnostics = true;
        PreferencesDialog resetLoggingDialog(measuringPreferences, nullptr, {}, logFile);
        for (QAbstractButton *button :
             resetLoggingDialog.findChild<QDialogButtonBox *>()->buttons()) {
            if (button->text() == QStringLiteral("Restore defaults")) {
                button->click();
            }
        }
        resetLoggingDialog.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        ok &= check(resetLoggingDialog.preferences().logging == ketupaview::LoggingSettings{},
                    "Restore defaults resets the logging settings");
    }
    // The reading-position limit is edited on the General page (the minimum
    // means unlimited) and the clear button needs access to the positions.
    {
        ketupaview::ViewerPreferences limitPreferences = ketupaview::ViewerPreferences::defaults();
        PreferencesDialog withoutAccess(limitPreferences);
        auto *limitBox =
            withoutAccess.findChild<QSpinBox *>(QStringLiteral("rememberedPositionLimit"));
        auto *clearWithoutAccess =
            withoutAccess.findChild<QPushButton *>(QStringLiteral("clearRememberedPositions"));
        ok &= check(limitBox != nullptr && limitBox->value() == limitBox->minimum() &&
                        limitBox->text() == limitBox->specialValueText() &&
                        clearWithoutAccess != nullptr && !clearWithoutAccess->isEnabled(),
                    "the position limit starts unlimited; clearing needs position access");
        RememberedPositionsAccess access;
        access.count = [](std::function<void(int)> done) { done(0); };
        access.clear = [](std::function<void(int)> done) { done(0); };
        PreferencesDialog withAccess(limitPreferences, nullptr, {}, {}, std::move(access));
        auto *clearWithAccess =
            withAccess.findChild<QPushButton *>(QStringLiteral("clearRememberedPositions"));
        auto *editedLimit =
            withAccess.findChild<QSpinBox *>(QStringLiteral("rememberedPositionLimit"));
        auto *buttons = withAccess.findChild<QDialogButtonBox *>();
        if (clearWithAccess != nullptr && editedLimit != nullptr && buttons != nullptr) {
            editedLimit->setValue(250);
            buttons->button(QDialogButtonBox::Ok)->click();
        }
        ok &= check(clearWithAccess != nullptr && clearWithAccess->isEnabled() &&
                        withAccess.preferences().rememberedPositionLimit == 250,
                    "an edited position limit is returned with the preferences");
    }

    return ok ? 0 : 2;
}
