#include "main_window.h"

#include "image/image_canvas.h"
#include "i18n/application_language_manager.h"
#include "image/image_decoder.h"
#include "image/image_drop_controller.h"
#include "image/image_loading_controller.h"
#include "performance/navigation_performance.h"
#include "performance/navigation_trace_session.h"
#include "image/image_source_catalog.h"
#include "navigation/image_navigation_controller.h"
#include "navigation/slideshow_controller.h"
#include "preferences/preferences_dialog.h"
#include "ui/application_theme.h"
#include "window/viewer_actions.h"
#include "window/archive_password_dialog.h"
#include "window/media_control_panel.h"
#include "window/toast_notification.h"
#include "window/window_chrome.h"
#include "window/window_status_display.h"
#if defined(Q_OS_WIN)
#include "window/windows_snap_controller.h"
#endif

#include <ketupaview/archive/archive_backend.h>
#include <ketupaview/archive/archive_password_session.h>
#include <ketupaview/archive/archive_format.h>

#include <QApplication>
#include <QAbstractButton>
#include <QColor>
#include <QCloseEvent>
#include <QContextMenuEvent>
#include <QCursor>
#include <QDir>
#include <QFileDialog>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QImage>
#include <QMouseEvent>
#include <QMessageBox>
#include <QPointer>
#include <QProcess>
#include <QResizeEvent>
#include <QSettings>
#include <QShowEvent>
#include <QStatusBar>
#include <QStyleHints>
#include <QWidget>

#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

using ketupaview::ui::folderImages;
using ketupaview::ui::imageFormatFromSource;
using ketupaview::ui::imageFormatName;
using ketupaview::ui::imageSourceDisplayName;
using ketupaview::ui::isAniSource;
using ketupaview::ui::isWebPSource;
using ketupaview::ui::supportedImageExtensions;
using ketupaview::ui::toUtf8Path;
using ketupaview::ui::fromUtf8Path;

namespace {

std::unique_ptr<QSettings> makeSettings(const QString &filePath)
{
    if (!filePath.isEmpty()) {
        return std::make_unique<QSettings>(filePath, QSettings::IniFormat);
    }
    return std::make_unique<QSettings>(QSettings::IniFormat, QSettings::UserScope,
                                       QStringLiteral("KetupaView"), QStringLiteral("KetupaView"));
}

QString imageDisplayCacheIdentity(const ketupaview::ImageReference &source,
                                  bool autoOrientation, int archiveLimitMiB)
{
    const std::string sourceKey = source.cacheKey();
    QString key = QString::fromUtf8(sourceKey.data(),
                                    static_cast<qsizetype>(sourceKey.size()));
    key.append(QChar(0));
    key.append(QString::number(source.sourceSizeBytes));
    key.append(QChar(0));
    key.append(QString::number(source.sourceModifiedTimeMs));
    key.append(QChar(0));
    key.append(autoOrientation ? QLatin1Char('1') : QLatin1Char('0'));
    key.append(QChar(0));
    key.append(QString::number(archiveLimitMiB));
    return key;
}

qint64 collectionFormatCode(const QString &path, bool directory)
{
    if (directory) {
        return 0;
    }
    const QString suffix = QFileInfo(path).suffix().toLower();
    const auto archiveFormat = ketupaview::archive::archiveFormatForPath(path);
    if (ketupaview::archive::isArchiveFormat(archiveFormat)) {
        return ketupaview::archive::collectionFormatTraceCode(archiveFormat);
    }
    if (supportedImageExtensions().contains(suffix)) return 4;
    return 5;
}

} // namespace

MainWindow::MainWindow(QWidget *parent, QString settingsFilePath,
                       ketupaview::i18n::ApplicationLanguageManager *languageManager)
    : QMainWindow(parent)
    , canvas_(new ImageCanvas(this))
    , settingsFilePath_(std::move(settingsFilePath))
    , languageManager_(languageManager)
{
    // Keep the native window handle stable while auto-hide chrome changes.
    setWindowFlag(Qt::FramelessWindowHint, true);
    setWindowTitle(tr("KetupaView"));
    setWindowIcon(QIcon(QStringLiteral(":/icons/ketupaview.png")));
    resize(1000, 700);
    setMouseTracking(true);
    canvas_->setMouseTracking(true);
    canvas_->installEventFilter(this);
    windowChrome_ = new WindowChrome(this, canvas_, statusBar(),
                                     [this] { updateCompactImageCounter(); });
    toastNotification_ = new ToastNotification(canvas_);
#if defined(Q_OS_WIN)
    windowsSnapController_ = new WindowsSnapController(this, this);
#endif
    imageDropController_ = new ketupaview::ui::ImageDropController(
        this, canvas_, windowChrome_->centralContainer(),
        [this](const QString &path) { openImage(path, 0, QStringLiteral("mouse")); }, this);
    imageLoadingController_ = new ketupaview::ui::ImageLoadingController(this);
    navigationController_ = new ketupaview::ui::ImageNavigationController(
        imageLoadingController_,
        [this](const ketupaview::ImageReference &source, bool resetSequence,
               ketupaview::ui::NavigationOperationId operationId) {
            requestImage(source, resetSequence, operationId);
        },
        [this](const QString &message, int timeout) { statusBar()->showMessage(message, timeout); },
        this);
    navigationController_->setBoundaryReachedCallback([this](bool lastImage) {
        toastNotification_->showToast(lastImage ? tr("Last image") : tr("First image"));
    });
    statusDisplay_ = new WindowStatusDisplay(this, canvas_, windowChrome_->menuBar());
    compactImageCounter_ = statusDisplay_->compactCounter();
    MediaControlPanel::Callbacks mediaCallbacks;
    mediaCallbacks.openImage = [this] {
        dispatchCommand(ketupaview::ViewerCommand::OpenImage, std::nullopt,
                        QStringLiteral("media_controls"));
    };
    mediaCallbacks.openFolder = [this] {
        dispatchCommand(ketupaview::ViewerCommand::OpenFolder, std::nullopt,
                        QStringLiteral("media_controls"));
    };
    mediaCallbacks.navigatePage = [this](bool forward) {
        dispatchCommand(forward ? ketupaview::ViewerCommand::NextPage
                                : ketupaview::ViewerCommand::PreviousPage,
                        std::nullopt, QStringLiteral("media_controls"));
    };
    mediaCallbacks.rotate = [this](bool clockwise) {
        dispatchCommand(clockwise ? ketupaview::ViewerCommand::RotateClockwise
                                  : ketupaview::ViewerCommand::RotateCounterClockwise,
                        std::nullopt, QStringLiteral("media_controls"));
    };
    mediaCallbacks.zoom = [this](bool zoomIn) {
        dispatchCommand(zoomIn ? ketupaview::ViewerCommand::ZoomIn
                               : ketupaview::ViewerCommand::ZoomOut,
                        std::nullopt, QStringLiteral("media_controls"));
    };
    mediaCallbacks.seek = [this](std::size_t index) {
        const quint64 operationId = ketupaview::ui::NavigationTraceSession::beginCommand(
            QStringLiteral("seek_page"), QStringLiteral("media_controls"));
        (void)navigationController_->navigateToIndex(index, operationId);
    };
    mediaControlPanel_ = new MediaControlPanel(canvas_, std::move(mediaCallbacks));
    navigationController_->setSequenceChangedCallback([this] { updateStatus(); });
    statusBar()->setSizeGripEnabled(false);
    statusBar()->setMouseTracking(true);
    for (QWidget *child : statusBar()->findChildren<QWidget *>()) {
        child->setMouseTracking(true);
    }
    qApp->installEventFilter(this);
    const auto settings = makeSettings(settingsFilePath_);
    const QByteArray geometry = settings->value(QStringLiteral("window/geometry")).toByteArray();
    if (!geometry.isEmpty()) {
        restoreGeometry(geometry);
    }
    navigationController_->setPositionStoreDirectory(
        QDir(QFileInfo(settings->fileName()).absolutePath())
            .filePath(QStringLiteral("collection-positions")));
    const QString oldRememberedPagesKey = QStringLiteral("files/rememberedPages");
    if (settings->contains(oldRememberedPagesKey)) {
        settings->remove(oldRememberedPagesKey);
        settings->sync();
    }
    preferences_ = ketupaview::ViewerPreferences::load(*settings);
    lastDirectory_ = preferences_.rememberLastDirectory
                         ? settings->value(QStringLiteral("files/lastDirectory"), QDir::homePath())
                               .toString()
                         : QDir::homePath();
    if (!QDir(lastDirectory_).exists()) {
        lastDirectory_ = QDir::homePath();
    }
    ViewerActions::Callbacks actionCallbacks;
    actionCallbacks.dispatchCommand =
        [this](ketupaview::ViewerCommand command, const QString &input) {
            dispatchCommand(command, std::nullopt, input);
        };
    actionCallbacks.alwaysShowMenuBarChanged = [this](bool alwaysShow) {
        preferences_.alwaysShowMenuBar = alwaysShow;
        const auto currentSettings = makeSettings(settingsFilePath_);
        preferences_.save(*currentSettings);
        currentSettings->sync();
        windowChrome_->applyPreferences(preferences_);
    };
    actionCallbacks.showExifInformationChanged = [this](bool enabled) {
        preferences_.showExifInformation = enabled;
        const auto currentSettings = makeSettings(settingsFilePath_);
        preferences_.save(*currentSettings);
        currentSettings->sync();
        updateExifInformationOverlay();
    };
    actionCallbacks.navigateToBoundary = [this](bool lastImage) {
        navigateToBoundary(lastImage, 0, QStringLiteral("context_menu"));
    };
    actionCallbacks.navigateCollection = [this](bool forward) {
        navigateCollection(forward, 0, QStringLiteral("context_menu"));
    };
    actionCallbacks.slideshowIntervalSelected = [this](int seconds) {
        if (seconds == 0) {
            slideshowController_->stop();
            return;
        }
        if (!slideshowController_->start(seconds)) {
            viewerActions_->setSlideshowInterval(0);
            statusBar()->showMessage(tr("Open an image to start a slideshow."), 4000);
        }
    };
    actionCallbacks.slideshowRepeatChanged = [this](bool repeat) {
        preferences_.slideshowRepeat = repeat;
        slideshowController_->setRepeat(repeat);
        savePreferences();
    };
    actionCallbacks.slideshowRandomChanged = [this](bool random) {
        preferences_.slideshowRandom = random;
        slideshowController_->setRandom(random);
        savePreferences();
    };
    viewerActions_ = new ViewerActions(this, windowChrome_->menuBar(),
                                       std::move(actionCallbacks));
    viewerActions_->create(preferences_);
    ketupaview::ui::SlideshowController::Callbacks slideshowCallbacks;
    slideshowCallbacks.sequenceState = [this] {
        const ketupaview::ImageSequence &sequence = navigationController_->sequence();
        return ketupaview::ui::SlideshowController::SequenceState{
            sequence.hasCurrent(), sequence.count(), sequence.currentIndex()};
    };
    slideshowCallbacks.canAdvance = [this] {
        return !navigationController_->pageListingPending() &&
               !navigationController_->navigationBusy() &&
               !imageLoadingController_->currentImageRequestPending();
    };
    slideshowCallbacks.navigateToIndex =
        [this](std::size_t index) { navigateSlideshowToIndex(index); };
    slideshowCallbacks.finished = [this] {
        statusBar()->showMessage(tr("Slideshow finished."), 3000);
    };
    slideshowCallbacks.intervalChanged =
        [this](int seconds) { viewerActions_->setSlideshowInterval(seconds); };
    slideshowController_ = new ketupaview::ui::SlideshowController(
        std::move(slideshowCallbacks), this);
    slideshowController_->setRepeat(preferences_.slideshowRepeat);
    slideshowController_->setRandom(preferences_.slideshowRandom);
    windowChrome_->connectMenuAutoHideSignals();
    canvas_->setCommandDispatcher(
        [this](ketupaview::ViewerCommand command, std::optional<QPointF> position) {
            dispatchCommand(command, position, QStringLiteral("mouse"));
        });
    applyPreferences();
    updateTraceRunContext();
    statusBar()->showMessage(tr("Open an image to begin"));
}

void MainWindow::updateCompactImageCounter()
{
    statusDisplay_->updateCompactCounter(preferences_, navigationController_->sequence());
    const ketupaview::ImageSequence &sequence = navigationController_->sequence();
    mediaControlPanel_->updateSequenceState(sequence.count(), sequence.currentIndex(),
                                            sequence.hasCurrent() && canvas_->hasImage());
}

void MainWindow::updateExifInformationOverlay()
{
    statusDisplay_->updateImageInformation(
        preferences_, navigationController_->sequence(), currentPath_, currentEntryPath_,
        currentImageFormat_, windowChrome_->imageInformationTopInset());
}

void MainWindow::positionCompactImageCounter()
{
    statusDisplay_->positionCompactCounter(preferences_.compactCounterPosition);
}

void MainWindow::openImage(const QString &path, quint64 operationId, const QString &input,
                           std::optional<std::size_t> archiveIndex,
                           const QString &archiveEntryPath)
{
    collectionNavigationNotificationOperation_.reset();
    if (slideshowController_ != nullptr) {
        slideshowController_->stop();
    }
    if (operationId == 0) {
        operationId = ketupaview::ui::NavigationTraceSession::beginCommand(
            QStringLiteral("open_source"), input);
        if (operationId == 0) {
            operationId = ketupaview::ui::NavigationPerformance::beginOperation();
        }
    }
    const quint64 selectionGeneration = ++sourceSelectionGeneration_;
    ketupaview::ui::NavigationPerformance::instant(
        operationId, ketupaview::ui::NavigationPerfStage::SourceOpen);
    navigationController_->sourceSelectionStarted(operationId);
    const QString absolutePath = QFileInfo(path).absoluteFilePath();
    attemptedArchivePasswordPaths_.remove(absolutePath);
    const QFileInfo inputInfo(absolutePath);
    ketupaview::ui::NavigationPerformance::instant(
        operationId, ketupaview::ui::NavigationPerfStage::CollectionFormat,
        collectionFormatCode(absolutePath, inputInfo.isDir()));
    if (inputInfo.isDir()) {
        const QDir directory(absolutePath);
        if (!directory.isReadable()) {
            statusBar()->showMessage(tr("Cannot read folder: %1").arg(absolutePath), 8000);
            navigationController_->sourceSelectionFailed();
            return;
        }
        statusBar()->showMessage(tr("Finding images in %1…").arg(inputInfo.fileName()), 0);
        QPointer<MainWindow> guard(this);
        imageLoadingController_->requestFolderListing(
            absolutePath,
            [guard, absolutePath, selectionGeneration, operationId](
                ketupaview::ui::FolderListingResult listing) mutable {
                if (!guard || selectionGeneration != guard->sourceSelectionGeneration_) {
                    return;
                }
                if (listing.pages.empty()) {
                    guard->statusBar()->showMessage(
                        QCoreApplication::translate(
                            "MainWindow", "No supported images in folder: %1")
                            .arg(absolutePath),
                        8000);
                    guard->navigationController_->sourceSelectionFailed();
                    return;
                }
                const auto pages = guard->navigationController_->cacheFolderListing(
                    absolutePath, listing.revision, std::move(listing.pages));
                if (pages && !pages->empty()) {
                    const ketupaview::ImageReference preferred =
                        guard->navigationController_->preferredPage(
                            *pages, absolutePath,
                            guard->preferences_.rememberCollectionPosition);
                    guard->requestImage(preferred, true, operationId);
                } else {
                    guard->navigationController_->sourceSelectionFailed();
                }
            }, operationId);
        return;
    }

    if (ketupaview::archive::isArchiveFormat(
            ketupaview::archive::archiveFormatForPath(absolutePath))) {
        navigationController_->clearArchivePages(absolutePath);
        navigationController_->setRememberCollectionPosition(
            preferences_.rememberCollectionPosition);
        navigationController_->openArchive(absolutePath,
                                            preferences_.rememberCollectionPosition,
                                            operationId, archiveIndex, archiveEntryPath);
        return;
    }

    requestImage({toUtf8Path(absolutePath), {}}, true, operationId);
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    const auto settings = makeSettings(settingsFilePath_);
    settings->setValue(QStringLiteral("window/geometry"), saveGeometry());
    if (preferences_.rememberLastDirectory) {
        settings->setValue(QStringLiteral("files/lastDirectory"), lastDirectory_);
    } else {
        settings->remove(QStringLiteral("files/lastDirectory"));
    }
    preferences_.save(*settings);
    settings->sync();
    QMainWindow::closeEvent(event);
}

void MainWindow::showEvent(QShowEvent *event)
{
    QMainWindow::showEvent(event);
#if defined(Q_OS_WIN)
    windowsSnapController_->applyWindowStyle();
#endif
    windowChrome_->handleShow();
}

void MainWindow::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event);
    positionCompactImageCounter();
}

void MainWindow::changeEvent(QEvent *event)
{
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) {
        viewerActions_->retranslate();
        windowChrome_->retranslate();
        mediaControlPanel_->retranslate();
        toastNotification_->hide();
        updateCanvasToolTip();
        statusBar()->clearMessage();
        if (currentImageError_.isEmpty()) {
            if (!canvas_->hasImage()) {
                const bool loading = imageLoadingController_->currentImageRequestPending();
                canvas_->setPlaceholderMessage(loading ? tr("Loading…")
                                                       : tr("Open an image to begin"));
                statusBar()->showMessage(loading ? tr("Loading…")
                                                 : tr("Open an image to begin"));
            }
        } else {
            updateImageErrorMessage();
            statusBar()->showMessage(tr("Could not open image: %1").arg(currentImageError_));
        }
        updateWindowTitle();
        updateStatus();
    } else if (event->type() == QEvent::WindowStateChange) {
        windowChrome_->handleWindowStateChange();
    } else if (event->type() == QEvent::PaletteChange ||
               event->type() == QEvent::ApplicationPaletteChange ||
               event->type() == QEvent::StyleChange) {
        windowChrome_->handlePaletteChange();
    }
    if (event->type() == QEvent::ActivationChange ||
        event->type() == QEvent::WindowActivate ||
        event->type() == QEvent::WindowDeactivate) {
        windowChrome_->handleActivationChange();
    }
}

bool MainWindow::event(QEvent *event)
{
    const bool handled = QMainWindow::event(event);
    if (event->type() == QEvent::WindowActivate ||
        event->type() == QEvent::WindowDeactivate ||
        event->type() == QEvent::ActivationChange) {
        windowChrome_->handleWindowActivationEvent();
    }
    return handled;
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == canvas_ && event->type() == QEvent::Resize) {
        positionCompactImageCounter();
    }

    auto *widget = qobject_cast<QWidget *>(watched);
    if (mediaControlPanel_ != nullptr && widget != nullptr && widget->window() == this) {
        if (event->type() == QEvent::MouseMove) {
            const auto *mouseEvent = static_cast<QMouseEvent *>(event);
            mediaControlPanel_->updatePointerPosition(
                canvas_->mapFromGlobal(mouseEvent->globalPosition().toPoint()));
        } else if (event->type() == QEvent::Leave) {
            mediaControlPanel_->updatePointerPosition(
                canvas_->mapFromGlobal(QCursor::pos()));
        }
    }
    if (widget != nullptr && widget->window() == this &&
        event->type() == QEvent::ContextMenu) {
        auto *contextEvent = static_cast<QContextMenuEvent *>(event);
        const ViewerActions::ContextMenuState state{
            navigationController_->sequence().hasCurrent(),
            navigationController_->sequence().currentIndex(),
            navigationController_->sequence().count(),
            navigationController_->collectionCount(), currentPath_, canvas_->hasImage()};
        viewerActions_->showContextMenu(contextEvent->globalPos(), state, canvas_);
        contextEvent->accept();
        return true;
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::navigateToBoundary(bool lastImage, quint64 operationId,
                                    const QString &input)
{
    if (operationId == 0) {
        operationId = ketupaview::ui::NavigationTraceSession::beginCommand(
            lastImage ? QStringLiteral("last_page") : QStringLiteral("first_page"), input);
    }
    const bool hasNavigationTarget = navigationController_->sequence().hasCurrent() ||
                                     navigationController_->pageListingPending();
    const ketupaview::NavigationBoundary boundary = currentEntryPath_.isEmpty()
                                                       ? preferences_.folderPageBoundary
                                                       : preferences_.archivePageBoundary;
    navigationController_->navigateToBoundary(lastImage, operationId);
    if (hasNavigationTarget && !navigationController_->navigationBusy() &&
        boundary == ketupaview::NavigationBoundary::Stop) {
        toastNotification_->showToast(lastImage ? tr("Last image") : tr("First image"));
    }
}

void MainWindow::navigate(bool forward, quint64 operationId)
{
    const ketupaview::NavigationBoundary boundary = currentEntryPath_.isEmpty()
                                                       ? preferences_.folderPageBoundary
                                                       : preferences_.archivePageBoundary;
    navigationController_->navigatePage(forward, boundary, operationId);
}

void MainWindow::deleteCurrentFile(quint64 operationId)
{
    const auto completeOperation = [operationId](const QString &result) {
        ketupaview::ui::NavigationTraceSession::completeOperation(operationId, result);
    };
    if (!canvas_->hasImage() || currentPath_.isEmpty() ||
        navigationController_->navigationBusy()) {
        completeOperation(QStringLiteral("unavailable"));
        return;
    }

    const QString targetPath = QFileInfo(currentPath_).absoluteFilePath();
    const QFileInfo targetInfo(targetPath);
    if (!targetInfo.exists() || !targetInfo.isFile()) {
        statusBar()->showMessage(tr("The current file no longer exists: %1").arg(targetPath),
                                 5000);
        completeOperation(QStringLiteral("unavailable"));
        return;
    }

    const bool deletingArchive = !currentEntryPath_.isEmpty();
    const QString confirmationText = deletingArchive
        ? tr("The current image is inside an archive. Delete the entire archive file?\n\n%1")
              .arg(targetPath)
        : tr("Delete this image file?\n\n%1").arg(targetPath);
    QMessageBox confirmation(QMessageBox::Warning, tr("Confirm deletion"), confirmationText,
                             QMessageBox::Yes | QMessageBox::No, this);
    confirmation.setObjectName(QStringLiteral("deleteCurrentFileConfirmation"));
    confirmation.setDefaultButton(QMessageBox::No);
    confirmation.setEscapeButton(QMessageBox::No);
    if (QAbstractButton *noButton = confirmation.button(QMessageBox::No)) {
        noButton->setFocus(Qt::OtherFocusReason);
    }
    if (confirmation.exec() != QMessageBox::Yes) {
        completeOperation(QStringLiteral("cancelled"));
        return;
    }

    QString nextPath;
    if (deletingArchive) {
        auto nextCollection = navigationController_->adjacentCollectionLocation(true);
        if (!nextCollection) {
            nextCollection = navigationController_->adjacentCollectionLocation(false);
        }
        nextPath = nextCollection.value_or(QString());
    } else {
        ketupaview::ImageSequence neighbor = navigationController_->sequence();
        if (!neighbor.next() && !neighbor.previous()) {
            neighbor = {};
        }
        if (neighbor.hasCurrent()) {
            nextPath = fromUtf8Path(neighbor.currentPage().containerPath);
        }
    }

    // Animated formats may still hold the source open, preventing deletion on Windows.
    canvas_->stopAnimation();
    QFile file(targetPath);
    if (!file.remove()) {
        QMessageBox::warning(this, tr("Could not delete file"),
                             tr("Could not delete the file:\n\n%1\n\n%2")
                                 .arg(targetPath, file.errorString()));
        completeOperation(QStringLiteral("error"));
        return;
    }

    if (deletingArchive) {
        navigationController_->clearArchivePages(targetPath);
    }
    lastDirectory_ = targetInfo.absolutePath();
    clearCurrentImage();
    completeOperation(QStringLiteral("success"));
    if (!nextPath.isEmpty()) {
        openImage(nextPath, 0, QStringLiteral("delete_current_file"));
    } else {
        statusBar()->showMessage(tr("Deleted file: %1").arg(targetPath), 4000);
    }
}

void MainWindow::clearCurrentImage()
{
    ++sourceSelectionGeneration_;
    collectionNavigationNotificationOperation_.reset();
    currentPath_.clear();
    currentEntryPath_.clear();
    currentImageFormat_.clear();
    currentImageError_.clear();
    currentImageErrorIsSizeLimit_ = false;
    navigationController_->clearCurrentSource();
    canvas_->setImage({});
    canvas_->setWarningOverlayMessage({});
    canvas_->setPlaceholderMessage(tr("Open an image to begin"));
    updateWindowTitle();
    updateStatus();
}

void MainWindow::closeCurrentSource()
{
    if (slideshowController_ != nullptr) {
        slideshowController_->stop();
    }
    canvas_->stopAnimation();
    clearCurrentImage();
    statusBar()->showMessage(tr("Open an image to begin"));
}

void MainWindow::openAsNewInstance()
{
    if (!canvas_->hasImage() || currentPath_.isEmpty()) {
        return;
    }

    QStringList arguments;
    if (!currentEntryPath_.isEmpty()) {
        arguments << QStringLiteral("--archive-entry") << currentEntryPath_;
    }
    arguments << currentPath_;
    QString executablePath = QCoreApplication::applicationFilePath();
#if defined(Q_OS_LINUX)
    // Relaunch the AppImage entry point rather than bypassing its AppRun setup.
    const QString appImagePath = qEnvironmentVariable("APPIMAGE");
    if (!appImagePath.isEmpty()) {
        executablePath = QFileInfo(appImagePath).absoluteFilePath();
    }
#endif
    if (!QProcess::startDetached(executablePath, arguments)) {
        statusBar()->showMessage(tr("Could not open a new KetupaView instance."), 5000);
    }
}

void MainWindow::navigateCollection(bool forward, quint64 operationId, const QString &input)
{
    if (slideshowController_ != nullptr) {
        slideshowController_->stop();
    }
    if (operationId == 0) {
        operationId = ketupaview::ui::NavigationTraceSession::beginCommand(
            forward ? QStringLiteral("next_collection")
                    : QStringLiteral("previous_collection"), input);
    }
    if (operationId == 0) {
        operationId = ketupaview::ui::NavigationPerformance::beginOperation();
    }
    if (!navigationController_->navigationBusy()) {
        collectionNavigationNotificationOperation_ = operationId;
    }
    navigationController_->setRememberCollectionPosition(
        preferences_.rememberCollectionPosition);
    navigationController_->navigateCollection(
        forward, preferences_.rememberCollectionPosition, operationId);
}

void MainWindow::navigateSlideshowToIndex(std::size_t index)
{
    const quint64 operationId = ketupaview::ui::NavigationTraceSession::beginCommand(
        QStringLiteral("slideshow_next"), QStringLiteral("slideshow"));
    (void)navigationController_->navigateToIndex(index, operationId);
}

void MainWindow::dispatchCommand(ketupaview::ViewerCommand command,
                                 std::optional<QPointF> pointerPosition,
                                 const QString &input)
{
    const auto commandName = [command] {
        switch (command) {
        case ketupaview::ViewerCommand::OpenImage: return QStringLiteral("open_image");
        case ketupaview::ViewerCommand::OpenFolder: return QStringLiteral("open_folder");
        case ketupaview::ViewerCommand::OpenAsNewInstance:
            return QStringLiteral("open_as_new_instance");
        case ketupaview::ViewerCommand::CloseCurrentSource:
            return QStringLiteral("close_current_source");
        case ketupaview::ViewerCommand::DeleteCurrentFile:
            return QStringLiteral("delete_current_file");
        case ketupaview::ViewerCommand::PreviousPage: return QStringLiteral("previous_page");
        case ketupaview::ViewerCommand::NextPage: return QStringLiteral("next_page");
        case ketupaview::ViewerCommand::PreviousCollection: return QStringLiteral("previous_collection");
        case ketupaview::ViewerCommand::NextCollection: return QStringLiteral("next_collection");
        default: return QStringLiteral("viewer_action");
        }
    };
    const bool openDialog = command == ketupaview::ViewerCommand::OpenImage ||
                            command == ketupaview::ViewerCommand::OpenFolder;
    const bool deletingFile = command == ketupaview::ViewerCommand::DeleteCurrentFile;
    const bool navigation = command == ketupaview::ViewerCommand::PreviousPage ||
                            command == ketupaview::ViewerCommand::NextPage ||
                            command == ketupaview::ViewerCommand::PreviousCollection ||
                            command == ketupaview::ViewerCommand::NextCollection;
    const auto operationId = openDialog
                                 ? 0
                                 : ketupaview::ui::NavigationTraceSession::beginCommand(
                                       commandName(), input);
    switch (command) {
    case ketupaview::ViewerCommand::OpenImage: {
        const QString startDirectory = currentPath_.isEmpty()
                                           ? lastDirectory_
                                           : QFileInfo(currentPath_).absolutePath();
        const QStringList filters = supportedNameFilters();
        const QString filter = filters.isEmpty()
                                   ? tr("All files (*)")
                                   : filters.join(QStringLiteral(";;")) +
                                         QStringLiteral(";;") + tr("All files (*)");
        const QString path = QFileDialog::getOpenFileName(this, tr("Open image"), startDirectory,
                                                          filter);
        const auto openOperation = ketupaview::ui::NavigationTraceSession::beginCommand(
            commandName(), input);
        if (!path.isEmpty()) {
            openImage(path, openOperation, input);
        } else {
            ketupaview::ui::NavigationTraceSession::completeOperation(
                openOperation, QStringLiteral("cancelled"));
        }
        break;
    }
    case ketupaview::ViewerCommand::OpenFolder: {
        const QString startDirectory = currentPath_.isEmpty()
                                           ? lastDirectory_
                                           : QFileInfo(currentPath_).absolutePath();
        const QString path = QFileDialog::getExistingDirectory(
            this, tr("Open image folder"), startDirectory, QFileDialog::ShowDirsOnly);
        const auto openOperation = ketupaview::ui::NavigationTraceSession::beginCommand(
            commandName(), input);
        if (!path.isEmpty()) {
            openImage(path, openOperation, input);
        } else {
            ketupaview::ui::NavigationTraceSession::completeOperation(
                openOperation, QStringLiteral("cancelled"));
        }
        break;
    }
    case ketupaview::ViewerCommand::OpenAsNewInstance:
        openAsNewInstance();
        break;
    case ketupaview::ViewerCommand::CloseCurrentSource:
        closeCurrentSource();
        break;
    case ketupaview::ViewerCommand::OpenPreferences: {
        ketupaview::ViewerPreferences acceptedPreferences;
        bool accepted = false;
        {
            PreferencesDialog dialog(preferences_, this);
            if (dialog.exec() == QDialog::Accepted) {
                acceptedPreferences = dialog.preferences();
                accepted = true;
            }
        }
        if (accepted) {
            if (languageManager_ != nullptr) {
                const QString effectiveLanguage =
                    languageManager_->activate(acceptedPreferences.language);
                if (acceptedPreferences.language != QStringLiteral("system") &&
                    effectiveLanguage != acceptedPreferences.language) {
                    acceptedPreferences.language = effectiveLanguage;
                }
            }
            preferences_ = std::move(acceptedPreferences);
            savePreferences();
            applyPreferences();
            updateTraceRunContext();
        }
        break;
    }
    case ketupaview::ViewerCommand::DeleteCurrentFile:
        deleteCurrentFile(operationId);
        break;
    case ketupaview::ViewerCommand::PreviousPage: navigate(false, operationId); break;
    case ketupaview::ViewerCommand::NextPage: navigate(true, operationId); break;
    case ketupaview::ViewerCommand::PreviousCollection:
        navigateCollection(false, operationId, input);
        break;
    case ketupaview::ViewerCommand::NextCollection:
        navigateCollection(true, operationId, input);
        break;
    case ketupaview::ViewerCommand::FitToWindow: canvas_->fitToWindow(); updateStatus(); break;
    case ketupaview::ViewerCommand::FitToWidth: canvas_->fitToWidth(); updateStatus(); break;
    case ketupaview::ViewerCommand::ActualSize: canvas_->showActualSize(); updateStatus(); break;
    case ketupaview::ViewerCommand::ZoomIn:
        if (pointerPosition) {
            canvas_->zoomAt(*pointerPosition, 1.2);
        } else {
            canvas_->zoomIn();
        }
        updateStatus();
        break;
    case ketupaview::ViewerCommand::ZoomOut:
        if (pointerPosition) {
            canvas_->zoomAt(*pointerPosition, 1.0 / 1.2);
        } else {
            canvas_->zoomOut();
        }
        updateStatus();
        break;
    case ketupaview::ViewerCommand::RotateClockwise: canvas_->rotateBy(90); updateStatus(); break;
    case ketupaview::ViewerCommand::RotateCounterClockwise: canvas_->rotateBy(-90); updateStatus(); break;
    case ketupaview::ViewerCommand::FlipHorizontal: canvas_->flipHorizontal(); break;
    case ketupaview::ViewerCommand::FlipVertical: canvas_->flipVertical(); break;
    case ketupaview::ViewerCommand::ToggleFullscreen:
        isFullScreen() ? showNormal() : showFullScreen();
        windowChrome_->handleWindowStateChange();
        break;
    case ketupaview::ViewerCommand::ExitFullscreen:
        if (preferences_.escapeBehavior == ketupaview::EscapeBehavior::CloseWindow) {
            close();
        } else if (preferences_.escapeBehavior == ketupaview::EscapeBehavior::ExitFullscreen &&
            isFullScreen()) {
            showNormal();
            windowChrome_->handleWindowStateChange();
        }
        break;
    }
    if (!openDialog && !navigation && !deletingFile) {
        ketupaview::ui::NavigationTraceSession::completeOperation(
            operationId, QStringLiteral("success"));
    }
}

void MainWindow::applyPreferences()
{
    Qt::WindowFlags flags = windowFlags();
    flags.setFlag(Qt::WindowStaysOnTopHint, preferences_.alwaysOnTop);
    if (flags != windowFlags()) {
        setWindowFlags(flags);
        if (isVisible()) {
            isFullScreen() ? showFullScreen() : show();
        }
    }

    const ketupaview::ui::ThemeColors colors =
        ketupaview::ui::themeColors(preferences_.appearanceMode);
#if defined(Q_OS_WIN)
    QGuiApplication::styleHints()->setColorScheme(
        preferences_.appearanceMode == ketupaview::AppearanceMode::Light
            ? Qt::ColorScheme::Light
            : Qt::ColorScheme::Dark);
#endif
    qApp->setPalette(colors.applicationPalette());
    windowChrome_->applyPreferences(preferences_);
    canvas_->setAppearanceMode(preferences_.appearanceMode);
    const std::int64_t archiveImageLimitBytes =
        static_cast<std::int64_t>(preferences_.archiveImageEntryLimitMiB) * 1024LL * 1024LL;
    imageLoadingController_->setMaxArchiveImageEntryBytes(archiveImageLimitBytes);
    const ketupaview::ImageCacheBudgets cacheBudgets = preferences_.advancedCacheSizeControls
        ? ketupaview::imageCacheBudgetsForIndividualMiB(
              preferences_.decodedImageCacheMiB, preferences_.scaledImageCacheMiB,
              preferences_.collectionListingCacheMiB)
        : ketupaview::imageCacheBudgetsForMiB(preferences_.overallCacheBudgetMiB);
    imageLoadingController_->setCacheMaximumCostKiB(cacheBudgets.decodedImagesKiB);
    canvas_->setScaledImageCacheMaximumCostKiB(cacheBudgets.scaledImagesKiB);
    navigationController_->setListingCacheMaximumCostKiB(cacheBudgets.collectionListingsKiB);
    canvas_->setMouseActions(preferences_.mouseActions);
    canvas_->setMoveWindowByDraggingImage(preferences_.moveWindowByDraggingImage);
    canvas_->setEnableImagePanningAfterZoom(preferences_.enableImagePanningAfterZoom);
    canvas_->setScalingMode(preferences_.imageScalingMode);
    const QColor customCanvasColor(preferences_.backgroundColor);
    canvas_->setBackgroundColor(
        preferences_.useCustomCanvasBackgroundColor && customCanvasColor.isValid()
            ? customCanvasColor
            : colors.surface);
    updateCanvasToolTip();

    viewerActions_->applyPreferences(preferences_);
    if (slideshowController_ != nullptr) {
        slideshowController_->setRepeat(preferences_.slideshowRepeat);
        slideshowController_->setRandom(preferences_.slideshowRandom);
        viewerActions_->setSlideshowInterval(slideshowController_->intervalSeconds());
    }
    navigationController_->setCollectionBoundary(preferences_.collectionBoundary);
    navigationController_->setRememberCollectionPosition(
        preferences_.rememberCollectionPosition);
    mediaControlPanel_->setControlPreferences(
        preferences_.showNavigationControls,
        preferences_.navigationControlHideDelaySeconds,
        preferences_.mediaControlOpacityPercent);
    toastNotification_->setPreferences(preferences_.enableNotifications,
                                       preferences_.notificationOpacityPercent);
    updateWindowTitle();
    updateStatus();
}

void MainWindow::updateCanvasToolTip()
{
    canvas_->setToolTip(
        preferences_.showTooltips
            ? (preferences_.moveWindowByDraggingImage
                   ? (preferences_.enableImagePanningAfterZoom
                          ? tr("Use the mouse wheel to zoom; drag to move the window or pan the image after zooming")
                          : tr("Use the mouse wheel to zoom; drag to move the window"))
                   : tr("Use the mouse wheel to zoom; drag to pan"))
            : QString());
}

void MainWindow::updateImageErrorMessage()
{
    QString warning = tr("Could not open image: %1").arg(currentImageError_);
    if (currentImageErrorIsSizeLimit_) {
        warning += tr("\nIncrease the archive image limit in Preferences to open it.");
    }
    canvas_->setWarningOverlayMessage(std::move(warning));
}

void MainWindow::savePreferences()
{
    const auto settings = makeSettings(settingsFilePath_);
    preferences_.save(*settings);
    settings->sync();
}

void MainWindow::updateTraceRunContext()
{
    const std::int64_t archiveLimit =
        static_cast<std::int64_t>(preferences_.archiveImageEntryLimitMiB) * 1024LL * 1024LL;
    ketupaview::ui::NavigationTraceSession::setRunContext(
        preferences_.autoOrientation, static_cast<int>(preferences_.imageScalingMode),
        archiveLimit, imageLoadingController_->cacheCostKiB(),
        canvas_->scaledImageCacheCostKiB());
}

void MainWindow::requestImage(const ketupaview::ImageReference &source, bool resetSequence,
                              quint64 operationId)
{
    if (operationId == 0) {
        operationId = ketupaview::ui::NavigationTraceSession::beginCommand(
            QStringLiteral("open_image"), QStringLiteral("programmatic"));
        if (operationId == 0) {
            operationId = ketupaview::ui::NavigationPerformance::beginOperation();
        }
    }
#if defined(Q_OS_WIN)
    if (isVisible()) {
        windowsSnapController_->applyWindowStyle();
    }
#endif
    ketupaview::ui::NavigationPerformance::OperationScope operationScope(operationId);
    ketupaview::ui::NavigationPerformance::instant(
        operationId, ketupaview::ui::NavigationPerfStage::ImageRequestStart,
        resetSequence ? 1 : 0);
    canvas_->setWarningOverlayMessage({});
    currentImageError_.clear();
    currentImageErrorIsSizeLimit_ = false;
    if (!canvas_->hasImage()) {
        canvas_->setPlaceholderMessage(tr("Loading…"));
    }
    statusBar()->showMessage(tr("Loading %1…").arg(imageSourceDisplayName(source)));
    imageLoadingController_->requestImage(
        source, resetSequence, preferences_.autoOrientation,
        [this, operationId](const ketupaview::ImageReference &loadedSource,
               ketupaview::ui::ImageDecodeResult result, bool resetCurrentSequence,
               bool currentRequest) {
            ketupaview::ui::NavigationPerformance::OperationScope operationScope(operationId);
            if (!currentRequest) {
                ketupaview::ui::NavigationTraceSession::completeOperation(
                    operationId, QStringLiteral("cancelled_stale"));
                return;
            }
            if (result.image.isNull() && result.archivePasswordRequired &&
                loadedSource.isArchiveEntry()) {
                const QString archivePath = fromUtf8Path(loadedSource.containerPath);
                ArchivePasswordDialog dialog(
                    QFileInfo(archivePath).fileName(),
                    attemptedArchivePasswordPaths_.contains(archivePath), this);
                if (dialog.exec() == QDialog::Accepted) {
                    ketupaview::archive::submitArchivePassword(
                        archivePath, dialog.password(), dialog.rememberUntilExit(),
                        dialog.tryOtherArchives());
                    attemptedArchivePasswordPaths_.insert(archivePath);
                    requestImage(loadedSource, resetCurrentSequence, operationId);
                    return;
                }
                attemptedArchivePasswordPaths_.remove(archivePath);
                result.error = tr("Archive password entry cancelled");
            }
            if (result.image.isNull()) {
                // Keep the last committed frame/path visible. Page navigation has
                // already advanced its sequence cursor, while collection targets
                // remain uncommitted until a successful display.
                if (resetCurrentSequence) {
                    const bool collectionRetry =
                        navigationController_->imageLoadFailed(loadedSource, operationId);
                    if (collectionRetry) {
                        return;
                    }
                }
                canvas_->setPlaceholderMessage({});
                updateCompactImageCounter();
                currentImageError_ = result.error;
                currentImageErrorIsSizeLimit_ = result.archiveSizeLimitExceeded;
                updateImageErrorMessage();
                statusBar()->showMessage(
                    tr("Could not open image: %1").arg(result.error), 8000);
                if (!resetCurrentSequence) {
                    ketupaview::ui::NavigationTraceSession::completeOperation(
                        operationId, QStringLiteral("error"));
                }
                return;
            }
            displayImage(loadedSource, std::move(result.image),
                          std::move(result.animationData), result.animated,
                          resetCurrentSequence, std::move(result.format), operationId);
        }, operationId);
}

void MainWindow::displayImage(const ketupaview::ImageReference &source, QImage image,
                              QByteArray animationData, bool animated, bool resetSequence,
                              QString imageFormat, quint64 operationId)
{
    const QString archivePath = source.isArchiveEntry()
        ? fromUtf8Path(source.containerPath) : QString();
    attemptedArchivePasswordPaths_.remove(archivePath);
    ketupaview::archive::forgetUnrememberedArchivePasswordsExcept(archivePath);
    ketupaview::ui::NavigationPerformance::instant(
        operationId, ketupaview::ui::NavigationPerfStage::ImagePixelWidth, image.width());
    ketupaview::ui::NavigationPerformance::instant(
        operationId, ketupaview::ui::NavigationPerfStage::ImagePixelHeight, image.height());
    canvas_->setWarningOverlayMessage({});
    currentImageError_.clear();
    currentImageErrorIsSizeLimit_ = false;
    canvas_->setPlaceholderMessage(tr("Open an image to begin"));
    currentPath_ = fromUtf8Path(source.containerPath);
    currentEntryPath_ = fromUtf8Path(source.entryPath);
    lastDirectory_ = QFileInfo(currentPath_).absolutePath();
    currentImageFormat_ = imageFormatName(
        imageFormat.isEmpty() ? imageFormatFromSource(source) : std::move(imageFormat));
    canvas_->setImage(
        std::move(image), operationId,
        imageDisplayCacheIdentity(source, preferences_.autoOrientation,
                                 preferences_.archiveImageEntryLimitMiB));
    if (animated) {
        const QByteArray format = isWebPSource(source)
                                      ? QByteArrayLiteral("webp")
                                      : (isAniSource(source) ? QByteArrayLiteral("ani")
                                                             : QByteArrayLiteral("gif"));
#ifdef KETUPAVIEW_HAS_WEBP
        if (isWebPSource(source)) {
            (void)canvas_->startWebPAnimation(std::move(animationData));
        } else
#endif
        if (source.isArchiveEntry()) {
            (void)canvas_->startAnimation(std::move(animationData), format);
        } else {
            (void)canvas_->startAnimation(currentPath_, format);
        }
    }
    if (resetSequence) {
        navigationController_->setCurrentSource(source, operationId);
    }
    if (resetSequence && collectionNavigationNotificationOperation_ == operationId) {
        collectionNavigationNotificationOperation_.reset();
        const QString collectionLocation = navigationController_->currentCollectionLocation();
        const QString collectionPath = collectionLocation.isEmpty() ? currentPath_
                                                                     : collectionLocation;
        QString collectionName = QFileInfo(collectionPath).fileName();
        if (collectionName.isEmpty()) {
            collectionName = QDir::toNativeSeparators(QDir::cleanPath(collectionPath));
        }
        const bool archive = !currentEntryPath_.isEmpty();
        toastNotification_->showToast(
            archive ? tr("Opened archive: %1").arg(collectionName)
                    : tr("Opened folder: %1").arg(collectionName));
    }
    navigationController_->rememberCurrentPosition(
        source, preferences_.rememberCollectionPosition);
    if (!resetSequence) {
        const ketupaview::ImageSequence &sequence = navigationController_->sequence();
        (void)navigationController_->persistCurrentPosition(
            source, sequence.currentIndex(), sequence.count(),
            preferences_.rememberCollectionPosition);
    }
    updateWindowTitle();
    updateStatus();
    prefetchNeighbors();
}

void MainWindow::prefetchNeighbors()
{
    imageLoadingController_->prefetchNeighbors(navigationController_->sequence(),
                                               preferences_.autoOrientation);
}

bool MainWindow::waitForPendingLoads(int timeoutMilliseconds)
{
    return imageLoadingController_->waitForPendingLoads(timeoutMilliseconds);
}

void MainWindow::updateWindowTitle()
{
    if (currentPath_.isEmpty() || !preferences_.showImageInformation) {
        setWindowTitle(tr("KetupaView"));
    } else if (!currentEntryPath_.isEmpty()) {
        setWindowTitle(tr("%1 — %2 — KetupaView")
                           .arg(QFileInfo(currentEntryPath_).fileName(),
                                QFileInfo(currentPath_).fileName()));
    } else {
        setWindowTitle(tr("%1 — KetupaView").arg(QFileInfo(currentPath_).fileName()));
    }
    windowChrome_->updateWindowTitle(windowTitle());
}

void MainWindow::updateStatus()
{
    statusDisplay_->update(preferences_, navigationController_->sequence(), currentPath_,
                           currentEntryPath_, currentImageFormat_,
                           windowChrome_->imageInformationTopInset());
    const ketupaview::ImageSequence &sequence = navigationController_->sequence();
    mediaControlPanel_->updateSequenceState(sequence.count(), sequence.currentIndex(),
                                            sequence.hasCurrent() && canvas_->hasImage());
}

QStringList MainWindow::supportedNameFilters() const
{
    QStringList patterns;
    for (const QString &extension : supportedImageExtensions()) {
        patterns.append(QStringLiteral("*.") + extension);
    }
    patterns.removeDuplicates();
    patterns.sort(Qt::CaseInsensitive);
    QStringList filters;

    QStringList allSupportedPatterns = patterns;
    if (ketupaview::archive::isAvailable()) {
        allSupportedPatterns.append(QStringLiteral("*.zip"));
        allSupportedPatterns.append(QStringLiteral("*.cbz"));
        allSupportedPatterns.append(QStringLiteral("*.7z"));
        allSupportedPatterns.append(QStringLiteral("*.rar"));
        allSupportedPatterns.append(QStringLiteral("*.cbr"));
        allSupportedPatterns.sort(Qt::CaseInsensitive);
    }
    if (!allSupportedPatterns.isEmpty()) {
        filters.append(tr("All supported (%1)")
                           .arg(allSupportedPatterns.join(QLatin1Char(' '))));
    }
    if (!patterns.isEmpty()) {
        filters.append(tr("Supported images (%1)").arg(patterns.join(QLatin1Char(' '))));
    }
    if (ketupaview::archive::isAvailable()) {
        filters.append(tr("ZIP / CBZ / 7z / RAR / CBR archives (*.zip *.cbz *.7z *.rar *.cbr)"));
    }
    return filters;
}
