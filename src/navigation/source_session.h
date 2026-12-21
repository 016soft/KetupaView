#pragma once

#include "core/image_sequence.h"
#include "core/viewer_preferences.h"

#include "image/loading_activity.h"

#include <QByteArray>
#include <QImage>
#include <QObject>
#include <QSet>
#include <QSize>
#include <QString>

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>

class ImageCanvas;
class MainWindowSmokeTests;
class QTemporaryFile;

namespace ketupaview::ui {

class ImageLoadingController;
class PageStepScheduler;
class ImageNavigationController;
class SlideshowController;
class VideoPlaybackController;
struct OpenTarget;

// What MainWindow does for the source session: the widgets and dialogs.
struct SourceSessionCallbacks final {
    std::function<void(const QString &, int)> showStatus;
    std::function<void(const QString &)> showToast;
    // The current source or page changed: window title, status, counter, EXIF.
    std::function<void()> sourceChanged;
    // The image error (currentImageError) changed: the canvas warning.
    std::function<void()> imageErrorChanged;
    // A page failed to load: the page counter and media controls.
    std::function<void()> pageStateChanged;
    // The loading indicator's inputs changed.
    std::function<void()> loadingChanged;
    // Runs before each image request (the Windows snap style).
    std::function<void()> beforeImageRequest;
    std::function<bool(const QString &archivePath, bool retry)> promptForArchivePassword;
    std::function<bool(const QString &path, bool wholeArchive)> confirmDeletion;
    std::function<void(const QString &path, const QString &error)> deletionFailed;
};

// The open -> load -> display flow of the main window: which source is
// open, opening a path (resolved on a worker, see OpenTarget), requesting and
// displaying pages, the archive password retry and the failure policy,
// deleting the current file, and closing the source. MainWindow owns the
// widgets and dialogs and reaches them through SourceSessionCallbacks;
// sourceSelectionGeneration discards results of an open that a newer one
// replaced.
class SourceSession final : public QObject {
public:
    SourceSession(ImageLoadingController &loader, ImageNavigationController &navigation,
                  ImageCanvas &canvas, VideoPlaybackController &video,
                  SlideshowController &slideshow, const ketupaview::ViewerPreferences &preferences,
                  SourceSessionCallbacks callbacks, QObject *parent = nullptr);

    void openImage(const QString &path, quint64 operationId, const QString &input,
                   std::optional<std::size_t> archiveIndex, const QString &archiveEntryPath);
    // A page step (resetSequence false) may wait while pages are turned
    // quickly; see PageStepScheduler.
    void requestImage(const ImageReference &source, bool resetSequence, quint64 operationId);
    void deleteCurrentFile(quint64 operationId);
    void closeCurrentSource();
    void clearCurrentImage();
    void prefetchNeighbors();
    // Decodes the page on screen again with `requiredSize` device pixels (an
    // empty size: the full image) and shows it; see ImageCanvas.
    void requestSharperImage(QSize requiredSize);
    // Shows a toast naming the collection when this operation opens one.
    void notifyWhenCollectionOpens(quint64 operationId);
    // Shows "Loading video…" until the first frame, an error, or another page.
    void setVideoStarting(bool starting);

    [[nodiscard]] const QString &currentPath() const noexcept { return currentPath_; }
    [[nodiscard]] const QString &currentEntryPath() const noexcept { return currentEntryPath_; }
    [[nodiscard]] const QString &currentImageFormat() const noexcept
    {
        return currentImageFormat_;
    }
    [[nodiscard]] const QString &currentImageError() const noexcept
    {
        return currentImageError_;
    }
    [[nodiscard]] bool currentImageErrorIsSizeLimit() const noexcept
    {
        return currentImageErrorIsSizeLimit_;
    }
    [[nodiscard]] const QString &lastDirectory() const noexcept { return lastDirectory_; }
    void setLastDirectory(QString directory) { lastDirectory_ = std::move(directory); }
    // What the loading indicator shows: the foreground wait and the name of
    // the image or video it waits for.
    struct Loading final {
        LoadingActivityKind kind = LoadingActivityKind::None;
        QString detail;
    };
    [[nodiscard]] Loading loading() const;
    // After a language change: the placeholder and status message of an empty
    // view, or the open error, in the new language.
    void retranslate();

private:
    // A smoke scenario sets the current path without loading a page.
    friend class ::MainWindowSmokeTests;

    void openResolvedTarget(const OpenTarget &target, quint64 selectionGeneration,
                            quint64 operationId, std::optional<std::size_t> archiveIndex,
                            const QString &archiveEntryPath);
    // `fullSize`: the full image's size when `image` was reduced for display.
    void displayImage(const ImageReference &source, QImage image, QByteArray mediaData,
                      bool animated, bool resetSequence, QString imageFormat,
                      quint64 operationId, bool video,
                      std::shared_ptr<QTemporaryFile> videoFile, QSize fullSize);
    void startImageRequest(const ImageReference &source, bool resetSequence,
                           quint64 operationId);
    // Tells the loader the view size later decodes may reduce to.
    void updateDisplayDecodeTarget();
    // Drops the cached images but the page on screen (see
    // MinimizedMemoryRelease).
    void releaseCachedImages();
    void showStatus(const QString &message, int timeoutMilliseconds = 0) const;

    ImageLoadingController &loader_;
    ImageNavigationController &navigation_;
    ImageCanvas &canvas_;
    VideoPlaybackController &video_;
    SlideshowController &slideshow_;
    const ketupaview::ViewerPreferences &preferences_;
    SourceSessionCallbacks callbacks_;
    PageStepScheduler *pageSteps_ = nullptr;

    // The page on screen, for sharper decodes of it.
    std::optional<ImageReference> currentSource_;
    QString currentPath_;
    QString currentEntryPath_;
    QString currentImageFormat_;
    QString lastDirectory_;
    QString currentImageError_;
    bool currentImageErrorIsSizeLimit_ = false;
    QSet<QString> attemptedArchivePasswordPaths_;
    std::optional<quint64> collectionNavigationNotificationOperation_;
    quint64 sourceSelectionGeneration_ = 0;
    // Name of the newest requested image, shown under the loading indicator.
    QString loadingImageName_;
    // A video page is shown and waits for its first frame (loading indicator).
    bool videoStarting_ = false;
    QString startingVideoName_;
};

} // namespace ketupaview::ui
