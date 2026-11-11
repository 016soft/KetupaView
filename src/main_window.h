#pragma once

#include <ketupaview/core/image_sequence.h>
#include <ketupaview/core/viewer_command.h>
#include <ketupaview/core/viewer_preferences.h>

#include "window/viewer_settings_store.h"

#include <QByteArray>
#include <QImage>
#include <QMainWindow>
#include <QPoint>
#include <QPointF>
#include <QString>
#include <QStringList>
#include <QSet>

#include <cstddef>
#include <memory>
#include <optional>

class ImageCanvas;
class WindowStatusDisplay;
class WindowChrome;
class MediaControlPanel;
class ThemeStore;
class ToastNotification;
class LoadingIndicator;
class ViewerActions;
namespace ketupaview::i18n {
class ApplicationLanguageManager;
}
#if defined(Q_OS_WIN)
class WindowsSnapController;
#endif
namespace ketupaview::ui {
class SlideshowController;
class ImageDropController;
class ImageLoadingController;
class ImageNavigationController;
class VideoPlaybackController;
struct OpenTarget;
}
class QCloseEvent;
class QTemporaryFile;
class QLabel;
class QResizeEvent;
class QShowEvent;
class QSettings;
class QWidget;

// Not final only so that MainWindowSmokeTests (tests/smoke) can add the
// smoke-test scenarios; it adds no state and overrides nothing.
class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr, QString settingsFilePath = {},
                        ketupaview::i18n::ApplicationLanguageManager *languageManager = nullptr);

    void openImage(const QString &path, quint64 operationId = 0,
                   const QString &input = QStringLiteral("programmatic"),
                   std::optional<std::size_t> archiveIndex = std::nullopt,
                   const QString &archiveEntryPath = {});
    // Stops background loading after the event loop ended. False when a task
    // is still blocked after the timeout; main() then exits without running
    // the destructors that would wait for it (see main.cpp).
    [[nodiscard]] bool shutdownBackgroundWork(int timeoutMilliseconds);
    // The packaged application's self-test (--startup-smoke-test): opens the
    // source and checks that it is displayed (or, with expectEmpty, that the
    // folder has no images). Used by CI on finished packages.
    [[nodiscard]] bool startupSmokeTest(
        const QString &path, bool expectEmpty,
        std::optional<std::size_t> archiveIndex = std::nullopt,
        const QString &archiveEntryPath = {});

protected:
    void closeEvent(QCloseEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void changeEvent(QEvent *event) override;
    bool event(QEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    static constexpr int PositionFlushTimeoutMilliseconds = 2000;
    friend class NavigationPerformanceBenchmark;
    friend class MainWindowSmokeTests;

    void navigate(bool forward, quint64 operationId = 0);
    void deleteCurrentFile(quint64 operationId = 0);
    void openAsNewInstance();
    void closeCurrentSource();
    void clearCurrentImage();
    void navigateCollection(bool forward, quint64 operationId = 0,
                            const QString &input = QStringLiteral("unknown"));
    void navigateToBoundary(bool lastImage, quint64 operationId = 0,
                            const QString &input = QStringLiteral("unknown"));
    void navigateSlideshowToIndex(std::size_t index);
    void dispatchCommand(ketupaview::ViewerCommand command,
                         std::optional<QPointF> pointerPosition = std::nullopt,
                         const QString &input = QStringLiteral("unknown"));
    void applyPreferences();
    void applyMediaControlPreferences();
    // Restyles the overlays (controls, notifications, EXIF box, counter).
    void applyTheme();
    void updateMediaControlInsets();
    void savePreferences();
    void updateCompactImageCounter();
    void positionCompactImageCounter();
    void updateExifInformationOverlay();
    // The second half of openImage, once a worker has found out what the path is.
    void openResolvedTarget(const ketupaview::ui::OpenTarget &target,
                            quint64 selectionGeneration, quint64 operationId,
                            std::optional<std::size_t> archiveIndex,
                            const QString &archiveEntryPath);
    void requestImage(const ketupaview::ImageReference &source, bool resetSequence,
                      quint64 operationId = 0);
    // `mediaData`: the bytes an archive member animation or video plays from.
    void displayImage(const ketupaview::ImageReference &source, QImage image,
                      QByteArray mediaData, bool animated, bool resetSequence,
                      QString imageFormat = {},
                      quint64 operationId = 0, bool video = false,
                      std::shared_ptr<QTemporaryFile> videoFile = {});
    void prefetchNeighbors();
    [[nodiscard]] bool waitForPendingLoads(int timeoutMilliseconds);
    void updateWindowTitle();
    void updateStatus();
    void updateTraceRunContext();
    void updateCanvasToolTip();
    void updateImageErrorMessage();
    void updateLoadingIndicator();
    // Shows "Loading video…" until the first frame, an error, or another page.
    void setVideoStarting(bool starting);
    [[nodiscard]] QStringList supportedNameFilters() const;

    ImageCanvas *canvas_ = nullptr;
    WindowStatusDisplay *statusDisplay_ = nullptr;
    WindowChrome *windowChrome_ = nullptr;
    MediaControlPanel *mediaControlPanel_ = nullptr;
    ToastNotification *toastNotification_ = nullptr;
    LoadingIndicator *loadingIndicator_ = nullptr;
    // Name of the newest requested image, shown under the loading indicator.
    QString loadingImageName_;
    // A video page is shown and waits for its first frame (loading indicator).
    bool videoStarting_ = false;
    QString startingVideoName_;
    ViewerActions *viewerActions_ = nullptr;
    ketupaview::ui::ImageLoadingController *imageLoadingController_ = nullptr;
    ketupaview::ui::ImageDropController *imageDropController_ = nullptr;
    ketupaview::ui::ImageNavigationController *navigationController_ = nullptr;
    ketupaview::ui::SlideshowController *slideshowController_ = nullptr;
    ketupaview::ui::VideoPlaybackController *videoPlayback_ = nullptr;
    ThemeStore *themes_ = nullptr;
#if defined(Q_OS_WIN)
    WindowsSnapController *windowsSnapController_ = nullptr;
#endif
    QLabel *compactImageCounter_ = nullptr;
    ketupaview::ViewerPreferences preferences_;
    QString currentPath_;
    QString currentEntryPath_;
    QString currentImageFormat_;
    QString lastDirectory_;
    ketupaview::ui::ViewerSettingsStore settingsStore_;
    ketupaview::i18n::ApplicationLanguageManager *languageManager_ = nullptr;
    QString currentImageError_;
    QSet<QString> attemptedArchivePasswordPaths_;
    bool currentImageErrorIsSizeLimit_ = false;
    std::optional<quint64> collectionNavigationNotificationOperation_;
    quint64 sourceSelectionGeneration_ = 0;
};
