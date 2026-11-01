#include <ketupaview/core/viewer_preferences.h>

#include <QCoreApplication>

#include <algorithm>

namespace ketupaview {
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
    const QString value = settings.value(QStringLiteral("general/escapeBehavior")).toString();
    if (value == QStringLiteral("close-window")) {
        return EscapeBehavior::CloseWindow;
    }
    if (value == QStringLiteral("none")) {
        return EscapeBehavior::DoNothing;
    }
    return EscapeBehavior::ExitFullscreen;
}

} // namespace

ViewerPreferences ViewerPreferences::defaults()
{
    ViewerPreferences preferences;
    preferences.keyboardShortcuts = {
        {QStringLiteral("openImageAction"), QStringLiteral("Ctrl+O")},
        {QStringLiteral("openFolderAction"), QStringLiteral("Ctrl+Shift+O")},
        {QStringLiteral("openNewInstanceAction"), QString()},
        {QStringLiteral("closeCurrentSourceAction"), QString()},
        {QStringLiteral("preferencesAction"), QStringLiteral("Ctrl+Comma")},
        {QStringLiteral("deleteCurrentFileAction"), QStringLiteral("Delete")},
        {QStringLiteral("showExifInformationAction"), QStringLiteral("I")},
        {QStringLiteral("previousPageAction"), QStringLiteral("Left")},
        {QStringLiteral("nextPageAction"), QStringLiteral("Right")},
        {QStringLiteral("previousCollectionAction"), QStringLiteral("Ctrl+Left")},
        {QStringLiteral("nextCollectionAction"), QStringLiteral("Ctrl+Right")},
        {QStringLiteral("slideshowStopAction"), QStringLiteral("Ctrl+0")},
        {QStringLiteral("slideshowInterval1Action"), QStringLiteral("Ctrl+1")},
        {QStringLiteral("slideshowInterval2Action"), QStringLiteral("Ctrl+2")},
        {QStringLiteral("slideshowInterval3Action"), QStringLiteral("Ctrl+3")},
        {QStringLiteral("slideshowInterval4Action"), QStringLiteral("Ctrl+4")},
        {QStringLiteral("slideshowInterval5Action"), QStringLiteral("Ctrl+5")},
        {QStringLiteral("slideshowInterval6Action"), QStringLiteral("Ctrl+6")},
        {QStringLiteral("slideshowInterval7Action"), QStringLiteral("Ctrl+7")},
        {QStringLiteral("slideshowInterval8Action"), QStringLiteral("Ctrl+8")},
        {QStringLiteral("slideshowInterval9Action"), QStringLiteral("Ctrl+9")},
        {QStringLiteral("fitWindowAction"), QStringLiteral("F")},
        {QStringLiteral("fitWidthAction"), QStringLiteral("W")},
        {QStringLiteral("actualSizeAction"), QStringLiteral("1")},
        {QStringLiteral("zoomInAction"), QStringLiteral("+")},
        {QStringLiteral("zoomOutAction"), QStringLiteral("-")},
        {QStringLiteral("rotateClockwiseAction"), QStringLiteral("R")},
        {QStringLiteral("rotateCounterClockwiseAction"), QStringLiteral("Shift+R")},
        {QStringLiteral("flipHorizontalAction"), QStringLiteral("H")},
        {QStringLiteral("flipVerticalAction"), QStringLiteral("V")},
        {QStringLiteral("toggleFullscreenAction"), QStringLiteral("F11")},
        {QStringLiteral("leaveFullscreenAction"), QStringLiteral("Esc")},
    };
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
    ViewerPreferences preferences = defaults();
    const QString language = settings.value(QStringLiteral("general/language"),
                                             preferences.language).toString();
    if (language == QStringLiteral("system") || language == QStringLiteral("en") ||
        language == QStringLiteral("hu") || language == QStringLiteral("ja") ||
        language == QStringLiteral("de") || language == QStringLiteral("it")) {
        preferences.language = language;
    }
    preferences.rememberLastDirectory =
        settings.value(QStringLiteral("general/rememberLastDirectory"), true).toBool();
    preferences.rememberCollectionPosition =
        settings.value(QStringLiteral("general/rememberCollectionPosition"), false).toBool();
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
    preferences.alwaysOnTop = settings.value(QStringLiteral("general/alwaysOnTop"), false).toBool();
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
                       DefaultOverallCacheBudgetMiB).toInt(&cacheBudgetValid);
    preferences.overallCacheBudgetMiB =
        cacheBudgetValid && overallCacheBudgetMiB >= 0
            ? std::min(overallCacheBudgetMiB, MaximumOverallCacheBudgetMiB)
            : DefaultOverallCacheBudgetMiB;
    preferences.advancedCacheSizeControls =
        settings.value(QStringLiteral("image/advancedCacheSizeControls"), false).toBool();
    const auto readCacheBudget = [&settings](const QString &key, int fallback) {
        bool valid = false;
        const int budgetMiB = settings.value(key, fallback).toInt(&valid);
        return valid && budgetMiB >= 0
                   ? std::min(budgetMiB, MaximumOverallCacheBudgetMiB)
                   : fallback;
    };
    preferences.decodedImageCacheMiB = readCacheBudget(
        QStringLiteral("image/decodedImageCacheMiB"), DefaultDecodedImageCacheBudgetMiB);
    preferences.scaledImageCacheMiB = readCacheBudget(
        QStringLiteral("image/scaledImageCacheMiB"), DefaultScaledImageCacheBudgetMiB);
    preferences.collectionListingCacheMiB = readCacheBudget(
        QStringLiteral("image/collectionListingCacheMiB"),
        DefaultCollectionListingCacheBudgetMiB);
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
    preferences.escapeBehavior = readEscapeBehavior(settings);
    preferences.folderPageBoundary = readBoundary(
        settings, QStringLiteral("general/folderPageBoundary"),
        readBoundary(settings, QStringLiteral("general/pageBoundary"), NavigationBoundary::Stop));
    preferences.archivePageBoundary = readBoundary(
        settings, QStringLiteral("general/archivePageBoundary"), NavigationBoundary::Stop);
    preferences.collectionBoundary = readBoundary(
        settings, QStringLiteral("general/collectionBoundary"), NavigationBoundary::Stop);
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

void ViewerPreferences::save(QSettings &settings) const
{
    const QString savedLanguage =
        language == QStringLiteral("en") || language == QStringLiteral("hu") ||
                language == QStringLiteral("ja") || language == QStringLiteral("de") ||
                language == QStringLiteral("it")
            ? language
            : QStringLiteral("system");
    settings.setValue(QStringLiteral("general/language"), savedLanguage);
    settings.setValue(QStringLiteral("general/rememberLastDirectory"), rememberLastDirectory);
    settings.setValue(QStringLiteral("general/rememberCollectionPosition"),
                      rememberCollectionPosition);
    settings.setValue(QStringLiteral("slideshow/repeat"), slideshowRepeat);
    settings.setValue(QStringLiteral("slideshow/random"), slideshowRandom);
    QVariantList additionalSlideshowIntervals;
    for (const int interval : slideshowAdditionalIntervalsSeconds) {
        if (std::find(AdditionalSlideshowIntervalsSeconds.begin(),
                      AdditionalSlideshowIntervalsSeconds.end(), interval) !=
                AdditionalSlideshowIntervalsSeconds.end() &&
            !additionalSlideshowIntervals.contains(interval)) {
            additionalSlideshowIntervals.push_back(interval);
        }
    }
    settings.setValue(QStringLiteral("slideshow/additionalIntervalsSeconds"),
                      additionalSlideshowIntervals);
    settings.setValue(QStringLiteral("general/alwaysOnTop"), alwaysOnTop);
    settings.setValue(QStringLiteral("general/escapeBehavior"), escapeBehaviorName(escapeBehavior));
    settings.setValue(QStringLiteral("general/folderPageBoundary"),
                      boundaryName(folderPageBoundary));
    settings.setValue(QStringLiteral("general/archivePageBoundary"),
                      boundaryName(archivePageBoundary));
    settings.remove(QStringLiteral("general/pageBoundary"));
    settings.setValue(QStringLiteral("general/collectionBoundary"),
                      boundaryName(collectionBoundary));
    settings.setValue(QStringLiteral("view/appearanceMode"),
                      static_cast<int>(appearanceMode));
    settings.setValue(QStringLiteral("view/borderlessWindow"), borderlessWindow);
    settings.setValue(QStringLiteral("view/showWindowBorder"), showWindowBorder);
    settings.setValue(QStringLiteral("view/showBorderWhenUnfocused"), showBorderWhenUnfocused);
    settings.setValue(QStringLiteral("view/blendBorderIntoWindowWhenUnfocused"),
                      blendBorderIntoWindowWhenUnfocused);
    settings.setValue(QStringLiteral("view/windowBorderWidth"), windowBorderWidth);
    settings.setValue(QStringLiteral("view/windowBorderColor"), windowBorderColor);
    settings.setValue(QStringLiteral("view/chromeOpacityPercent"),
                      std::clamp(chromeOpacityPercent, 0, 100));
    settings.setValue(QStringLiteral("view/imageOverlayOpacityPercent"),
                      std::clamp(imageOverlayOpacityPercent, 0, 100));
    settings.setValue(QStringLiteral("view/showNavigationControls"), showNavigationControls);
    settings.setValue(
        QStringLiteral("view/navigationControlHideDelaySeconds"),
        std::clamp(navigationControlHideDelaySeconds, 0,
                   MaximumNavigationControlHideDelaySeconds));
    settings.setValue(QStringLiteral("view/mediaControlOpacityPercent"),
                      std::clamp(mediaControlOpacityPercent, 0, 100));
    settings.setValue(QStringLiteral("view/enableNotifications"), enableNotifications);
    settings.setValue(QStringLiteral("view/notificationOpacityPercent"),
                      std::clamp(notificationOpacityPercent, 0, 100));
    settings.setValue(QStringLiteral("view/showMenuBar"), alwaysShowMenuBar);
    settings.setValue(QStringLiteral("view/menuBarHideDelaySeconds"),
                      std::clamp(menuBarHideDelaySeconds, 0, MaximumMenuBarHideDelaySeconds));
    settings.setValue(QStringLiteral("view/hideTitleBarWithMenuBar"), hideTitleBarWithMenuBar);
    settings.setValue(QStringLiteral("view/hideStatusBarWithMenuBar"), hideStatusBarWithMenuBar);
    settings.setValue(QStringLiteral("view/showCompactImageCounter"), showCompactImageCounter);
    settings.setValue(QStringLiteral("view/compactCounterPosition"),
                      static_cast<int>(compactCounterPosition));
    settings.setValue(QStringLiteral("view/showExifInformation"), showExifInformation);
    settings.setValue(QStringLiteral("view/imageInformationPosition"),
                      static_cast<int>(imageInformationPosition));
    settings.setValue(QStringLiteral("view/showStatusBar"), showStatusBar);
    settings.setValue(QStringLiteral("view/showImageInformation"), showImageInformation);
    settings.setValue(QStringLiteral("view/showZoomInformation"), showZoomInformation);
    settings.setValue(QStringLiteral("view/showTooltips"), showTooltips);
    settings.setValue(QStringLiteral("view/moveWindowByDraggingImage"),
                      moveWindowByDraggingImage);
    settings.setValue(QStringLiteral("view/enableImagePanningAfterZoom"),
                      enableImagePanningAfterZoom);
    settings.setValue(QStringLiteral("view/backgroundColor"), backgroundColor);
    settings.setValue(QStringLiteral("view/useCustomCanvasBackgroundColor"),
                      useCustomCanvasBackgroundColor);
    settings.setValue(QStringLiteral("image/autoOrientation"), autoOrientation);
    settings.setValue(
        QStringLiteral("image/archiveImageEntryLimitMiB"),
        archiveImageEntryLimitMiB < 0
            ? DefaultArchiveImageEntryLimitMiB
            : std::min(archiveImageEntryLimitMiB, MaximumArchiveImageEntryLimitMiB));
    settings.setValue(
        QStringLiteral("image/overallCacheBudgetMiB"),
        std::clamp(overallCacheBudgetMiB, 0, MaximumOverallCacheBudgetMiB));
    settings.setValue(QStringLiteral("image/advancedCacheSizeControls"),
                      advancedCacheSizeControls);
    settings.setValue(
        QStringLiteral("image/decodedImageCacheMiB"),
        std::clamp(decodedImageCacheMiB, 0, MaximumOverallCacheBudgetMiB));
    settings.setValue(
        QStringLiteral("image/scaledImageCacheMiB"),
        std::clamp(scaledImageCacheMiB, 0, MaximumOverallCacheBudgetMiB));
    settings.setValue(
        QStringLiteral("image/collectionListingCacheMiB"),
        std::clamp(collectionListingCacheMiB, 0, MaximumOverallCacheBudgetMiB));
    settings.setValue(QStringLiteral("image/scalingMode"), static_cast<int>(imageScalingMode));
    // Keep the old setting in sync for older KetupaView versions.
    settings.setValue(QStringLiteral("image/smoothScaling"),
                      imageScalingMode != ImageScalingMode::Fast);

    settings.beginGroup(QStringLiteral("keyboard"));
    for (auto it = keyboardShortcuts.cbegin(); it != keyboardShortcuts.cend(); ++it) {
        settings.setValue(it.key(), it.value());
    }
    settings.endGroup();

    settings.beginGroup(QStringLiteral("mouse"));
    for (auto it = mouseActions.cbegin(); it != mouseActions.cend(); ++it) {
        settings.setValue(QString::number(it.key()), static_cast<int>(it.value()));
    }
    settings.endGroup();
}

QString mouseInputName(MouseInput input)
{
    switch (input) {
    case MouseInput::LeftButton:
        return QCoreApplication::translate("ViewerPreferences", "Left button");
    case MouseInput::MiddleButton:
        return QCoreApplication::translate("ViewerPreferences", "Middle button");
    case MouseInput::RightButton:
        return QCoreApplication::translate("ViewerPreferences", "Right button");
    case MouseInput::BackButton:
        return QCoreApplication::translate("ViewerPreferences", "Back / X button");
    case MouseInput::ForwardButton:
        return QCoreApplication::translate("ViewerPreferences", "Forward / Y button");
    case MouseInput::WheelUp:
        return QCoreApplication::translate("ViewerPreferences", "Wheel up");
    case MouseInput::WheelDown:
        return QCoreApplication::translate("ViewerPreferences", "Wheel down");
    case MouseInput::DoubleClick:
        return QCoreApplication::translate("ViewerPreferences", "Double-click");
    case MouseInput::LeftSideClick:
        return QCoreApplication::translate("ViewerPreferences", "Left screen-side click");
    case MouseInput::RightSideClick:
        return QCoreApplication::translate("ViewerPreferences", "Right screen-side click");
    }
    return QCoreApplication::translate("ViewerPreferences", "Unknown input");
}

QString mouseActionName(MouseAction action)
{
    switch (action) {
    case MouseAction::None:
        return QCoreApplication::translate("ViewerPreferences", "No action");
    case MouseAction::Pan:
        return QCoreApplication::translate("ViewerPreferences", "Pan image");
    case MouseAction::OpenImage:
        return QCoreApplication::translate("ViewerPreferences", "Open image");
    case MouseAction::OpenFolder:
        return QCoreApplication::translate("ViewerPreferences", "Open folder");
    case MouseAction::PreviousPage:
        return QCoreApplication::translate("ViewerPreferences", "Previous image/page");
    case MouseAction::NextPage:
        return QCoreApplication::translate("ViewerPreferences", "Next image/page");
    case MouseAction::PreviousCollection:
        return QCoreApplication::translate("ViewerPreferences", "Previous folder/archive");
    case MouseAction::NextCollection:
        return QCoreApplication::translate("ViewerPreferences", "Next folder/archive");
    case MouseAction::ZoomIn:
        return QCoreApplication::translate("ViewerPreferences", "Zoom in");
    case MouseAction::ZoomOut:
        return QCoreApplication::translate("ViewerPreferences", "Zoom out");
    case MouseAction::FitToWindow:
        return QCoreApplication::translate("ViewerPreferences", "Fit to window");
    case MouseAction::FitToWidth:
        return QCoreApplication::translate("ViewerPreferences", "Fit to width");
    case MouseAction::ActualSize:
        return QCoreApplication::translate("ViewerPreferences", "Actual size");
    case MouseAction::ToggleFullscreen:
        return QCoreApplication::translate("ViewerPreferences", "Toggle fullscreen");
    case MouseAction::RotateClockwise:
        return QCoreApplication::translate("ViewerPreferences", "Rotate clockwise");
    case MouseAction::RotateCounterClockwise:
        return QCoreApplication::translate("ViewerPreferences", "Rotate counter-clockwise");
    case MouseAction::FlipHorizontal:
        return QCoreApplication::translate("ViewerPreferences", "Flip horizontally");
    case MouseAction::FlipVertical:
        return QCoreApplication::translate("ViewerPreferences", "Flip vertically");
    }
    return QCoreApplication::translate("ViewerPreferences", "No action");
}

QString commandName(const QString &commandId)
{
    if (commandId == QStringLiteral("openImageAction")) {
        return QCoreApplication::translate("ViewerPreferences", "Open image");
    }
    if (commandId == QStringLiteral("openFolderAction")) {
        return QCoreApplication::translate("ViewerPreferences", "Open folder");
    }
    if (commandId == QStringLiteral("openNewInstanceAction")) {
        return QCoreApplication::translate("ViewerPreferences", "Open as new instance");
    }
    if (commandId == QStringLiteral("closeCurrentSourceAction")) {
        return QCoreApplication::translate("ViewerPreferences", "Close");
    }
    if (commandId == QStringLiteral("preferencesAction")) {
        return QCoreApplication::translate("ViewerPreferences", "Preferences");
    }
    if (commandId == QStringLiteral("deleteCurrentFileAction")) {
        return QCoreApplication::translate("ViewerPreferences", "Delete current file");
    }
    if (commandId == QStringLiteral("showExifInformationAction")) {
        return QCoreApplication::translate("ViewerPreferences", "Show EXIF information");
    }
    if (commandId == QStringLiteral("previousPageAction")) {
        return QCoreApplication::translate("ViewerPreferences", "Previous image/page");
    }
    if (commandId == QStringLiteral("nextPageAction")) {
        return QCoreApplication::translate("ViewerPreferences", "Next image/page");
    }
    if (commandId == QStringLiteral("previousCollectionAction")) {
        return QCoreApplication::translate("ViewerPreferences", "Previous folder/archive");
    }
    if (commandId == QStringLiteral("nextCollectionAction")) {
        return QCoreApplication::translate("ViewerPreferences", "Next folder/archive");
    }
    if (commandId == QStringLiteral("slideshowStopAction")) {
        return QCoreApplication::translate("ViewerPreferences", "Stop slideshow");
    }
    for (int interval = 1; interval <= 9; ++interval) {
        if (commandId == QStringLiteral("slideshowInterval%1Action").arg(interval)) {
            return QCoreApplication::translate("ViewerPreferences", "Slideshow: %n second(s)",
                                               nullptr, interval);
        }
    }
    if (commandId == QStringLiteral("fitWindowAction")) {
        return QCoreApplication::translate("ViewerPreferences", "Fit to window");
    }
    if (commandId == QStringLiteral("fitWidthAction")) {
        return QCoreApplication::translate("ViewerPreferences", "Fit to width");
    }
    if (commandId == QStringLiteral("actualSizeAction")) {
        return QCoreApplication::translate("ViewerPreferences", "Actual size");
    }
    if (commandId == QStringLiteral("zoomInAction")) {
        return QCoreApplication::translate("ViewerPreferences", "Zoom in");
    }
    if (commandId == QStringLiteral("zoomOutAction")) {
        return QCoreApplication::translate("ViewerPreferences", "Zoom out");
    }
    if (commandId == QStringLiteral("toggleFullscreenAction")) {
        return QCoreApplication::translate("ViewerPreferences", "Toggle fullscreen");
    }
    if (commandId == QStringLiteral("rotateClockwiseAction")) {
        return QCoreApplication::translate("ViewerPreferences", "Rotate clockwise");
    }
    if (commandId == QStringLiteral("rotateCounterClockwiseAction")) {
        return QCoreApplication::translate("ViewerPreferences", "Rotate counter-clockwise");
    }
    if (commandId == QStringLiteral("flipHorizontalAction")) {
        return QCoreApplication::translate("ViewerPreferences", "Flip horizontally");
    }
    if (commandId == QStringLiteral("flipVerticalAction")) {
        return QCoreApplication::translate("ViewerPreferences", "Flip vertically");
    }
    if (commandId == QStringLiteral("leaveFullscreenAction")) {
        return QCoreApplication::translate("ViewerPreferences", "Escape / close action");
    }
    return commandId;
}

MouseAction mouseAction(const ViewerPreferences &preferences, MouseInput input) noexcept
{
    return preferences.mouseActions.value(static_cast<int>(input), MouseAction::None);
}

} // namespace ketupaview
