#pragma once

#include "automatic_update_checks.h"
#include "remembered_positions_controls.h"
#include "thumbnails/thumbnail_cache_access.h"

#include "core/viewer_preferences.h"

#include <QDialog>

class QDialogButtonBox;
class DiagnosticsPreferencesPage;
class GeneralPreferencesPage;
class ImageProcessingPage;
class KeyboardBindingsPage;
class MediaControlsPreferencesPage;
class MouseBindingsPage;
class SlideshowPreferencesPage;
class OsIntegrationPage;
class PreferencesPageNavigator;
class VideoPreferencesPage;
class ThumbnailsPreferencesPage;
class ViewPreferencesPage;

class PreferencesDialog final : public QDialog {
    Q_OBJECT

public:
    // `themeFile` is theme.ini beside the settings file;
    // `logFilePath` is the application log shown on the Diagnostics page.
    // `rememberedPositions` lets the General page count and forget the
    // remembered reading positions. `updateChecks`, when available, adds the
    // automatic update check option; it is saved when the dialog is accepted.
    // `thumbnailCache` lets the Thumbnails page show and clear the cache.
    explicit PreferencesDialog(const ketupaview::ViewerPreferences &preferences,
                               QWidget *parent = nullptr,
                               QString themeFile = {}, QString logFilePath = {},
                               RememberedPositionsAccess rememberedPositions = {},
                               AutomaticUpdateChecksAccess updateChecks = {},
                               ketupaview::ui::ThumbnailCacheAccess thumbnailCache = {});

    [[nodiscard]] ketupaview::ViewerPreferences preferences() const;

    // Sizes the dialog to show every page without scrolling when that fits
    // within 90 % of `availableArea` (a screen's free area), and to that limit
    // otherwise. The constructor applies it for the screen the dialog opens on.
    void fitToAvailableArea(const QSize &availableArea);

public slots:
    void reject() override;

private:
    void createMediaControlsPage(const ketupaview::ViewerPreferences &preferences);
    void createSlideshowPage(const ketupaview::ViewerPreferences &preferences);
    void createKeyboardPage();
    void createMousePage();
    void createImageProcessingPage(const ketupaview::ViewerPreferences &preferences);
    void createVideoPage(const ketupaview::ViewerPreferences &preferences);
    void createThumbnailsPage(const ketupaview::ViewerPreferences &preferences,
                              ketupaview::ui::ThumbnailCacheAccess cache);
    void createOsIntegrationPage(const ketupaview::ViewerPreferences &preferences);
    void createDiagnosticsPage(const ketupaview::ViewerPreferences &preferences,
                               const QString &logFilePath);
    void restoreDefaults();
    void acceptIfValid();

    ketupaview::ViewerPreferences result_;
    PreferencesPageNavigator *pages_ = nullptr;
    QDialogButtonBox *buttons_ = nullptr;
    GeneralPreferencesPage *generalPage_ = nullptr;
    ViewPreferencesPage *viewPage_ = nullptr;
    SlideshowPreferencesPage *slideshowPage_ = nullptr;
    OsIntegrationPage *osIntegrationPage_ = nullptr;
    KeyboardBindingsPage *keyboardPage_ = nullptr;
    MouseBindingsPage *mousePage_ = nullptr;
    ImageProcessingPage *imageProcessingPage_ = nullptr;
    VideoPreferencesPage *videoPage_ = nullptr;
    ThumbnailsPreferencesPage *thumbnailsPage_ = nullptr;
    DiagnosticsPreferencesPage *diagnosticsPage_ = nullptr;
    MediaControlsPreferencesPage *mediaControlsPage_ = nullptr;
};
