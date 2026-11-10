#pragma once

#include <QMap>
#include <QList>
#include <QSettings>
#include <QString>
#include <QVariantMap>

#include <ketupaview/core/image_cache_budget.h>
#include <ketupaview/core/logging_settings.h>
// Keyboard command IDs, defaults and names; kept here for existing includers.
#include <ketupaview/core/keyboard_commands.h>

#include <array>

namespace ketupaview {

inline constexpr int DefaultArchiveImageEntryLimitMiB = 256;
inline constexpr int MaximumArchiveImageEntryLimitMiB = 1024 * 1024;
inline constexpr int DefaultMenuBarHideDelaySeconds = 1;
inline constexpr int MaximumMenuBarHideDelaySeconds = 60;
inline constexpr int DefaultNavigationControlHideDelaySeconds = 3;
inline constexpr int MaximumNavigationControlHideDelaySeconds = 60;
inline constexpr int DefaultMediaControlOpacityPercent = 90;
inline constexpr int DefaultNotificationOpacityPercent = DefaultMediaControlOpacityPercent;
// Video decoder threads offered in Preferences; 0 leaves the count to mpv.
inline constexpr std::array<int, 5> VideoDecoderThreadChoices{0, 1, 2, 4, 8};
inline constexpr int DefaultVideoPlayerUnloadDelaySeconds = 30;
inline constexpr int MaximumVideoPlayerUnloadDelaySeconds = 3600;
inline constexpr std::array<int, 7> AdditionalSlideshowIntervalsSeconds{
    10, 15, 20, 25, 30, 60, 90};

enum class NavigationBoundary : int {
    Stop = 0,
    Wrap = 1,
};

enum class CompactCounterPosition : int {
    BottomLeft = 0,
    BottomRight,
    TopLeft,
    TopRight,
};

enum class ImageInformationPosition : int {
    TopLeft = 0,
    TopRight,
};

enum class AppearanceMode : int {
    Dark = 0,
    Light = 1,
};

enum class EscapeBehavior : int {
    ExitFullscreen = 0,
    CloseWindow = 1,
    DoNothing = 2,
};

enum class ImageScalingMode : int {
    Fast = 0,
    Smooth = 1,
    HighQuality = 2,
};

enum class MouseInput : int {
    LeftButton = 0,
    MiddleButton,
    RightButton,
    BackButton,
    ForwardButton,
    WheelUp,
    WheelDown,
    DoubleClick,
    LeftSideClick,
    RightSideClick,
};

enum class MouseAction : int {
    None = 0,
    Pan,
    OpenImage,
    OpenFolder,
    PreviousPage,
    NextPage,
    PreviousCollection,
    NextCollection,
    ZoomIn,
    ZoomOut,
    FitToWindow,
    FitToWidth,
    ActualSize,
    ToggleFullscreen,
    RotateClockwise,
    RotateCounterClockwise,
    FlipHorizontal,
    FlipVertical,
};

struct ViewerPreferences final {
    QString language = QStringLiteral("system");
    bool rememberLastDirectory = true;
    bool rememberCollectionPosition = false;
    bool slideshowRepeat = false;
    bool slideshowRandom = false;
    QList<int> slideshowAdditionalIntervalsSeconds;
    bool alwaysOnTop = false;
    bool borderlessWindow = false;
    bool showWindowBorder = false;
    bool showBorderWhenUnfocused = false;
    bool blendBorderIntoWindowWhenUnfocused = true;
    int windowBorderWidth = 5;
    QString windowBorderColor = QStringLiteral("#00FFFF");
    int chromeOpacityPercent = 100;
    int imageOverlayOpacityPercent = 70;
    bool showNavigationControls = true;
    int navigationControlHideDelaySeconds = DefaultNavigationControlHideDelaySeconds;
    int mediaControlOpacityPercent = DefaultMediaControlOpacityPercent;
    // Look of the media controls, notifications, EXIF box and page counter:
    // a built-in theme id or a section of theme.ini next to the settings
    // file. Unknown ids fall back to the default theme when applied.
    QString theme = QStringLiteral("compact");
    bool enableNotifications = true;
    int notificationOpacityPercent = DefaultNotificationOpacityPercent;
    bool alwaysShowMenuBar = true;
    int menuBarHideDelaySeconds = DefaultMenuBarHideDelaySeconds;
    bool hideTitleBarWithMenuBar = true;
    bool hideStatusBarWithMenuBar = true;
    bool showCompactImageCounter = true;
    CompactCounterPosition compactCounterPosition = CompactCounterPosition::BottomLeft;
    bool showExifInformation = false;
    ImageInformationPosition imageInformationPosition = ImageInformationPosition::TopLeft;
    bool showStatusBar = true;
    bool showImageInformation = true;
    bool showZoomInformation = true;
    bool showTooltips = false;
    bool moveWindowByDraggingImage = true;
    bool enableImagePanningAfterZoom = true;
    bool autoOrientation = true;
    ImageScalingMode imageScalingMode = ImageScalingMode::HighQuality;
    // Zero means no application-level cap; platform memory limits still apply.
    int archiveImageEntryLimitMiB = DefaultArchiveImageEntryLimitMiB;
    int overallCacheBudgetMiB = DefaultOverallCacheBudgetMiB;
    bool advancedCacheSizeControls = false;
    int decodedImageCacheMiB = DefaultDecodedImageCacheBudgetMiB;
    int scaledImageCacheMiB = DefaultScaledImageCacheBudgetMiB;
    int collectionListingCacheMiB = DefaultCollectionListingCacheBudgetMiB;
    EscapeBehavior escapeBehavior = EscapeBehavior::ExitFullscreen;
    NavigationBoundary folderPageBoundary = NavigationBoundary::Stop;
    NavigationBoundary archivePageBoundary = NavigationBoundary::Stop;
    NavigationBoundary collectionBoundary = NavigationBoundary::Stop;
    AppearanceMode appearanceMode = AppearanceMode::Dark;
    bool useCustomCanvasBackgroundColor = false;
    QString backgroundColor = QStringLiteral("#202020");
    QMap<QString, QString> keyboardShortcuts;
    QMap<int, MouseAction> mouseActions;
    // Video files open in the embedded mpv player (when the build has libmpv).
    bool enableVideoPlayback = true;
    // mpv configuration folder (mpv.conf, input.conf, scripts/...). Empty
    // selects KetupaView's own "mpv" folder next to its settings file.
    QString mpvConfigDirectory;
    // For mpv configurations that turn on mpv's own on-screen controller,
    // which KetupaView's media controls would cover.
    bool hideMediaControlsDuringVideo = false;
    // Decoder threads forced on mpv; 0 (automatic) leaves it to mpv and the
    // user's mpv.conf. Each thread keeps its own frames, so fewer threads use
    // much less memory with high-resolution video.
    int videoDecoderThreads = 0;
    // Close the player (freeing its memory) once no video has been shown for
    // videoPlayerUnloadDelaySeconds; moving between videos keeps it open.
    bool unloadVideoPlayerWhenIdle = false;
    int videoPlayerUnloadDelaySeconds = DefaultVideoPlayerUnloadDelaySeconds;
    // The diagnostic log beside the settings file ([logging] group).
    LoggingSettings logging;

    [[nodiscard]] static ViewerPreferences defaults();
    [[nodiscard]] static ViewerPreferences load(QSettings &settings);
    // Every persisted preference as settings key -> stored value (keys use
    // the "group/name" form). save() writes all of them; callers comparing two
    // snapshots can write only the keys whose values differ.
    [[nodiscard]] QVariantMap settingsValues() const;
    void save(QSettings &settings) const;
};

// Defined in viewer_display_names.cpp.
[[nodiscard]] QString mouseInputName(MouseInput input);
[[nodiscard]] QString mouseActionName(MouseAction action);
[[nodiscard]] MouseAction mouseAction(const ViewerPreferences &preferences,
                                      MouseInput input) noexcept;

} // namespace ketupaview
