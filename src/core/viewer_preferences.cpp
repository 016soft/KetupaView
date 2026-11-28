#include <ketupaview/core/viewer_preferences.h>

#include <ketupaview/core/supported_languages.h>
#include <ketupaview/core/system_memory.h>

#include <QCoreApplication>

#include <algorithm>

namespace ketupaview {

QString generalSettingsKey(QStringView name)
{
    return QStringLiteral("General/") + name;
}

namespace {

QString boundaryName(NavigationBoundary boundary)
{
    return boundary == NavigationBoundary::Wrap ? QStringLiteral("wrap")
                                                 : QStringLiteral("stop");
}

NavigationBoundary readBoundary(const QSettings &settings, const QString &key,
                                NavigationBoundary fallback)
{
    const QString value = settings.value(key).toString().toLower();
    if (value == QStringLiteral("wrap")) {
        return NavigationBoundary::Wrap;
    }
    if (value == QStringLiteral("stop")) {
        return NavigationBoundary::Stop;
    }
    return fallback;
}

QString escapeBehaviorName(EscapeBehavior behavior)
{
    switch (behavior) {
    case EscapeBehavior::ExitFullscreen: return QStringLiteral("exit-fullscreen");
    case EscapeBehavior::CloseWindow: return QStringLiteral("close-window");
    case EscapeBehavior::DoNothing: return QStringLiteral("none");
    }
    return QStringLiteral("exit-fullscreen");
}

EscapeBehavior readEscapeBehavior(const QSettings &settings)
{
    const QString value = settings.value(generalSettingsKey(u"escapeBehavior")).toString();
    if (value == QStringLiteral("close-window")) {
        return EscapeBehavior::CloseWindow;
    }
    if (value == QStringLiteral("none")) {
        return EscapeBehavior::DoNothing;
    }
    return EscapeBehavior::ExitFullscreen;
}

QString filePickerName(FilePickerMode mode)
{
    switch (mode) {
    case FilePickerMode::Automatic: return QStringLiteral("automatic");
    case FilePickerMode::System: return QStringLiteral("system");
    case FilePickerMode::BuiltIn: return QStringLiteral("built-in");
    }
    return QStringLiteral("automatic");
}

FilePickerMode readFilePicker(const QSettings &settings)
{
    const QString value = settings.value(generalSettingsKey(u"filePicker")).toString();
    if (value == QStringLiteral("system")) {
        return FilePickerMode::System;
    }
    if (value == QStringLiteral("built-in")) {
        return FilePickerMode::BuiltIn;
    }
    return FilePickerMode::Automatic;
}

} // namespace

ViewerPreferences ViewerPreferences::defaults()
{
    return defaults(physicalMemoryMiB());
}

ViewerPreferences ViewerPreferences::defaults(std::int64_t physicalMemoryMiB)
{
    ViewerPreferences preferences;
    preferences.overallCacheBudgetMiB = defaultOverallCacheBudgetMiB(physicalMemoryMiB);
    const ImageCacheAllocationsMiB allocations =
        imageCacheAllocationsMiBForOverallBudget(preferences.overallCacheBudgetMiB);
    preferences.decodedImageCacheMiB = allocations.decodedImages;
    preferences.scaledImageCacheMiB = allocations.scaledImages;
    preferences.collectionListingCacheMiB = allocations.collectionListings;
    for (const QString &commandId : keyboardCommandIds()) {
        preferences.keyboardShortcuts.insert(commandId, defaultKeyboardShortcut(commandId));
    }
    preferences.mouseActions = {
        {static_cast<int>(MouseInput::LeftButton), MouseAction::Pan},
        {static_cast<int>(MouseInput::MiddleButton), MouseAction::None},
        {static_cast<int>(MouseInput::RightButton), MouseAction::None},
        {static_cast<int>(MouseInput::BackButton), MouseAction::PreviousCollection},
        {static_cast<int>(MouseInput::ForwardButton), MouseAction::NextCollection},
        {static_cast<int>(MouseInput::WheelUp), MouseAction::PreviousPage},
        {static_cast<int>(MouseInput::WheelDown), MouseAction::NextPage},
        {static_cast<int>(MouseInput::DoubleClick), MouseAction::ToggleFullscreen},
        {static_cast<int>(MouseInput::LeftSideClick), MouseAction::None},
        {static_cast<int>(MouseInput::RightSideClick), MouseAction::None},
    };
    return preferences;
}

ViewerPreferences ViewerPreferences::load(QSettings &settings)
{
    return load(settings, physicalMemoryMiB());
}

ViewerPreferences ViewerPreferences::load(QSettings &settings, std::int64_t physicalMemoryMiB)
{
    const ViewerPreferences fallback = defaults(physicalMemoryMiB);
    ViewerPreferences preferences = fallback;
    const QString language = settings.value(generalSettingsKey(u"language"),
                                             preferences.language).toString();
    if (language == SystemLanguageCode || isSupportedLanguage(language)) {
        preferences.language = language;
    }
    preferences.rememberLastDirectory =
        settings.value(generalSettingsKey(u"rememberLastDirectory"), true).toBool();
    preferences.rememberCollectionPosition =
        settings.value(generalSettingsKey(u"rememberCollectionPosition"), false).toBool();
    bool positionLimitValid = false;
    const int positionLimit =
        settings.value(generalSettingsKey(u"rememberedPositionLimit"),
                       UnlimitedRememberedPositions)
            .toInt(&positionLimitValid);
    preferences.rememberedPositionLimit =
        !positionLimitValid || positionLimit < 0
            ? UnlimitedRememberedPositions
            : std::min(positionLimit, MaximumRememberedPositionLimit);
    preferences.slideshowRepeat =
        settings.value(QStringLiteral("slideshow/repeat"), false).toBool();
    preferences.slideshowRandom =
        settings.value(QStringLiteral("slideshow/random"), false).toBool();
    for (const QVariant &storedInterval :
         settings.value(QStringLiteral("slideshow/additionalIntervalsSeconds")).toList()) {
        bool valid = false;
        const int interval = storedInterval.toInt(&valid);
        if (valid && std::find(AdditionalSlideshowIntervalsSeconds.begin(),
                               AdditionalSlideshowIntervalsSeconds.end(), interval) !=
                         AdditionalSlideshowIntervalsSeconds.end() &&
            !preferences.slideshowAdditionalIntervalsSeconds.contains(interval)) {
            preferences.slideshowAdditionalIntervalsSeconds.push_back(interval);
        }
    }
    preferences.alwaysOnTop = settings.value(generalSettingsKey(u"alwaysOnTop"), false).toBool();
    preferences.borderlessWindow =
        settings.value(QStringLiteral("view/borderlessWindow"), false).toBool();
    preferences.showWindowBorder =
        settings.value(QStringLiteral("view/showWindowBorder"), false).toBool();
    preferences.showBorderWhenUnfocused =
        settings.value(QStringLiteral("view/showBorderWhenUnfocused"), false).toBool();
    preferences.blendBorderIntoWindowWhenUnfocused = settings
        .value(QStringLiteral("view/blendBorderIntoWindowWhenUnfocused"), true).toBool();
    preferences.windowBorderWidth = std::clamp(
        settings.value(QStringLiteral("view/windowBorderWidth"), 5).toInt(), 1, 30);
    preferences.windowBorderColor = settings.value(QStringLiteral("view/windowBorderColor"),
                                                   QStringLiteral("#00FFFF")).toString();
    preferences.chromeOpacityPercent = std::clamp(
        settings.value(QStringLiteral("view/chromeOpacityPercent"), 100).toInt(), 0, 100);
    preferences.imageOverlayOpacityPercent = std::clamp(
        settings.value(QStringLiteral("view/imageOverlayOpacityPercent"), 70).toInt(), 0, 100);
    preferences.showNavigationControls =
        settings.value(QStringLiteral("view/showNavigationControls"), true).toBool();
    bool hideDelayValid = false;
    const int navigationControlHideDelaySeconds =
        settings.value(QStringLiteral("view/navigationControlHideDelaySeconds"),
                       DefaultNavigationControlHideDelaySeconds)
            .toInt(&hideDelayValid);
    preferences.navigationControlHideDelaySeconds =
        hideDelayValid && navigationControlHideDelaySeconds >= 0
            ? std::clamp(navigationControlHideDelaySeconds, 0,
                         MaximumNavigationControlHideDelaySeconds)
            : DefaultNavigationControlHideDelaySeconds;
    bool mediaControlOpacityValid = false;
    const int mediaControlOpacityPercent =
        settings.value(QStringLiteral("view/mediaControlOpacityPercent"),
                       DefaultMediaControlOpacityPercent)
            .toInt(&mediaControlOpacityValid);
    preferences.mediaControlOpacityPercent =
        mediaControlOpacityValid ? std::clamp(mediaControlOpacityPercent, 0, 100)
                                 : DefaultMediaControlOpacityPercent;
    const QString theme =
        settings.value(QStringLiteral("view/theme")).toString().trimmed().toLower();
    if (!theme.isEmpty()) {
        preferences.theme = theme;
    }
    preferences.enableNotifications =
        settings.value(QStringLiteral("view/enableNotifications"), true).toBool();
    bool notificationOpacityValid = false;
    const int notificationOpacityPercent =
        settings.value(QStringLiteral("view/notificationOpacityPercent"),
                       preferences.mediaControlOpacityPercent)
            .toInt(&notificationOpacityValid);
    preferences.notificationOpacityPercent =
        notificationOpacityValid ? std::clamp(notificationOpacityPercent, 0, 100)
                                 : preferences.mediaControlOpacityPercent;
    preferences.alwaysShowMenuBar =
        settings.value(QStringLiteral("view/showMenuBar"), true).toBool();
    bool menuBarDelayValid = false;
    const int menuBarHideDelaySeconds =
        settings.value(QStringLiteral("view/menuBarHideDelaySeconds"),
                       DefaultMenuBarHideDelaySeconds)
            .toInt(&menuBarDelayValid);
    preferences.menuBarHideDelaySeconds =
        menuBarDelayValid && menuBarHideDelaySeconds >= 0
            ? std::clamp(menuBarHideDelaySeconds, 0, MaximumMenuBarHideDelaySeconds)
            : DefaultMenuBarHideDelaySeconds;
    preferences.hideTitleBarWithMenuBar =
        settings.value(QStringLiteral("view/hideTitleBarWithMenuBar"), true).toBool();
    preferences.hideStatusBarWithMenuBar =
        settings.value(QStringLiteral("view/hideStatusBarWithMenuBar"), true).toBool();
    preferences.showCompactImageCounter =
        settings.value(QStringLiteral("view/showCompactImageCounter"), true).toBool();
    const int counterPosition = settings
                                    .value(QStringLiteral("view/compactCounterPosition"),
                                           static_cast<int>(CompactCounterPosition::BottomLeft))
                                    .toInt();
    if (counterPosition >= static_cast<int>(CompactCounterPosition::BottomLeft) &&
        counterPosition <= static_cast<int>(CompactCounterPosition::TopRight)) {
        preferences.compactCounterPosition = static_cast<CompactCounterPosition>(counterPosition);
    }
    preferences.showExifInformation =
        settings.value(QStringLiteral("view/showExifInformation"), false).toBool();
    const int imageInformationPosition = settings
                                             .value(QStringLiteral("view/imageInformationPosition"),
                                                    static_cast<int>(ImageInformationPosition::TopLeft))
                                             .toInt();
    if (imageInformationPosition >= static_cast<int>(ImageInformationPosition::TopLeft) &&
        imageInformationPosition <= static_cast<int>(ImageInformationPosition::TopRight)) {
        preferences.imageInformationPosition =
            static_cast<ImageInformationPosition>(imageInformationPosition);
    }
    preferences.showStatusBar = settings.value(QStringLiteral("view/showStatusBar"), true).toBool();
    preferences.showImageInformation =
        settings.value(QStringLiteral("view/showImageInformation"), true).toBool();
    preferences.showZoomInformation =
        settings.value(QStringLiteral("view/showZoomInformation"), true).toBool();
    preferences.showTooltips = settings.value(QStringLiteral("view/showTooltips"), false).toBool();
    preferences.moveWindowByDraggingImage =
        settings.value(QStringLiteral("view/moveWindowByDraggingImage"), true).toBool();
    preferences.enableImagePanningAfterZoom =
        settings.value(QStringLiteral("view/enableImagePanningAfterZoom"), true).toBool();
    preferences.autoOrientation = settings.value(QStringLiteral("image/autoOrientation"), true).toBool();
    preferences.enableVideoPlayback =
        settings.value(QStringLiteral("video/enabled"), true).toBool();
    preferences.pauseVideoOnClick =
        settings.value(QStringLiteral("video/pauseOnClick"), true).toBool();
    preferences.unloadVideoPlayerWhenIdle =
        settings.value(QStringLiteral("video/unloadPlayer"), false).toBool();
    bool unloadDelayValid = false;
    const int unloadDelay =
        settings.value(QStringLiteral("video/unloadPlayerDelaySeconds"),
                       DefaultVideoPlayerUnloadDelaySeconds)
            .toInt(&unloadDelayValid);
    preferences.videoPlayerUnloadDelaySeconds =
        unloadDelayValid ? std::clamp(unloadDelay, 0, MaximumVideoPlayerUnloadDelaySeconds)
                         : DefaultVideoPlayerUnloadDelaySeconds;
    preferences.logging = LoggingSettings::load(settings);
    bool archiveLimitValid = false;
    const int archiveImageEntryLimitMiB =
        settings.value(QStringLiteral("image/archiveImageEntryLimitMiB"),
                       DefaultArchiveImageEntryLimitMiB).toInt(&archiveLimitValid);
    preferences.archiveImageEntryLimitMiB =
        archiveLimitValid && archiveImageEntryLimitMiB >= 0
            ? std::min(archiveImageEntryLimitMiB, MaximumArchiveImageEntryLimitMiB)
            : DefaultArchiveImageEntryLimitMiB;
    bool cacheBudgetValid = false;
    const int overallCacheBudgetMiB =
        settings.value(QStringLiteral("image/overallCacheBudgetMiB"),
                       fallback.overallCacheBudgetMiB).toInt(&cacheBudgetValid);
    preferences.overallCacheBudgetMiB =
        cacheBudgetValid && overallCacheBudgetMiB >= 0
            ? std::min(overallCacheBudgetMiB, MaximumOverallCacheBudgetMiB)
            : fallback.overallCacheBudgetMiB;
    preferences.advancedCacheSizeControls =
        settings.value(QStringLiteral("image/advancedCacheSizeControls"), false).toBool();
    preferences.keepOnlyNearbyPages =
        settings.value(QStringLiteral("image/keepOnlyNearbyPages"), DefaultKeepOnlyNearbyPages)
            .toBool();
    preferences.releaseMemoryWhenMinimized =
        settings.value(QStringLiteral("image/releaseMemoryWhenMinimized"), true).toBool();
    const auto readCacheBudget = [&settings](const QString &key, int fallback) {
        bool valid = false;
        const int budgetMiB = settings.value(key, fallback).toInt(&valid);
        return valid && budgetMiB >= 0
                   ? std::min(budgetMiB, MaximumOverallCacheBudgetMiB)
                   : fallback;
    };
    preferences.decodedImageCacheMiB = readCacheBudget(
        QStringLiteral("image/decodedImageCacheMiB"), fallback.decodedImageCacheMiB);
    preferences.scaledImageCacheMiB = readCacheBudget(
        QStringLiteral("image/scaledImageCacheMiB"), fallback.scaledImageCacheMiB);
    preferences.collectionListingCacheMiB = readCacheBudget(
        QStringLiteral("image/collectionListingCacheMiB"),
        fallback.collectionListingCacheMiB);
    // A budget the machine cannot hold (a settings file copied from a larger
    // PC, or RAM removed) falls back to this machine's default. Only the
    // loaded value changes; the stored one is written back only if the user
    // edits it.
    if (physicalMemoryMiB > 0) {
        if (preferences.overallCacheBudgetMiB > physicalMemoryMiB) {
            preferences.overallCacheBudgetMiB = fallback.overallCacheBudgetMiB;
        }
        const std::int64_t individualTotalMiB =
            static_cast<std::int64_t>(preferences.decodedImageCacheMiB) +
            preferences.scaledImageCacheMiB + preferences.collectionListingCacheMiB;
        if (individualTotalMiB > physicalMemoryMiB) {
            preferences.decodedImageCacheMiB = fallback.decodedImageCacheMiB;
            preferences.scaledImageCacheMiB = fallback.scaledImageCacheMiB;
            preferences.collectionListingCacheMiB = fallback.collectionListingCacheMiB;
        }
    }
    int scalingMode = static_cast<int>(ImageScalingMode::HighQuality);
    if (settings.contains(QStringLiteral("image/scalingMode"))) {
        scalingMode = settings.value(QStringLiteral("image/scalingMode")).toInt();
    } else if (settings.contains(QStringLiteral("image/smoothScaling"))) {
        scalingMode = settings.value(QStringLiteral("image/smoothScaling")).toBool()
                          ? static_cast<int>(ImageScalingMode::Smooth)
                          : static_cast<int>(ImageScalingMode::Fast);
    }
    if (scalingMode >= static_cast<int>(ImageScalingMode::Fast) &&
        scalingMode <= static_cast<int>(ImageScalingMode::HighQuality)) {
        preferences.imageScalingMode = static_cast<ImageScalingMode>(scalingMode);
    }
    const int reducedDecoding =
        settings.value(QStringLiteral("image/reducedDecoding"),
                       static_cast<int>(preferences.reducedDecoding)).toInt();
    if (reducedDecoding >= static_cast<int>(ReducedDecoding::Off) &&
        reducedDecoding <= static_cast<int>(ReducedDecoding::AllFormats)) {
        preferences.reducedDecoding = static_cast<ReducedDecoding>(reducedDecoding);
    }
    const auto readBounded = [&settings](const QString &key, int fallback, int minimum,
                                         int maximum) {
        bool valid = false;
        const int value = settings.value(key, fallback).toInt(&valid);
        return valid ? std::clamp(value, minimum, maximum) : fallback;
    };
    preferences.prefetchPagesAhead =
        readBounded(QStringLiteral("image/prefetchPagesAhead"), DefaultPrefetchPagesAhead, 0,
                    MaximumPrefetchPagesAhead);
    preferences.prefetchThreads = readBounded(QStringLiteral("image/prefetchThreads"),
                                              DefaultPrefetchThreads, 1,
                                              MaximumPrefetchThreads);
    preferences.prefetchMemoryPercent =
        readBounded(QStringLiteral("image/prefetchMemoryPercent"),
                    DefaultPrefetchMemoryPercent, MinimumPrefetchMemoryPercent,
                    MaximumPrefetchMemoryPercent);
    preferences.pageTurnSettleMilliseconds =
        readBounded(QStringLiteral("image/pageTurnSettleMs"), DefaultPageTurnSettleMilliseconds,
                    0, MaximumPageTurnSettleMilliseconds);
    preferences.escapeBehavior = readEscapeBehavior(settings);
    preferences.filePicker = readFilePicker(settings);
    preferences.folderPageBoundary = readBoundary(
        settings, generalSettingsKey(u"folderPageBoundary"),
        readBoundary(settings, generalSettingsKey(u"pageBoundary"), NavigationBoundary::Stop));
    preferences.archivePageBoundary = readBoundary(
        settings, generalSettingsKey(u"archivePageBoundary"), NavigationBoundary::Stop);
    preferences.collectionBoundary = readBoundary(
        settings, generalSettingsKey(u"collectionBoundary"), NavigationBoundary::Stop);
    const int appearanceMode = settings
                                   .value(QStringLiteral("view/appearanceMode"),
                                          static_cast<int>(preferences.appearanceMode))
                                   .toInt();
    if (appearanceMode >= static_cast<int>(AppearanceMode::Dark) &&
        appearanceMode <= static_cast<int>(AppearanceMode::Light)) {
        preferences.appearanceMode = static_cast<AppearanceMode>(appearanceMode);
    }
    preferences.backgroundColor = settings.value(QStringLiteral("view/backgroundColor"),
                                                 preferences.backgroundColor).toString();
    const QString customCanvasBackgroundKey =
        QStringLiteral("view/useCustomCanvasBackgroundColor");
    if (settings.contains(customCanvasBackgroundKey)) {
        preferences.useCustomCanvasBackgroundColor =
            settings.value(customCanvasBackgroundKey).toBool();
    } else if (settings.contains(QStringLiteral("view/backgroundColor"))) {
        // The old default doubled as the chrome color. Treat it as automatic in
        // the new theme system; retain non-default values as custom canvas colors.
        preferences.useCustomCanvasBackgroundColor =
            preferences.backgroundColor.trimmed().compare(QStringLiteral("#202020"),
                                                           Qt::CaseInsensitive) != 0;
    }

    settings.beginGroup(QStringLiteral("keyboard"));
    for (auto it = preferences.keyboardShortcuts.begin(); it != preferences.keyboardShortcuts.end();
         ++it) {
        it.value() = settings.value(it.key(), it.value()).toString();
    }
    settings.endGroup();

    // Upgrade previously persisted defaults while leaving user-assigned shortcuts untouched.
    if (preferences.keyboardShortcuts.value(QStringLiteral("zoomInAction")) ==
        QStringLiteral("Ctrl+Plus")) {
        preferences.keyboardShortcuts[QStringLiteral("zoomInAction")] = QStringLiteral("+");
    }
    if (preferences.keyboardShortcuts.value(QStringLiteral("zoomOutAction")) ==
        QStringLiteral("Ctrl+Minus")) {
        preferences.keyboardShortcuts[QStringLiteral("zoomOutAction")] = QStringLiteral("-");
    }

    settings.beginGroup(QStringLiteral("mouse"));
    for (auto it = preferences.mouseActions.begin(); it != preferences.mouseActions.end(); ++it) {
        bool valid = false;
        const int value = settings.value(QString::number(it.key()), static_cast<int>(it.value()))
                              .toInt(&valid);
        if (valid && value >= static_cast<int>(MouseAction::None) &&
            value <= static_cast<int>(MouseAction::FlipVertical)) {
            it.value() = static_cast<MouseAction>(value);
        }
    }
    settings.endGroup();
    return preferences;
}

QVariantMap ViewerPreferences::settingsValues() const
{
    QVariantMap values;
    const QString savedLanguage =
        isSupportedLanguage(language) ? language : SystemLanguageCode.toString();
    values.insert(generalSettingsKey(u"language"), savedLanguage);
    values.insert(generalSettingsKey(u"rememberLastDirectory"), rememberLastDirectory);
    values.insert(generalSettingsKey(u"rememberCollectionPosition"),
                      rememberCollectionPosition);
    values.insert(generalSettingsKey(u"rememberedPositionLimit"),
                  rememberedPositionLimit < 0
                      ? UnlimitedRememberedPositions
                      : std::min(rememberedPositionLimit, MaximumRememberedPositionLimit));
    values.insert(QStringLiteral("slideshow/repeat"), slideshowRepeat);
    values.insert(QStringLiteral("slideshow/random"), slideshowRandom);
    QVariantList additionalSlideshowIntervals;
    for (const int interval : slideshowAdditionalIntervalsSeconds) {
        if (std::find(AdditionalSlideshowIntervalsSeconds.begin(),
                      AdditionalSlideshowIntervalsSeconds.end(), interval) !=
                AdditionalSlideshowIntervalsSeconds.end() &&
            !additionalSlideshowIntervals.contains(interval)) {
            additionalSlideshowIntervals.push_back(interval);
        }
    }
    values.insert(QStringLiteral("slideshow/additionalIntervalsSeconds"),
                      additionalSlideshowIntervals);
    values.insert(generalSettingsKey(u"alwaysOnTop"), alwaysOnTop);
    values.insert(generalSettingsKey(u"escapeBehavior"), escapeBehaviorName(escapeBehavior));
    values.insert(generalSettingsKey(u"filePicker"), filePickerName(filePicker));
    values.insert(generalSettingsKey(u"folderPageBoundary"),
                      boundaryName(folderPageBoundary));
    values.insert(generalSettingsKey(u"archivePageBoundary"),
                      boundaryName(archivePageBoundary));
    values.insert(generalSettingsKey(u"collectionBoundary"),
                      boundaryName(collectionBoundary));
    values.insert(QStringLiteral("view/appearanceMode"),
                      static_cast<int>(appearanceMode));
    values.insert(QStringLiteral("view/borderlessWindow"), borderlessWindow);
    values.insert(QStringLiteral("view/showWindowBorder"), showWindowBorder);
    values.insert(QStringLiteral("view/showBorderWhenUnfocused"), showBorderWhenUnfocused);
    values.insert(QStringLiteral("view/blendBorderIntoWindowWhenUnfocused"),
                      blendBorderIntoWindowWhenUnfocused);
    values.insert(QStringLiteral("view/windowBorderWidth"), windowBorderWidth);
    values.insert(QStringLiteral("view/windowBorderColor"), windowBorderColor);
    values.insert(QStringLiteral("view/chromeOpacityPercent"),
                      std::clamp(chromeOpacityPercent, 0, 100));
    values.insert(QStringLiteral("view/imageOverlayOpacityPercent"),
                      std::clamp(imageOverlayOpacityPercent, 0, 100));
    values.insert(QStringLiteral("view/showNavigationControls"), showNavigationControls);
    values.insert(
        QStringLiteral("view/navigationControlHideDelaySeconds"),
        std::clamp(navigationControlHideDelaySeconds, 0,
                   MaximumNavigationControlHideDelaySeconds));
    values.insert(QStringLiteral("view/mediaControlOpacityPercent"),
                      std::clamp(mediaControlOpacityPercent, 0, 100));
    values.insert(QStringLiteral("view/theme"), theme);
    values.insert(QStringLiteral("view/enableNotifications"), enableNotifications);
    values.insert(QStringLiteral("view/notificationOpacityPercent"),
                      std::clamp(notificationOpacityPercent, 0, 100));
    values.insert(QStringLiteral("view/showMenuBar"), alwaysShowMenuBar);
    values.insert(QStringLiteral("view/menuBarHideDelaySeconds"),
                      std::clamp(menuBarHideDelaySeconds, 0, MaximumMenuBarHideDelaySeconds));
    values.insert(QStringLiteral("view/hideTitleBarWithMenuBar"), hideTitleBarWithMenuBar);
    values.insert(QStringLiteral("view/hideStatusBarWithMenuBar"), hideStatusBarWithMenuBar);
    values.insert(QStringLiteral("view/showCompactImageCounter"), showCompactImageCounter);
    values.insert(QStringLiteral("view/compactCounterPosition"),
                      static_cast<int>(compactCounterPosition));
    values.insert(QStringLiteral("view/showExifInformation"), showExifInformation);
    values.insert(QStringLiteral("view/imageInformationPosition"),
                      static_cast<int>(imageInformationPosition));
    values.insert(QStringLiteral("view/showStatusBar"), showStatusBar);
    values.insert(QStringLiteral("view/showImageInformation"), showImageInformation);
    values.insert(QStringLiteral("view/showZoomInformation"), showZoomInformation);
    values.insert(QStringLiteral("view/showTooltips"), showTooltips);
    values.insert(QStringLiteral("view/moveWindowByDraggingImage"),
                      moveWindowByDraggingImage);
    values.insert(QStringLiteral("view/enableImagePanningAfterZoom"),
                      enableImagePanningAfterZoom);
    values.insert(QStringLiteral("view/backgroundColor"), backgroundColor);
    values.insert(QStringLiteral("view/useCustomCanvasBackgroundColor"),
                      useCustomCanvasBackgroundColor);
    values.insert(QStringLiteral("image/autoOrientation"), autoOrientation);
    values.insert(QStringLiteral("video/enabled"), enableVideoPlayback);
    values.insert(QStringLiteral("video/pauseOnClick"), pauseVideoOnClick);
    values.insert(QStringLiteral("video/unloadPlayer"), unloadVideoPlayerWhenIdle);
    values.insert(QStringLiteral("video/unloadPlayerDelaySeconds"),
                  std::clamp(videoPlayerUnloadDelaySeconds, 0,
                             MaximumVideoPlayerUnloadDelaySeconds));
    logging.addSettingsValues(values);
    values.insert(
        QStringLiteral("image/archiveImageEntryLimitMiB"),
        archiveImageEntryLimitMiB < 0
            ? DefaultArchiveImageEntryLimitMiB
            : std::min(archiveImageEntryLimitMiB, MaximumArchiveImageEntryLimitMiB));
    values.insert(
        QStringLiteral("image/overallCacheBudgetMiB"),
        std::clamp(overallCacheBudgetMiB, 0, MaximumOverallCacheBudgetMiB));
    values.insert(QStringLiteral("image/advancedCacheSizeControls"),
                      advancedCacheSizeControls);
    values.insert(QStringLiteral("image/keepOnlyNearbyPages"), keepOnlyNearbyPages);
    values.insert(QStringLiteral("image/releaseMemoryWhenMinimized"),
                  releaseMemoryWhenMinimized);
    values.insert(
        QStringLiteral("image/decodedImageCacheMiB"),
        std::clamp(decodedImageCacheMiB, 0, MaximumOverallCacheBudgetMiB));
    values.insert(
        QStringLiteral("image/scaledImageCacheMiB"),
        std::clamp(scaledImageCacheMiB, 0, MaximumOverallCacheBudgetMiB));
    values.insert(
        QStringLiteral("image/collectionListingCacheMiB"),
        std::clamp(collectionListingCacheMiB, 0, MaximumOverallCacheBudgetMiB));
    values.insert(QStringLiteral("image/scalingMode"), static_cast<int>(imageScalingMode));
    values.insert(QStringLiteral("image/reducedDecoding"), static_cast<int>(reducedDecoding));
    values.insert(QStringLiteral("image/prefetchPagesAhead"),
                  std::clamp(prefetchPagesAhead, 0, MaximumPrefetchPagesAhead));
    values.insert(QStringLiteral("image/prefetchThreads"),
                  std::clamp(prefetchThreads, 1, MaximumPrefetchThreads));
    values.insert(QStringLiteral("image/prefetchMemoryPercent"),
                  std::clamp(prefetchMemoryPercent, MinimumPrefetchMemoryPercent,
                             MaximumPrefetchMemoryPercent));
    values.insert(QStringLiteral("image/pageTurnSettleMs"),
                  std::clamp(pageTurnSettleMilliseconds, 0, MaximumPageTurnSettleMilliseconds));
    // Keep the old setting in sync for older KetupaView versions.
    values.insert(QStringLiteral("image/smoothScaling"),
                      imageScalingMode != ImageScalingMode::Fast);

    for (auto it = keyboardShortcuts.cbegin(); it != keyboardShortcuts.cend(); ++it) {
        values.insert(QStringLiteral("keyboard/") + it.key(), it.value());
    }
    for (auto it = mouseActions.cbegin(); it != mouseActions.cend(); ++it) {
        values.insert(QStringLiteral("mouse/") + QString::number(it.key()),
                      static_cast<int>(it.value()));
    }
    return values;
}

void ViewerPreferences::save(QSettings &settings) const
{
    const QVariantMap values = settingsValues();
    for (auto it = values.cbegin(); it != values.cend(); ++it) {
        settings.setValue(it.key(), it.value());
    }
    // Legacy key, migrated to folderPageBoundary by load().
    settings.remove(generalSettingsKey(u"pageBoundary"));
    // Options of the former libmpv player; Qt Multimedia has no equivalent.
    for (const char *key : {"video/mpvConfigDirectory", "video/hideMediaControls",
                            "video/decoderThreads"}) {
        settings.remove(QString::fromLatin1(key));
    }
}


MouseAction mouseAction(const ViewerPreferences &preferences, MouseInput input) noexcept
{
    return preferences.mouseActions.value(static_cast<int>(input), MouseAction::None);
}

ImageCacheBudgets splitCacheBudget(const ViewerPreferences &preferences) noexcept
{
    return preferences.advancedCacheSizeControls
        ? imageCacheBudgetsForIndividualMiB(preferences.decodedImageCacheMiB,
                                            preferences.scaledImageCacheMiB,
                                            preferences.collectionListingCacheMiB)
        : imageCacheBudgetsForMiB(preferences.overallCacheBudgetMiB);
}

} // namespace ketupaview
