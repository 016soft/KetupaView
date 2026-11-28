#pragma once

#include "thumbnail_cache_access.h"
#include "thumbnail_disk_cache.h"
#include "image/page_formats.h"

#include <ketupaview/core/image_sequence.h>
#include <ketupaview/core/viewer_preferences.h>

#include <QByteArray>
#include <QObject>
#include <QPointer>
#include <QString>

#include <cstddef>
#include <cstdint>
#include <functional>

class QWidget;

namespace ketupaview::ui {

class ImageNavigationController;
class ThumbnailGenerator;
class ThumbnailListModel;
class ThumbnailOverviewWindow;

// The thumbnail overview of the main window: opens its window for the
// current folder or archive (only that one, never its neighbours), follows
// the page shown in the main window, and owns the thumbnail generator and
// its disk cache, which is cleared on shutdown when the preferences say so.
class ThumbnailOverview final : public QObject {
public:
    // A click on a thumbnail shows that page through `navigation`.
    ThumbnailOverview(QWidget *mainWindow, ImageNavigationController &navigation);
    ~ThumbnailOverview() override;

    // The cache directory beside the settings file, and the per-installation
    // key its file names derive from (see ThumbnailDiskCache).
    void setCacheLocation(const QString &settingsFilePath, QByteArray key);
    void applyPreferences(const ketupaview::ViewerPreferences &preferences,
                          std::int64_t maxArchiveImageBytes, PageFormats formats);
    // Opens the overview; does nothing while no page is open.
    void show();
    // The main window's page or collection may have changed; no-op while
    // the overview is closed.
    void update();
    [[nodiscard]] ThumbnailCacheAccess cacheAccess();
    // Stops the generator, then clears the cache when it is not kept.
    [[nodiscard]] bool shutdown(int timeoutMilliseconds);

private:
    void applyCacheSettings();
    void loadPages();

    QPointer<QWidget> mainWindow_;
    ImageNavigationController &navigation_;
    ThumbnailGenerator *generator_ = nullptr;
    ThumbnailListModel *model_ = nullptr;
    QPointer<ThumbnailOverviewWindow> window_;
    ThumbnailDiskCache cache_;
    PageFormats formats_;
    ketupaview::ThumbnailCacheMode mode_ = ketupaview::ThumbnailCacheMode::KeepUntilLimit;
    int cacheLimitMiB_ = ketupaview::DefaultThumbnailCacheLimitMiB;
    std::int64_t maxArchiveImageBytes_ = 0;
    // Leftovers of a session that crashed are cleared once, at start-up.
    bool startupChecked_ = false;
};

} // namespace ketupaview::ui
