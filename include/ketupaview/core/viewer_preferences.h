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
#include <cstdint>

namespace ketupaview {

inline constexpr int DefaultArchiveImageEntryLimitMiB = 256;
inline constexpr int MaximumArchiveImageEntryLimitMiB = 1024 * 1024;
inline constexpr int DefaultMenuBarHideDelaySeconds = 1;
inline constexpr int MaximumMenuBarHideDelaySeconds = 60;
inline constexpr int DefaultNavigationControlHideDelaySeconds = 3;
inline constexpr int MaximumNavigationControlHideDelaySeconds = 60;
inline constexpr int DefaultMediaControlOpacityPercent = 90;
inline constexpr int DefaultNotificationOpacityPercent = DefaultMediaControlOpacityPercent;
inline constexpr int DefaultVideoPlayerUnloadDelaySeconds = 30;
inline constexpr int MaximumVideoPlayerUnloadDelaySeconds = 3600;
// How many remembered reading positions are kept (the most recently
// updated); any negative value means no limit, which is the default.
inline constexpr int UnlimitedRememberedPositions = -1;
inline constexpr int MaximumRememberedPositionLimit = 1000000;
// Neighbor prefetch: pages decoded ahead in the reading direction (0: off),
// worker threads, and the share of the decoded-image cache prefetched pages
// may fill, so many small pages are prefetched but only a few large ones.
inline constexpr int DefaultPrefetchPagesAhead = 4;
inline constexpr int MaximumPrefetchPagesAhead = 32;
inline constexpr int DefaultPrefetchThreads = 2;
inline constexpr int MaximumPrefetchThreads = 8;
inline constexpr int DefaultPrefetchMemoryPercent = 50;
inline constexpr int MinimumPrefetchMemoryPercent = 10;
inline constexpr int MaximumPrefetchMemoryPercent = 90;
// Keep only the decoded pages around the current one instead of every page
// seen until the decoded-image cache is full.
inline constexpr bool DefaultKeepOnlyNearbyPages = true;
// Fast page turning: a step waits this long for the next one before its page
// is loaded (0: every step loads at once).
inline constexpr int DefaultPageTurnSettleMilliseconds = 150;
inline constexpr int MaximumPageTurnSettleMilliseconds = 1000;
// The thumbnail overview's disk cache: its size limit, and whether it is
// kept between sessions.
inline constexpr int DefaultThumbnailCacheLimitMiB = 512;
inline constexpr int MinimumThumbnailCacheLimitMiB = 16;
inline constexpr int MaximumThumbnailCacheLimitMiB = 64 * 1024;
inline constexpr std::array<int, 7> AdditionalSlideshowIntervalsSeconds{
    10, 15, 20, 25, 30, 60, 90};

enum class ThumbnailCacheMode : int {
    // Kept between sessions; the thumbnails used longest ago are removed
    // when the cache grows past its limit.
    KeepUntilLimit = 0,
    // Removed when KetupaView closes (the limit still applies meanwhile).
    ClearOnClose = 1,
};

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

// Which file picker the Open file/folder commands use (Linux only; other
// systems always use the native dialog). Automatic picks the built-in Qt
// dialog only where the system picker would hide a file's real folder.
enum class FilePickerMode : int {
    Automatic = 0,
    System = 1,
    BuiltIn = 2,
};

enum class ImageScalingMode : int {
    Fast = 0,
    Smooth = 1,
    HighQuality = 2,
};

// Which still images are decoded at the size the window shows them instead
// of at full resolution (the full image is decoded when zooming in past it).
enum class ReducedDecoding : int {
    Off = 0,
    // Only formats whose decoder makes a smaller image directly (JPEG, and
    // other Qt plugins that support scaled reading, and WebP).
    FastFormats = 1,
    // Also every other format: decoded fully, then reduced on the worker so
    // the caches hold the smaller copy.
    AllFormats = 2,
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
    int rememberedPositionLimit = UnlimitedRememberedPositions;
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
    ReducedDecoding reducedDecoding = ReducedDecoding::AllFormats;
    int prefetchPagesAhead = DefaultPrefetchPagesAhead;
    int prefetchThreads = DefaultPrefetchThreads;
    int prefetchMemoryPercent = DefaultPrefetchMemoryPercent;
    bool keepOnlyNearbyPages = DefaultKeepOnlyNearbyPages;
    // Drop the image caches (all but the page on screen) while the window is
    // minimized, and return the freed memory to the system.
    bool releaseMemoryWhenMinimized = true;
    int pageTurnSettleMilliseconds = DefaultPageTurnSettleMilliseconds;
    // Zero means no application-level cap; platform memory limits still apply.
    int archiveImageEntryLimitMiB = DefaultArchiveImageEntryLimitMiB;
    int overallCacheBudgetMiB = DefaultOverallCacheBudgetMiB;
    bool advancedCacheSizeControls = false;
    int decodedImageCacheMiB = DefaultDecodedImageCacheBudgetMiB;
    int scaledImageCacheMiB = DefaultScaledImageCacheBudgetMiB;
    int collectionListingCacheMiB = DefaultCollectionListingCacheBudgetMiB;
    EscapeBehavior escapeBehavior = EscapeBehavior::ExitFullscreen;
    FilePickerMode filePicker = FilePickerMode::Automatic;
    ThumbnailCacheMode thumbnailCache = ThumbnailCacheMode::KeepUntilLimit;
    int thumbnailCacheLimitMiB = DefaultThumbnailCacheLimitMiB;
    NavigationBoundary folderPageBoundary = NavigationBoundary::Stop;
    NavigationBoundary archivePageBoundary = NavigationBoundary::Stop;
    NavigationBoundary collectionBoundary = NavigationBoundary::Stop;
    AppearanceMode appearanceMode = AppearanceMode::Dark;
    bool useCustomCanvasBackgroundColor = false;
    QString backgroundColor = QStringLiteral("#202020");
    QMap<QString, QString> keyboardShortcuts;
    QMap<int, MouseAction> mouseActions;
    // Video files play in the image view (when the build has Qt Multimedia).
    bool enableVideoPlayback = true;
    // A left click on a playing video pauses or resumes it (when the left
    // button is bound to Pan or nothing). Off, clicks never pause.
    bool pauseVideoOnClick = true;
    // Close the player (freeing its memory) once no video has been shown for
    // videoPlayerUnloadDelaySeconds; moving between videos keeps it open.
    bool unloadVideoPlayerWhenIdle = false;
    int videoPlayerUnloadDelaySeconds = DefaultVideoPlayerUnloadDelaySeconds;
    // The diagnostic log beside the settings file ([logging] group).
    LoggingSettings logging;

    // The defaults for this machine: the cache budgets scale down with its
    // RAM (see defaultOverallCacheBudgetMiB()).
    [[nodiscard]] static ViewerPreferences defaults();
    // The defaults for a machine with `physicalMemoryMiB` of RAM (0: unknown).
    [[nodiscard]] static ViewerPreferences defaults(std::int64_t physicalMemoryMiB);
    // Reads the stored preferences. A stored cache budget larger than this
    // machine's RAM falls back to its default (the stored value is kept, so a
    // settings file shared with a larger machine is not rewritten).
    [[nodiscard]] static ViewerPreferences load(QSettings &settings);
    [[nodiscard]] static ViewerPreferences load(QSettings &settings,
                                                std::int64_t physicalMemoryMiB);
    // Every persisted preference as settings key -> stored value (keys use
    // the "group/name" form). save() writes all of them; callers comparing two
    // snapshots can write only the keys whose values differ.
    [[nodiscard]] QVariantMap settingsValues() const;
    void save(QSettings &settings) const;
};

// The settings key of the preference `name` in the General group. QSettings'
// INI writer stores a group named "general" (in any case) as [%General] and
// reads it back as "General", so only this spelling survives a restart (and
// files written with "general/" keys load with it).
[[nodiscard]] QString generalSettingsKey(QStringView name);

// Defined in viewer_display_names.cpp.
[[nodiscard]] QString mouseInputName(MouseInput input);
[[nodiscard]] QString mouseActionName(MouseAction action);
[[nodiscard]] MouseAction mouseAction(const ViewerPreferences &preferences,
                                      MouseInput input) noexcept;

// How the cache budget preferences divide into the three caches: the
// individual sizes with advanced controls, otherwise the overall budget.
[[nodiscard]] ImageCacheBudgets splitCacheBudget(const ViewerPreferences &preferences) noexcept;

} // namespace ketupaview
