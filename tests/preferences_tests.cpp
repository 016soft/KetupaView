#include <ketupaview/core/system_memory.h>
#include <ketupaview/core/viewer_preferences.h>

#include <QFile>
#include <QTemporaryDir>

#include <cstdint>
#include <iostream>
#include <utility>

namespace {

bool check(bool condition, const char *description)
{
    if (!condition) {
        std::cerr << "FAIL: " << description << '\n';
        return false;
    }
    std::cout << "PASS: " << description << '\n';
    return true;
}

} // namespace

int main()
{
    bool ok = true;
    // The default cache budget depends on the machine's RAM (CI runners can
    // have less than the 5.5 GiB the 352 MiB default needs), so these checks
    // pin a machine with more RAM than the largest budget; the RAM fallback
    // has its own checks below.
    constexpr std::int64_t LargeMachineMiB = 2LL * ketupaview::MaximumOverallCacheBudgetMiB;
    const auto defaults = ketupaview::ViewerPreferences::defaults(LargeMachineMiB);

    // Pins every keyboard command's persisted ID, default shortcut and English
    // display name, so moving the command table cannot change behavior.
    {
        struct ExpectedCommand {
            const char *id;
            const char *shortcut;
            const char *name;
        };
        const ExpectedCommand expected[] = {
            {"openImageAction", "Ctrl+O", "Open image"},
            {"openFolderAction", "Ctrl+Shift+O", "Open folder"},
            {"openNewInstanceAction", "", "Open as new instance"},
            {"closeCurrentSourceAction", "", "Close"},
            {"deleteCurrentFileAction", "Delete", "Delete current file"},
            {"preferencesAction", "Ctrl+Comma", "Preferences"},
            {"showExifInformationAction", "I", "Show EXIF information"},
            {"previousPageAction", "Left", "Previous image/page"},
            {"nextPageAction", "Right", "Next image/page"},
            {"previousCollectionAction", "Ctrl+Left", "Previous folder/archive"},
            {"nextCollectionAction", "Ctrl+Right", "Next folder/archive"},
            {"showThumbnailsAction", "T", "Thumbnails"},
            {"fitWindowAction", "F", "Fit to window"},
            {"fitWidthAction", "W", "Fit to width"},
            {"actualSizeAction", "1", "Actual size"},
            {"zoomInAction", "+", "Zoom in"},
            {"zoomOutAction", "-", "Zoom out"},
            {"rotateClockwiseAction", "R", "Rotate clockwise"},
            {"rotateCounterClockwiseAction", "Shift+R", "Rotate counter-clockwise"},
            {"flipHorizontalAction", "H", "Flip horizontally"},
            {"flipVerticalAction", "V", "Flip vertically"},
            {"toggleFullscreenAction", "F11", "Toggle fullscreen"},
            {"leaveFullscreenAction", "Esc", "Escape / close action"},
            {"slideshowStopAction", "Ctrl+0", "Stop slideshow"},
            {"slideshowInterval1Action", "Ctrl+1", "Slideshow: 1 second(s)"},
            {"slideshowInterval2Action", "Ctrl+2", "Slideshow: 2 second(s)"},
            {"slideshowInterval3Action", "Ctrl+3", "Slideshow: 3 second(s)"},
            {"slideshowInterval4Action", "Ctrl+4", "Slideshow: 4 second(s)"},
            {"slideshowInterval5Action", "Ctrl+5", "Slideshow: 5 second(s)"},
            {"slideshowInterval6Action", "Ctrl+6", "Slideshow: 6 second(s)"},
            {"slideshowInterval7Action", "Ctrl+7", "Slideshow: 7 second(s)"},
            {"slideshowInterval8Action", "Ctrl+8", "Slideshow: 8 second(s)"},
            {"slideshowInterval9Action", "Ctrl+9", "Slideshow: 9 second(s)"},
        };
        bool shortcutsMatch = defaults.keyboardShortcuts.size() ==
                              static_cast<qsizetype>(std::size(expected));
        bool namesMatch = true;
        for (const ExpectedCommand &command : expected) {
            const QString id = QString::fromLatin1(command.id);
            shortcutsMatch &= defaults.keyboardShortcuts.contains(id) &&
                              defaults.keyboardShortcuts.value(id) ==
                                  QString::fromLatin1(command.shortcut);
            // Without a translator the plural form keeps its "(s)" source text.
            namesMatch &= ketupaview::commandName(id) == QString::fromLatin1(command.name);
        }
        ok &= check(shortcutsMatch,
                    "default shortcuts cover exactly the known commands with stable IDs");
        ok &= check(namesMatch, "every keyboard command has its stable English display name");
        ok &= check(ketupaview::commandName(QStringLiteral("unknownAction")) ==
                        QStringLiteral("unknownAction"),
                    "unknown command IDs display as themselves");
    }
    ok &= check(!defaults.showTooltips && defaults.moveWindowByDraggingImage &&
                    defaults.language == QStringLiteral("system") &&
                    defaults.enableImagePanningAfterZoom &&
                    !defaults.rememberCollectionPosition && !defaults.showWindowBorder &&
                    !defaults.showBorderWhenUnfocused &&
                    defaults.blendBorderIntoWindowWhenUnfocused &&
                     defaults.windowBorderWidth == 5 &&
                     defaults.windowBorderColor == QStringLiteral("#00FFFF") &&
                    defaults.menuBarHideDelaySeconds == 1 &&
                    defaults.chromeOpacityPercent == 100 &&
                    defaults.imageOverlayOpacityPercent == 70 &&
                     defaults.showNavigationControls &&
                     defaults.navigationControlHideDelaySeconds == 3 &&
                     defaults.mediaControlOpacityPercent == 90 &&
                     defaults.enableNotifications &&
                     defaults.notificationOpacityPercent == 90 &&
                     defaults.appearanceMode == ketupaview::AppearanceMode::Dark &&
                     !defaults.slideshowRepeat && !defaults.slideshowRandom &&
                     defaults.slideshowAdditionalIntervalsSeconds.isEmpty() &&
                    !defaults.useCustomCanvasBackgroundColor &&
                      defaults.imageScalingMode == ketupaview::ImageScalingMode::HighQuality &&
                      defaults.archiveImageEntryLimitMiB == 256 &&
                      defaults.overallCacheBudgetMiB == 352 &&
                      !defaults.advancedCacheSizeControls &&
                      defaults.decodedImageCacheMiB == 256 &&
                      defaults.scaledImageCacheMiB == 64 &&
                      defaults.collectionListingCacheMiB == 32 &&
                    defaults.hideTitleBarWithMenuBar && defaults.hideStatusBarWithMenuBar &&
                    defaults.showCompactImageCounter &&
                     defaults.compactCounterPosition ==
                         ketupaview::CompactCounterPosition::BottomLeft &&
                     !defaults.showExifInformation &&
                     defaults.imageInformationPosition ==
                         ketupaview::ImageInformationPosition::TopLeft &&
                     defaults.keyboardShortcuts.value(
                          QStringLiteral("showExifInformationAction")) == QStringLiteral("I") &&
                       defaults.keyboardShortcuts.value(
                           QStringLiteral("deleteCurrentFileAction")) == QStringLiteral("Delete") &&
                       defaults.keyboardShortcuts.value(
                           QStringLiteral("openNewInstanceAction")).isEmpty() &&
                       defaults.keyboardShortcuts.value(
                           QStringLiteral("closeCurrentSourceAction")).isEmpty() &&
                      defaults.keyboardShortcuts.value(QStringLiteral("nextCollectionAction")) ==
                          QStringLiteral("Ctrl+Right") &&
                      defaults.keyboardShortcuts.value(QStringLiteral("slideshowStopAction")) ==
                          QStringLiteral("Ctrl+0") &&
                      defaults.keyboardShortcuts.value(QStringLiteral("slideshowInterval9Action")) ==
                          QStringLiteral("Ctrl+9") &&
                     defaults.keyboardShortcuts.value(QStringLiteral("zoomInAction")) ==
                         QStringLiteral("+") &&
                     defaults.keyboardShortcuts.value(QStringLiteral("zoomOutAction")) ==
                         QStringLiteral("-") &&
                    ketupaview::mouseAction(defaults, ketupaview::MouseInput::BackButton) ==
                        ketupaview::MouseAction::PreviousCollection &&
                    ketupaview::mouseAction(defaults, ketupaview::MouseInput::ForwardButton) ==
                        ketupaview::MouseAction::NextCollection &&
                    ketupaview::mouseAction(defaults, ketupaview::MouseInput::WheelUp) ==
                        ketupaview::MouseAction::PreviousPage &&
                    ketupaview::mouseAction(defaults, ketupaview::MouseInput::WheelDown) ==
                        ketupaview::MouseAction::NextPage,
                 "defaults set requested view and mouse actions while retaining other mappings");
    const auto defaultCacheBudgets =
        ketupaview::imageCacheBudgetsForMiB(defaults.overallCacheBudgetMiB);
    ok &= check(defaultCacheBudgets.decodedImagesKiB == 256 * 1024 &&
                    defaultCacheBudgets.scaledImagesKiB == 64 * 1024 &&
                    defaultCacheBudgets.collectionListingsKiB == 32 * 1024,
                "default overall cache budget preserves the existing per-cache limits");
    const auto expandedCacheBudgets = ketupaview::imageCacheBudgetsForMiB(512);
    ok &= check(expandedCacheBudgets.decodedImagesKiB + expandedCacheBudgets.scaledImagesKiB +
                        expandedCacheBudgets.collectionListingsKiB == 512 * 1024 &&
                    expandedCacheBudgets.decodedImagesKiB > defaultCacheBudgets.decodedImagesKiB,
                "overall cache budgets distribute the requested KiB across all caches");
    const auto expandedAllocations =
        ketupaview::imageCacheAllocationsMiBForOverallBudget(512);
    ok &= check(expandedAllocations.decodedImages == 372 &&
                    expandedAllocations.scaledImages == 93 &&
                    expandedAllocations.collectionListings == 47,
                "overall budget display uses whole-MiB allocations that sum to the target");
    const auto manualCacheBudgets = ketupaview::imageCacheBudgetsForIndividualMiB(128, 32, 16);
    ok &= check(manualCacheBudgets.decodedImagesKiB == 128 * 1024 &&
                    manualCacheBudgets.scaledImagesKiB == 32 * 1024 &&
                    manualCacheBudgets.collectionListingsKiB == 16 * 1024,
                "advanced cache budgets independently set each cache ceiling");
    const auto disabledCacheBudgets = ketupaview::imageCacheBudgetsForMiB(0);
    ok &= check(disabledCacheBudgets.decodedImagesKiB == 0 &&
                    disabledCacheBudgets.scaledImagesKiB == 0 &&
                    disabledCacheBudgets.collectionListingsKiB == 0,
                "zero overall cache budget disables all three caches");

    QTemporaryDir directory;
    if (!directory.isValid()) {
        return 1;
    }
    const QString settingsPath = directory.filePath(QStringLiteral("preferences.ini"));
    {
        QSettings freshSettings(settingsPath, QSettings::IniFormat);
        const auto fresh = ketupaview::ViewerPreferences::load(freshSettings, LargeMachineMiB);
        ok &= check(!fresh.showTooltips && fresh.moveWindowByDraggingImage &&
                        fresh.enableImagePanningAfterZoom &&
                        !fresh.rememberCollectionPosition && !fresh.showWindowBorder &&
                        !fresh.slideshowRepeat && !fresh.slideshowRandom &&
                        fresh.slideshowAdditionalIntervalsSeconds.isEmpty() &&
                         fresh.blendBorderIntoWindowWhenUnfocused &&
                         fresh.windowBorderWidth == 5 &&
                          fresh.menuBarHideDelaySeconds == 1 &&
                          fresh.chromeOpacityPercent == 100 &&
                           fresh.imageOverlayOpacityPercent == 70 &&
                            fresh.showNavigationControls &&
                            fresh.navigationControlHideDelaySeconds == 3 &&
                           fresh.mediaControlOpacityPercent == 90 &&
                           fresh.enableNotifications &&
                           fresh.notificationOpacityPercent == 90 &&
                         fresh.appearanceMode == ketupaview::AppearanceMode::Dark &&
                         !fresh.useCustomCanvasBackgroundColor &&
                         fresh.imageScalingMode == ketupaview::ImageScalingMode::HighQuality &&
                          fresh.archiveImageEntryLimitMiB == 256 &&
                          fresh.overallCacheBudgetMiB == 352 &&
                          !fresh.advancedCacheSizeControls &&
                          fresh.decodedImageCacheMiB == 256 &&
                          fresh.scaledImageCacheMiB == 64 &&
                          fresh.collectionListingCacheMiB == 32 &&
                        fresh.hideTitleBarWithMenuBar && fresh.hideStatusBarWithMenuBar &&
                        fresh.showCompactImageCounter &&
                         fresh.compactCounterPosition ==
                             ketupaview::CompactCounterPosition::BottomLeft &&
                         !fresh.showExifInformation &&
                         fresh.imageInformationPosition ==
                             ketupaview::ImageInformationPosition::TopLeft &&
                         ketupaview::mouseAction(fresh, ketupaview::MouseInput::WheelUp) ==
                            ketupaview::MouseAction::PreviousPage &&
                        ketupaview::mouseAction(fresh, ketupaview::MouseInput::WheelDown) ==
                            ketupaview::MouseAction::NextPage,
                    "new settings files load the updated defaults");
    }
    {
        QSettings settings(settingsPath, QSettings::IniFormat);
        auto edited = defaults;
        edited.language = QStringLiteral("it");
        edited.rememberLastDirectory = false;
        edited.rememberCollectionPosition = true;
        edited.slideshowRepeat = true;
        edited.slideshowRandom = true;
        edited.slideshowAdditionalIntervalsSeconds = {15, 90, 15, 77};
        edited.alwaysOnTop = true;
        edited.borderlessWindow = true;
        edited.showWindowBorder = true;
        edited.showBorderWhenUnfocused = true;
        edited.blendBorderIntoWindowWhenUnfocused = false;
        edited.windowBorderWidth = 8;
        edited.windowBorderColor = QStringLiteral("#12ABEF");
        edited.menuBarHideDelaySeconds = 7;
        edited.chromeOpacityPercent = 63;
        edited.imageOverlayOpacityPercent = 42;
        edited.showNavigationControls = false;
        edited.navigationControlHideDelaySeconds = 11;
        edited.mediaControlOpacityPercent = 54;
        edited.unloadVideoPlayerWhenIdle = true;
        edited.pauseVideoOnClick = false;
        edited.videoPlayerUnloadDelaySeconds = 45;
        edited.enableNotifications = false;
        edited.notificationOpacityPercent = 61;
        edited.appearanceMode = ketupaview::AppearanceMode::Light;
        edited.useCustomCanvasBackgroundColor = true;
        edited.backgroundColor = QStringLiteral("#334455");
        edited.hideTitleBarWithMenuBar = false;
        edited.hideStatusBarWithMenuBar = false;
        edited.showCompactImageCounter = false;
        edited.compactCounterPosition = ketupaview::CompactCounterPosition::TopRight;
        edited.showExifInformation = true;
        edited.imageInformationPosition = ketupaview::ImageInformationPosition::TopRight;
        edited.moveWindowByDraggingImage = true;
        edited.enableImagePanningAfterZoom = false;
        edited.folderPageBoundary = ketupaview::NavigationBoundary::Wrap;
        edited.archivePageBoundary = ketupaview::NavigationBoundary::Stop;
        edited.collectionBoundary = ketupaview::NavigationBoundary::Stop;
        edited.escapeBehavior = ketupaview::EscapeBehavior::CloseWindow;
        edited.filePicker = ketupaview::FilePickerMode::BuiltIn;
        edited.thumbnailCache = ketupaview::ThumbnailCacheMode::ClearOnClose;
        edited.thumbnailCacheLimitMiB = 2048;
        edited.autoOrientation = false;
        edited.imageScalingMode = ketupaview::ImageScalingMode::Fast;
        edited.archiveImageEntryLimitMiB = 768;
        edited.overallCacheBudgetMiB = 512;
        edited.advancedCacheSizeControls = true;
        edited.decodedImageCacheMiB = 128;
        edited.scaledImageCacheMiB = 32;
        edited.collectionListingCacheMiB = 16;
        edited.keyboardShortcuts[QStringLiteral("nextCollectionAction")] = QStringLiteral("Alt+N");
        edited.keyboardShortcuts[QStringLiteral("slideshowInterval1Action")] =
            QStringLiteral("Alt+1");
        edited.keyboardShortcuts[QStringLiteral("showExifInformationAction")] =
            QStringLiteral("Alt+I");
        edited.keyboardShortcuts[QStringLiteral("deleteCurrentFileAction")] =
            QStringLiteral("Alt+Delete");
        edited.keyboardShortcuts[QStringLiteral("openNewInstanceAction")] = QStringLiteral("Alt+M");
        edited.keyboardShortcuts[QStringLiteral("closeCurrentSourceAction")] = QStringLiteral("Alt+W");
        edited.mouseActions[static_cast<int>(ketupaview::MouseInput::BackButton)] =
            ketupaview::MouseAction::NextPage;
        edited.mouseActions[static_cast<int>(ketupaview::MouseInput::WheelDown)] =
            ketupaview::MouseAction::PreviousCollection;
        edited.save(settings);
        settings.sync();
        ok &= check(settings.status() == QSettings::NoError, "preferences serialize to INI without error");
    }

    {
        // QSettings caches a parsed file per path within one process, so the
        // load above never reads the INI text back. A copy at a new path is
        // parsed from disk, as after a restart.
        const QString restartedPath = directory.filePath(QStringLiteral("restarted.ini"));
        ok &= check(QFile::copy(settingsPath, restartedPath),
                    "the saved settings file can be copied");
        QSettings restartedSettings(restartedPath, QSettings::IniFormat);
        const auto restarted = ketupaview::ViewerPreferences::load(restartedSettings);
        ok &= check(restarted.alwaysOnTop && restarted.rememberCollectionPosition &&
                        !restarted.rememberLastDirectory &&
                        restarted.language == QStringLiteral("it") &&
                        restarted.escapeBehavior == ketupaview::EscapeBehavior::CloseWindow &&
                        restarted.filePicker == ketupaview::FilePickerMode::BuiltIn &&
                        restarted.thumbnailCache ==
                            ketupaview::ThumbnailCacheMode::ClearOnClose &&
                        restarted.thumbnailCacheLimitMiB == 2048 &&
                        restarted.folderPageBoundary == ketupaview::NavigationBoundary::Wrap,
                    "general preferences survive a restart (the INI file parsed from disk)");

        // Earlier versions wrote "general/" keys, stored as [%General].
        const QString earlierPath = directory.filePath(QStringLiteral("earlier.ini"));
        QFile earlier(earlierPath);
        ok &= check(earlier.open(QIODevice::WriteOnly) &&
                        earlier.write("[%General]\nalwaysOnTop=true\n"
                                      "rememberCollectionPosition=true\n") > 0,
                    "an earlier settings file can be written");
        earlier.close();
        QSettings earlierSettings(earlierPath, QSettings::IniFormat);
        const auto loaded = ketupaview::ViewerPreferences::load(earlierSettings);
        ok &= check(loaded.alwaysOnTop && loaded.rememberCollectionPosition,
                    "general preferences of earlier settings files load");
    }
    QSettings restoredSettings(settingsPath, QSettings::IniFormat);
    const auto restored = ketupaview::ViewerPreferences::load(restoredSettings);
    ok &= check(!restored.rememberLastDirectory && restored.rememberCollectionPosition &&
                    restored.language == QStringLiteral("it") &&
                    restored.alwaysOnTop &&
                    restored.slideshowRepeat && restored.slideshowRandom &&
                    restored.slideshowAdditionalIntervalsSeconds == QList<int>{15, 90} &&
                    restored.borderlessWindow &&
                    restored.showWindowBorder && restored.showBorderWhenUnfocused &&
                    !restored.blendBorderIntoWindowWhenUnfocused &&
                    restored.windowBorderWidth == 8 &&
                    restored.windowBorderColor == QStringLiteral("#12ABEF") &&
                      restored.menuBarHideDelaySeconds == 7 &&
                      restored.chromeOpacityPercent == 63 &&
                      restored.imageOverlayOpacityPercent == 42 &&
                      !restored.showNavigationControls &&
                       restored.navigationControlHideDelaySeconds == 11 &&
                       restored.mediaControlOpacityPercent == 54 &&
                       restored.unloadVideoPlayerWhenIdle && !restored.pauseVideoOnClick &&
                       restored.videoPlayerUnloadDelaySeconds == 45 &&
                       !restored.enableNotifications &&
                       restored.notificationOpacityPercent == 61 &&
                     restored.appearanceMode == ketupaview::AppearanceMode::Light &&
                     restored.useCustomCanvasBackgroundColor &&
                     restored.backgroundColor == QStringLiteral("#334455") &&
                     !restored.hideTitleBarWithMenuBar && !restored.hideStatusBarWithMenuBar &&
                    !restored.showCompactImageCounter &&
                     restored.compactCounterPosition ==
                         ketupaview::CompactCounterPosition::TopRight &&
                     restored.showExifInformation &&
                     restored.imageInformationPosition ==
                          ketupaview::ImageInformationPosition::TopRight &&
                     restored.moveWindowByDraggingImage &&
                     !restored.enableImagePanningAfterZoom &&
                    restored.folderPageBoundary == ketupaview::NavigationBoundary::Wrap &&
                    restored.archivePageBoundary == ketupaview::NavigationBoundary::Stop &&
                    restored.collectionBoundary == ketupaview::NavigationBoundary::Stop &&
                    restored.escapeBehavior == ketupaview::EscapeBehavior::CloseWindow &&
                     !restored.autoOrientation &&
                     restored.imageScalingMode == ketupaview::ImageScalingMode::Fast &&
                      restored.archiveImageEntryLimitMiB == 768 &&
                      restored.overallCacheBudgetMiB == 512 &&
                      restored.advancedCacheSizeControls &&
                      restored.decodedImageCacheMiB == 128 &&
                      restored.scaledImageCacheMiB == 32 &&
                      restored.collectionListingCacheMiB == 16,
                "general, view, and image settings survive a reload");
    ok &= check(restored.keyboardShortcuts.value(QStringLiteral("nextCollectionAction")) ==
                    QStringLiteral("Alt+N") &&
                    restored.keyboardShortcuts.value(QStringLiteral("slideshowInterval1Action")) ==
                        QStringLiteral("Alt+1") &&
                     restored.keyboardShortcuts.value(
                         QStringLiteral("showExifInformationAction")) == QStringLiteral("Alt+I") &&
                     restored.keyboardShortcuts.value(
                          QStringLiteral("deleteCurrentFileAction")) == QStringLiteral("Alt+Delete") &&
                      restored.keyboardShortcuts.value(
                          QStringLiteral("openNewInstanceAction")) == QStringLiteral("Alt+M") &&
                      restored.keyboardShortcuts.value(
                          QStringLiteral("closeCurrentSourceAction")) == QStringLiteral("Alt+W") &&
                    ketupaview::mouseAction(restored, ketupaview::MouseInput::BackButton) ==
                        ketupaview::MouseAction::NextPage &&
                    ketupaview::mouseAction(restored, ketupaview::MouseInput::WheelDown) ==
                        ketupaview::MouseAction::PreviousCollection,
                 "keyboard and mouse action assignments survive a reload");

    QSettings legacySettings(settingsPath, QSettings::IniFormat);
    legacySettings.remove(QStringLiteral("image/scalingMode"));
    legacySettings.setValue(QStringLiteral("image/smoothScaling"), false);
    const auto migratedScaling = ketupaview::ViewerPreferences::load(legacySettings);
    ok &= check(migratedScaling.imageScalingMode == ketupaview::ImageScalingMode::Fast,
                "legacy smooth-scaling settings migrate to the matching scaling mode");

    QSettings legacyAppearance(directory.filePath(QStringLiteral("legacy-appearance.ini")),
                               QSettings::IniFormat);
    legacyAppearance.setValue(QStringLiteral("view/backgroundColor"),
                              QStringLiteral("#202020"));
    const auto migratedDefaultBackground = ketupaview::ViewerPreferences::load(legacyAppearance);
    ok &= check(migratedDefaultBackground.appearanceMode == ketupaview::AppearanceMode::Dark &&
                    !migratedDefaultBackground.useCustomCanvasBackgroundColor,
                "legacy default background migrates to theme-controlled canvas color");
    legacyAppearance.setValue(QStringLiteral("view/backgroundColor"),
                              QStringLiteral("#ABCDEF"));
    const auto migratedCustomBackground = ketupaview::ViewerPreferences::load(legacyAppearance);
    ok &= check(migratedCustomBackground.useCustomCanvasBackgroundColor &&
                    migratedCustomBackground.backgroundColor == QStringLiteral("#ABCDEF"),
                "legacy non-default background migrates as a custom canvas override");

    QSettings invalidMenuDelaySettings(
        directory.filePath(QStringLiteral("invalid-menu-delay.ini")), QSettings::IniFormat);
    invalidMenuDelaySettings.setValue(QStringLiteral("view/menuBarHideDelaySeconds"), -3);
    ok &= check(ketupaview::ViewerPreferences::load(invalidMenuDelaySettings)
                        .menuBarHideDelaySeconds == 1,
                "invalid negative menu delay falls back to one second");
    invalidMenuDelaySettings.setValue(QStringLiteral("view/menuBarHideDelaySeconds"), 999);
    ok &= check(ketupaview::ViewerPreferences::load(invalidMenuDelaySettings)
                        .menuBarHideDelaySeconds == 60,
                "menu delay is limited to sixty seconds");
    invalidMenuDelaySettings.setValue(QStringLiteral("view/menuBarHideDelaySeconds"), 0);
    ok &= check(ketupaview::ViewerPreferences::load(invalidMenuDelaySettings)
                        .menuBarHideDelaySeconds == 0,
                "zero seconds allows immediate menu auto-hide");
    invalidMenuDelaySettings.setValue(QStringLiteral("view/menuBarHideDelaySeconds"),
                                      QStringLiteral("invalid"));
    ok &= check(ketupaview::ViewerPreferences::load(invalidMenuDelaySettings)
                        .menuBarHideDelaySeconds == 1,
                "non-numeric menu delay uses the default");

    QSettings invalidArchiveLimitSettings(
        directory.filePath(QStringLiteral("invalid-archive-limit.ini")), QSettings::IniFormat);
    invalidArchiveLimitSettings.setValue(QStringLiteral("image/archiveImageEntryLimitMiB"), -1);
    const auto invalidArchiveLimit =
        ketupaview::ViewerPreferences::load(invalidArchiveLimitSettings);
    ok &= check(invalidArchiveLimit.archiveImageEntryLimitMiB == 256,
                "invalid negative archive limits fall back to the safe default");

    QSettings invalidLanguageSettings(
        directory.filePath(QStringLiteral("invalid-language.ini")), QSettings::IniFormat);
    invalidLanguageSettings.setValue(ketupaview::generalSettingsKey(u"language"),
                                     QStringLiteral("unsupported"));
    ok &= check(ketupaview::ViewerPreferences::load(invalidLanguageSettings).language ==
                    QStringLiteral("system"),
                "unsupported language codes fall back to system mode");
    invalidLanguageSettings.setValue(ketupaview::generalSettingsKey(u"language"), QString());
    ok &= check(ketupaview::ViewerPreferences::load(invalidLanguageSettings).language ==
                    QStringLiteral("system"),
                "empty language codes fall back to system mode");
    const QStringList validLanguages{QStringLiteral("system"), QStringLiteral("en"),
                                     QStringLiteral("hu"), QStringLiteral("ja"),
                                     QStringLiteral("de"), QStringLiteral("it")};
    bool languageRoundTrips = true;
    for (const QString &language : validLanguages) {
        auto selected = defaults;
        selected.language = language;
        selected.save(invalidLanguageSettings);
        languageRoundTrips &=
            ketupaview::ViewerPreferences::load(invalidLanguageSettings).language == language;
    }
    ok &= check(languageRoundTrips,
                "all supported stable language codes round-trip through QSettings");

    QSettings invalidCacheBudgetSettings(
        directory.filePath(QStringLiteral("invalid-cache-budget.ini")), QSettings::IniFormat);
    invalidCacheBudgetSettings.setValue(QStringLiteral("image/overallCacheBudgetMiB"), -1);
    const auto invalidCacheBudget =
        ketupaview::ViewerPreferences::load(invalidCacheBudgetSettings, LargeMachineMiB);
    ok &= check(invalidCacheBudget.overallCacheBudgetMiB ==
                    ketupaview::DefaultOverallCacheBudgetMiB,
                "invalid negative overall cache budgets fall back to the default");
    invalidCacheBudgetSettings.setValue(QStringLiteral("image/overallCacheBudgetMiB"),
                                        ketupaview::MaximumOverallCacheBudgetMiB + 1);
    const auto oversizedCacheBudget =
        ketupaview::ViewerPreferences::load(invalidCacheBudgetSettings, LargeMachineMiB);
    ok &= check(oversizedCacheBudget.overallCacheBudgetMiB ==
                    ketupaview::MaximumOverallCacheBudgetMiB,
                "overall cache budgets are clamped to the supported maximum");
    invalidCacheBudgetSettings.setValue(QStringLiteral("image/decodedImageCacheMiB"), -1);
    invalidCacheBudgetSettings.setValue(
        QStringLiteral("image/scaledImageCacheMiB"), ketupaview::MaximumOverallCacheBudgetMiB + 1);
    const auto invalidIndividualCacheBudgets =
        ketupaview::ViewerPreferences::load(invalidCacheBudgetSettings, LargeMachineMiB);
    ok &= check(invalidIndividualCacheBudgets.decodedImageCacheMiB ==
                    ketupaview::DefaultDecodedImageCacheBudgetMiB &&
                    invalidIndividualCacheBudgets.scaledImageCacheMiB ==
                        ketupaview::MaximumOverallCacheBudgetMiB,
                "manual cache limits validate and clamp each stored cache budget");

    // Default budgets follow the machine's RAM: the full defaults from
    // 16 × 352 MiB up (and when RAM is unknown), 1/16 of RAM below, never
    // under the minimum.
    ok &= check(ketupaview::defaultOverallCacheBudgetMiB(0) ==
                        ketupaview::DefaultOverallCacheBudgetMiB &&
                    ketupaview::defaultOverallCacheBudgetMiB(32 * 1024) ==
                        ketupaview::DefaultOverallCacheBudgetMiB &&
                    ketupaview::defaultOverallCacheBudgetMiB(16 * 352) ==
                        ketupaview::DefaultOverallCacheBudgetMiB &&
                    ketupaview::defaultOverallCacheBudgetMiB(4 * 1024) == 256 &&
                    ketupaview::defaultOverallCacheBudgetMiB(2 * 1024) == 128 &&
                    ketupaview::defaultOverallCacheBudgetMiB(256) ==
                        ketupaview::MinimumMemoryAwareCacheBudgetMiB,
                "the default cache budget scales with RAM up to the full default");
    {
        const auto large = ketupaview::ViewerPreferences::defaults(16 * 1024);
        const auto small = ketupaview::ViewerPreferences::defaults(2 * 1024);
        const auto smallSplit = ketupaview::imageCacheAllocationsMiBForOverallBudget(128);
        ok &= check(large.overallCacheBudgetMiB == ketupaview::DefaultOverallCacheBudgetMiB &&
                        large.decodedImageCacheMiB ==
                            ketupaview::DefaultDecodedImageCacheBudgetMiB &&
                        large.scaledImageCacheMiB ==
                            ketupaview::DefaultScaledImageCacheBudgetMiB &&
                        large.collectionListingCacheMiB ==
                            ketupaview::DefaultCollectionListingCacheBudgetMiB &&
                        small.overallCacheBudgetMiB == 128 &&
                        small.decodedImageCacheMiB == smallSplit.decodedImages &&
                        small.scaledImageCacheMiB == smallSplit.scaledImages &&
                        small.collectionListingCacheMiB == smallSplit.collectionListings,
                    "the default per-cache sizes split the RAM-based overall default");
    }

    // A stored budget larger than the machine's RAM loads as that machine's
    // default; one that fits is kept, and the file is not rewritten.
    {
        QSettings ramSettings(directory.filePath(QStringLiteral("ram-fallback.ini")),
                              QSettings::IniFormat);
        const auto smallDefaults = ketupaview::ViewerPreferences::defaults(2 * 1024);
        const auto fresh = ketupaview::ViewerPreferences::load(ramSettings, 2 * 1024);
        ok &= check(fresh.overallCacheBudgetMiB == smallDefaults.overallCacheBudgetMiB &&
                        fresh.decodedImageCacheMiB == smallDefaults.decodedImageCacheMiB,
                    "an unset cache budget loads as the RAM-based default");

        ramSettings.setValue(QStringLiteral("image/overallCacheBudgetMiB"), 4096);
        ramSettings.setValue(QStringLiteral("image/decodedImageCacheMiB"), 2000);
        ramSettings.setValue(QStringLiteral("image/scaledImageCacheMiB"), 100);
        ramSettings.setValue(QStringLiteral("image/collectionListingCacheMiB"), 0);
        const auto tooLarge = ketupaview::ViewerPreferences::load(ramSettings, 2 * 1024);
        ok &= check(tooLarge.overallCacheBudgetMiB == smallDefaults.overallCacheBudgetMiB &&
                        tooLarge.decodedImageCacheMiB == smallDefaults.decodedImageCacheMiB &&
                        tooLarge.scaledImageCacheMiB == smallDefaults.scaledImageCacheMiB &&
                        tooLarge.collectionListingCacheMiB ==
                            smallDefaults.collectionListingCacheMiB &&
                        ramSettings.value(QStringLiteral("image/overallCacheBudgetMiB")).toInt() ==
                            4096,
                    "cache budgets over the machine's RAM fall back to its defaults");

        const auto fits = ketupaview::ViewerPreferences::load(ramSettings, 8 * 1024);
        ok &= check(fits.overallCacheBudgetMiB == 4096 && fits.decodedImageCacheMiB == 2000 &&
                        fits.scaledImageCacheMiB == 100 && fits.collectionListingCacheMiB == 0,
                    "cache budgets within the machine's RAM are kept");

        const auto unknown = ketupaview::ViewerPreferences::load(ramSettings, 0);
        ok &= check(unknown.overallCacheBudgetMiB == 4096,
                    "stored cache budgets are kept when RAM is unknown");
    }
    ok &= check(ketupaview::physicalMemoryMiB() > 0,
                "the installed RAM is reported on this platform");

    QSettings invalidMediaControlSettings(
        directory.filePath(QStringLiteral("invalid-media-controls.ini")), QSettings::IniFormat);
    invalidMediaControlSettings.setValue(
        QStringLiteral("view/navigationControlHideDelaySeconds"), -1);
    invalidMediaControlSettings.setValue(QStringLiteral("view/mediaControlOpacityPercent"), 101);
    invalidMediaControlSettings.setValue(QStringLiteral("view/notificationOpacityPercent"), -5);
    const auto invalidMediaControlPreferences =
        ketupaview::ViewerPreferences::load(invalidMediaControlSettings);
    ok &= check(invalidMediaControlPreferences.navigationControlHideDelaySeconds == 3 &&
                    invalidMediaControlPreferences.mediaControlOpacityPercent == 100 &&
                    invalidMediaControlPreferences.notificationOpacityPercent == 0,
                "media control and notification opacity values are clamped to supported ranges");
    invalidMediaControlSettings.setValue(
        QStringLiteral("view/navigationControlHideDelaySeconds"),
        ketupaview::MaximumNavigationControlHideDelaySeconds + 1);
    const auto oversizedMediaControlDelay =
        ketupaview::ViewerPreferences::load(invalidMediaControlSettings);
    ok &= check(oversizedMediaControlDelay.navigationControlHideDelaySeconds ==
                    ketupaview::MaximumNavigationControlHideDelaySeconds,
                "media control hide delay is clamped to its maximum");

    QSettings invalidVideoSettings(
        directory.filePath(QStringLiteral("invalid-video.ini")), QSettings::IniFormat);
    invalidVideoSettings.setValue(QStringLiteral("video/unloadPlayerDelaySeconds"), 999999);
    // Options of the former libmpv player are dropped when settings are saved.
    invalidVideoSettings.setValue(QStringLiteral("video/decoderThreads"), 3);
    invalidVideoSettings.setValue(QStringLiteral("video/mpvConfigDirectory"), QStringLiteral("/x"));
    invalidVideoSettings.setValue(QStringLiteral("video/hideMediaControls"), true);
    const auto invalidVideo = ketupaview::ViewerPreferences::load(invalidVideoSettings);
    ok &= check(!invalidVideo.unloadVideoPlayerWhenIdle &&
                    invalidVideo.videoPlayerUnloadDelaySeconds ==
                        ketupaview::MaximumVideoPlayerUnloadDelaySeconds,
                "the video player close delay is clamped");
    invalidVideo.save(invalidVideoSettings);
    ok &= check(!invalidVideoSettings.contains(QStringLiteral("video/decoderThreads")) &&
                    !invalidVideoSettings.contains(QStringLiteral("video/mpvConfigDirectory")) &&
                    !invalidVideoSettings.contains(QStringLiteral("video/hideMediaControls")),
                "saving removes the former mpv player options");
    const auto videoDefaults = ketupaview::ViewerPreferences::defaults();
    ok &= check(videoDefaults.enableVideoPlayback && videoDefaults.pauseVideoOnClick &&
                    !videoDefaults.unloadVideoPlayerWhenIdle &&
                    videoDefaults.videoPlayerUnloadDelaySeconds == 30,
                "video defaults: playback on, click pauses and a kept player");

    // The file picker defaults to Automatic, and an unknown stored value
    // falls back to it rather than to a fixed picker.
    {
        ok &= check(ketupaview::ViewerPreferences::defaults().filePicker ==
                        ketupaview::FilePickerMode::Automatic,
                    "the file picker is Automatic by default");
        QSettings pickerSettings(directory.filePath(QStringLiteral("file-picker.ini")),
                                 QSettings::IniFormat);
        pickerSettings.setValue(ketupaview::generalSettingsKey(u"filePicker"),
                                QStringLiteral("portal"));
        ok &= check(ketupaview::ViewerPreferences::load(pickerSettings).filePicker ==
                        ketupaview::FilePickerMode::Automatic,
                    "an unknown stored file picker falls back to Automatic");
        pickerSettings.setValue(ketupaview::generalSettingsKey(u"filePicker"),
                                QStringLiteral("system"));
        ok &= check(ketupaview::ViewerPreferences::load(pickerSettings).filePicker ==
                        ketupaview::FilePickerMode::System,
                    "the System file picker is read back by its stored ID");
    }

    // The thumbnail cache is kept until its limit by default; unknown modes
    // fall back to that, and the limit is kept within its range.
    {
        const auto thumbnailDefaults = ketupaview::ViewerPreferences::defaults();
        ok &= check(thumbnailDefaults.thumbnailCache ==
                            ketupaview::ThumbnailCacheMode::KeepUntilLimit &&
                        thumbnailDefaults.thumbnailCacheLimitMiB ==
                            ketupaview::DefaultThumbnailCacheLimitMiB,
                    "the thumbnail cache is kept until its limit by default");
        QSettings thumbnailSettings(directory.filePath(QStringLiteral("thumbnail-cache.ini")),
                                    QSettings::IniFormat);
        thumbnailSettings.setValue(ketupaview::generalSettingsKey(u"thumbnailCache"),
                                   QStringLiteral("forever"));
        thumbnailSettings.setValue(ketupaview::generalSettingsKey(u"thumbnailCacheLimitMiB"),
                                   1);
        const auto loaded = ketupaview::ViewerPreferences::load(thumbnailSettings);
        ok &= check(loaded.thumbnailCache == ketupaview::ThumbnailCacheMode::KeepUntilLimit &&
                        loaded.thumbnailCacheLimitMiB ==
                            ketupaview::MinimumThumbnailCacheLimitMiB,
                    "an unknown thumbnail cache mode keeps the cache; a tiny limit is raised");
        thumbnailSettings.setValue(ketupaview::generalSettingsKey(u"thumbnailCache"),
                                   QStringLiteral("clear-on-close"));
        thumbnailSettings.setValue(ketupaview::generalSettingsKey(u"thumbnailCacheLimitMiB"),
                                   QStringLiteral("lots"));
        const auto clearing = ketupaview::ViewerPreferences::load(thumbnailSettings);
        ok &= check(clearing.thumbnailCache == ketupaview::ThumbnailCacheMode::ClearOnClose &&
                        clearing.thumbnailCacheLimitMiB ==
                            ketupaview::DefaultThumbnailCacheLimitMiB,
                    "clear-on-close is read back; an invalid limit falls back to the default");
    }

    // Remembered reading positions are unlimited by default; any negative
    // value means unlimited, large ones are clamped, invalid ones fall back.
    {
        ok &= check(ketupaview::ViewerPreferences::defaults().rememberedPositionLimit < 0,
                    "remembered positions are unlimited by default");
        QSettings limitSettings(directory.filePath(QStringLiteral("position-limit.ini")),
                                QSettings::IniFormat);
        ketupaview::ViewerPreferences edited = ketupaview::ViewerPreferences::defaults();
        edited.rememberedPositionLimit = 500;
        edited.save(limitSettings);
        ok &= check(ketupaview::ViewerPreferences::load(limitSettings).rememberedPositionLimit ==
                        500,
                    "a position limit is saved and loaded");
        limitSettings.setValue(ketupaview::generalSettingsKey(u"rememberedPositionLimit"), -42);
        ok &= check(ketupaview::ViewerPreferences::load(limitSettings).rememberedPositionLimit ==
                        ketupaview::UnlimitedRememberedPositions,
                    "any negative position limit means unlimited");
        limitSettings.setValue(ketupaview::generalSettingsKey(u"rememberedPositionLimit"), 999999999);
        ok &= check(ketupaview::ViewerPreferences::load(limitSettings).rememberedPositionLimit ==
                        ketupaview::MaximumRememberedPositionLimit,
                    "a too large position limit is clamped");
        limitSettings.setValue(ketupaview::generalSettingsKey(u"rememberedPositionLimit"),
                               QStringLiteral("many"));
        ok &= check(ketupaview::ViewerPreferences::load(limitSettings).rememberedPositionLimit ==
                        ketupaview::UnlimitedRememberedPositions,
                    "an invalid position limit falls back to unlimited");
    }

    // The cache budget splits as the preferences say: the individual sizes
    // with advanced controls, otherwise the overall budget.
    {
        ketupaview::ViewerPreferences budget = ketupaview::ViewerPreferences::defaults();
        budget.advancedCacheSizeControls = false;
        budget.overallCacheBudgetMiB = 512;
        const auto overall = ketupaview::splitCacheBudget(budget);
        const auto expectedOverall = ketupaview::imageCacheBudgetsForMiB(512);
        budget.advancedCacheSizeControls = true;
        budget.decodedImageCacheMiB = 100;
        budget.scaledImageCacheMiB = 50;
        budget.collectionListingCacheMiB = 10;
        const auto individual = ketupaview::splitCacheBudget(budget);
        ok &= check(overall.decodedImagesKiB == expectedOverall.decodedImagesKiB &&
                        overall.scaledImagesKiB == expectedOverall.scaledImagesKiB &&
                        overall.collectionListingsKiB == expectedOverall.collectionListingsKiB &&
                        individual.decodedImagesKiB == 100 * 1024 &&
                        individual.scaledImagesKiB == 50 * 1024 &&
                        individual.collectionListingsKiB == 10 * 1024,
                    "the cache budget splits by the overall or the individual sizes");
    }

    QSettings legacyNotificationSettings(
        directory.filePath(QStringLiteral("legacy-notifications.ini")), QSettings::IniFormat);
    legacyNotificationSettings.setValue(QStringLiteral("view/mediaControlOpacityPercent"), 54);
    const auto legacyNotificationPreferences =
        ketupaview::ViewerPreferences::load(legacyNotificationSettings);
    ok &= check(legacyNotificationPreferences.notificationOpacityPercent == 54,
                "new notifications inherit a saved media-control opacity by default");

    QSettings legacyZoomShortcuts(
        directory.filePath(QStringLiteral("legacy-zoom-shortcuts.ini")), QSettings::IniFormat);
    legacyZoomShortcuts.setValue(QStringLiteral("keyboard/zoomInAction"),
                                 QStringLiteral("Ctrl+Plus"));
    legacyZoomShortcuts.setValue(QStringLiteral("keyboard/zoomOutAction"),
                                 QStringLiteral("Ctrl+Minus"));
    const auto migratedZoomShortcuts = ketupaview::ViewerPreferences::load(legacyZoomShortcuts);
    ok &= check(migratedZoomShortcuts.keyboardShortcuts.value(QStringLiteral("zoomInAction")) ==
                        QStringLiteral("+") &&
                    migratedZoomShortcuts.keyboardShortcuts.value(QStringLiteral("zoomOutAction")) ==
                        QStringLiteral("-"),
                "old persisted default zoom shortcuts migrate to plus and minus");

    restoredSettings.setValue(QStringLiteral("view/chromeOpacityPercent"), 140);
    restoredSettings.setValue(QStringLiteral("view/imageOverlayOpacityPercent"), -10);
    const auto invalidChromeOpacity = ketupaview::ViewerPreferences::load(restoredSettings);
    ok &= check(invalidChromeOpacity.chromeOpacityPercent == 100 &&
                    invalidChromeOpacity.imageOverlayOpacityPercent == 0,
                "out-of-range opacity settings are clamped to valid percentages");

    restoredSettings.setValue(QStringLiteral("mouse/3"), 9999);
    const auto invalid = ketupaview::ViewerPreferences::load(restoredSettings);
    ok &= check(ketupaview::mouseAction(invalid, ketupaview::MouseInput::BackButton) ==
                    ketupaview::MouseAction::PreviousCollection,
                "invalid stored mouse action falls back to the safe default");

    // [logging]: defaults, persistence, and malformed values.
    ok &= check(defaults.logging.enabled && defaults.logging.level == ketupaview::LogLevel::Info &&
                    defaults.logging.maxFileSizeMiB == 4 && defaults.logging.backupCount == 3 &&
                    !defaults.logging.performanceDiagnostics,
                "logging defaults: enabled, Info, 4 MiB files, 3 backups, no performance "
                "diagnostics");
    {
        QSettings loggingSettings(directory.filePath(QStringLiteral("logging.ini")),
                                  QSettings::IniFormat);
        auto changed = defaults;
        changed.logging = {false, ketupaview::LogLevel::Debug, 12, 7, true};
        changed.save(loggingSettings);
        loggingSettings.sync();
        ok &= check(loggingSettings.value(QStringLiteral("logging/level")).toString() ==
                            QStringLiteral("debug") &&
                        loggingSettings.value(QStringLiteral("logging/maxFileSizeMiB")).toInt() == 12 &&
                        loggingSettings.value(QStringLiteral("logging/backupCount")).toInt() == 7 &&
                        loggingSettings.value(QStringLiteral("logging/performanceDiagnostics"))
                            .toBool(),
                    "logging settings are stored under readable [logging] keys");
        ok &= check(ketupaview::ViewerPreferences::load(loggingSettings).logging == changed.logging,
                    "logging settings round-trip through the INI file");
        for (const auto &[key, value] :
             {std::pair{QStringLiteral("logging/enabled"), QStringLiteral("maybe")},
              std::pair{QStringLiteral("logging/level"), QStringLiteral("loud")},
              std::pair{QStringLiteral("logging/maxFileSizeMiB"), QStringLiteral("big")},
              std::pair{QStringLiteral("logging/backupCount"), QStringLiteral("-1")},
              std::pair{QStringLiteral("logging/performanceDiagnostics"),
                        QStringLiteral("sometimes")}}) {
            loggingSettings.setValue(key, value);
        }
        const auto malformed = ketupaview::ViewerPreferences::load(loggingSettings).logging;
        ok &= check(malformed == ketupaview::LoggingSettings{},
                    "malformed logging values fall back to the defaults");
        loggingSettings.setValue(QStringLiteral("logging/maxFileSizeMiB"), 0);
        loggingSettings.setValue(QStringLiteral("logging/backupCount"), 1000);
        loggingSettings.setValue(QStringLiteral("logging/level"), QStringLiteral(" Warning "));
        loggingSettings.setValue(QStringLiteral("logging/enabled"), QStringLiteral("false"));
        loggingSettings.setValue(QStringLiteral("logging/performanceDiagnostics"),
                                 QStringLiteral("1"));
        const auto outOfRange = ketupaview::ViewerPreferences::load(loggingSettings).logging;
        ok &= check(outOfRange.maxFileSizeMiB == 4 && outOfRange.backupCount == 3 &&
                        outOfRange.level == ketupaview::LogLevel::Warning && !outOfRange.enabled &&
                        outOfRange.performanceDiagnostics,
                    "out-of-range sizes use defaults; level spelling is lenient");
    }
    return ok ? 0 : 2;
}
