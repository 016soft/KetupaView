#include "thumbnail_overview.h"

#include "thumbnail_generator.h"
#include "thumbnail_list_model.h"
#include "thumbnail_overview_window.h"
#include "navigation/image_navigation_controller.h"
#include "performance/navigation_trace_session.h"

#include <QAction>
#include <QDir>
#include <QFileInfo>
#include <QWidget>

#include <utility>

namespace ketupaview::ui {

ThumbnailOverview::ThumbnailOverview(QWidget *mainWindow, ImageNavigationController &navigation)
    : QObject(mainWindow)
    , mainWindow_(mainWindow)
    , navigation_(navigation)
    , generator_(new ThumbnailGenerator(this))
    , model_(new ThumbnailListModel(this))
{
    connect(generator_, &ThumbnailGenerator::thumbnailReady, model_,
            &ThumbnailListModel::thumbnailReady);
}

ThumbnailOverview::~ThumbnailOverview() = default;

void ThumbnailOverview::setCacheLocation(const QString &settingsFilePath, QByteArray key)
{
    cache_.setDirectory(
        QDir(QFileInfo(settingsFilePath).absolutePath()).filePath(QStringLiteral("thumbnails")));
    cache_.setKey(std::move(key));
    applyCacheSettings();
}

void ThumbnailOverview::applyPreferences(const ketupaview::ViewerPreferences &preferences,
                                         std::int64_t maxArchiveImageBytes,
                                         PageFormats formats)
{
    mode_ = preferences.thumbnailCache;
    cacheLimitMiB_ = preferences.thumbnailCacheLimitMiB;
    maxArchiveImageBytes_ = maxArchiveImageBytes;
    const bool formatsChanged = !formats.sameSuffixes(formats_);
    formats_ = std::move(formats);
    applyCacheSettings();
    if (!startupChecked_ && !cache_.directory().isEmpty()) {
        startupChecked_ = true;
        if (mode_ == ketupaview::ThumbnailCacheMode::ClearOnClose) {
            // Thumbnails a session that ended without closing normally left.
            generator_->clear([](int) {});
        }
    }
    if (formatsChanged && model_->pages()) {
        // Videos became pages or stopped being pages: the main window lists
        // the collection again and update() follows; drop the stale rows.
        model_->setPages({}, formats_, generator_->setPages({}, formats_));
    }
}

void ThumbnailOverview::applyCacheSettings()
{
    generator_->setSettings(cache_, static_cast<qint64>(cacheLimitMiB_) * 1024 * 1024,
                            maxArchiveImageBytes_);
}

void ThumbnailOverview::show()
{
    // Nothing to show before a page is open.
    if (navigation_.sequence().count() == 0 || !navigation_.sequence().hasCurrent()) {
        return;
    }
    if (!window_) {
        window_ = new ThumbnailOverviewWindow(model_, mainWindow_);
        connect(window_, &ThumbnailOverviewWindow::wantedRowsChanged, this,
                [this](const QList<int> &rows) { generator_->request(model_->expect(rows)); });
        connect(window_, &ThumbnailOverviewWindow::pageChosen, this, [this](int row) {
            if (row >= 0) {
                (void)navigation_.navigateToIndex(
                    static_cast<std::size_t>(row),
                    NavigationTraceSession::beginCommand(QStringLiteral("thumbnail_page"),
                                                         QStringLiteral("thumbnails")));
            }
        });
        connect(window_, &ThumbnailOverviewWindow::closed, this, [this] {
            // Nothing is made for a closed window; the disk cache keeps what
            // was made, so opening it again is fast.
            model_->setPages({}, formats_, generator_->setPages({}, formats_));
        });
    }
    // T (or whatever opens the overview) closes it again.
    if (const auto *action = mainWindow_ ? mainWindow_->findChild<QAction *>(
                                               QStringLiteral("showThumbnailsAction"))
                                         : nullptr) {
        window_->setCloseShortcuts(action->shortcuts());
    }
    loadPages();
    window_->show();
    window_->raise();
    window_->activateWindow();
}

void ThumbnailOverview::update()
{
    if (window_ && window_->isVisible()) {
        loadPages();
    }
}

void ThumbnailOverview::loadPages()
{
    const ImageSequence &sequence = navigation_.sequence();
    if (model_->pages() != sequence.pages()) {
        model_->setPages(sequence.pages(), formats_,
                         generator_->setPages(sequence.pages(), formats_));
        window_->setCollectionName(
            QFileInfo(navigation_.currentCollectionLocation()).fileName());
    }
    window_->setCurrentPage(sequence.hasCurrent() ? static_cast<int>(sequence.currentIndex())
                                                  : -1);
}

ThumbnailCacheAccess ThumbnailOverview::cacheAccess()
{
    ThumbnailCacheAccess access;
    access.directory = cache_.directory();
    QPointer<ThumbnailGenerator> generator(generator_);
    access.usage = [generator](std::function<void(qint64, int)> done) {
        if (generator) {
            generator->usage([done = std::move(done)](ThumbnailDiskCache::Usage usage) {
                done(usage.bytes, usage.files);
            });
        }
    };
    access.clear = [generator](std::function<void(int)> done) {
        if (generator) {
            generator->clear(std::move(done));
        }
    };
    return access;
}

bool ThumbnailOverview::shutdown(int timeoutMilliseconds)
{
    const bool stopped = generator_->shutdown(timeoutMilliseconds);
    if (mode_ == ketupaview::ThumbnailCacheMode::ClearOnClose) {
        generator_->clearNow();
    }
    return stopped;
}

} // namespace ketupaview::ui
