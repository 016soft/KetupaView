#include "main_window_smoke_tests.h"
#include "navigation/source_session.h"
#include "image/image_canvas.h"
#include "image/image_loading_controller.h"
#include "image/image_load_generation.h"
#include "media_controls/media_control_panel.h"
#include "navigation/image_navigation_controller.h"
#include "viewer_canvas_transform_smoke_support.h"
#include "archive/archive_backend.h"
#include "video/video_formats.h"
#include "video/video_playback_controller.h"
#include "theme/notification_style.h"
#include <QAction>
#include <QAbstractButton>
#include <QApplication>
#include <QCloseEvent>
#include <QContextMenuEvent>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGraphicsOpacityEffect>
#include <QImage>
#include <QKeyEvent>
#include <QLayout>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPushButton>
#include <QSettings>
#include <QStatusBar>
#include <QSlider>
#include <QTemporaryDir>
#include <QTimer>
#include <QThread>
#include <QToolButton>
#include <QUrl>
#include <QWheelEvent>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <memory>
#include <string>
#include <vector>
using ketupaview::ui::detail::runIfGenerationCurrent;

bool MainWindowSmokeTests::viewerSmokeTest()
{
    const auto everyPageStepLoads = loadEveryPageStep();
    QString contextMenuDiagnostics;
    // Keep this aggregate integration coverage and its CLI result intact. Windows CTest may hide
    // qWarning output from the GUI-subsystem executable; capture debugger output and use the
    // reported step to compare against a baseline before changing production behavior.
    const auto fail = [this, &contextMenuDiagnostics](int step) {
        const std::string &current = navigationController_->sequence().currentFile();
        qWarning().noquote() << "viewer smoke test failed at step" << step
                             << "title=" << windowTitle()
                             << "index=" << navigationController_->sequence().currentIndex()
                             << "hasImage=" << canvas_->hasImage()
                             << "warning=" << canvas_->warningOverlayMessage()
                             << "status=" << statusBar()->currentMessage()
                             << "file=" << QString::fromUtf8(current.data(),
                                                               static_cast<qsizetype>(current.size()));
        return false;
    };
    auto generationToken = std::make_shared<std::atomic<quint64>>(1);
    int decodeCallbackCount = 0;
    if (!runIfGenerationCurrent(generationToken, 1, [&decodeCallbackCount] {
            ++decodeCallbackCount;
        })) {
        return fail(38);
    }
    generationToken->store(2, std::memory_order_release);
    const bool staleDecodeStarted = runIfGenerationCurrent(
        generationToken, 1, [&decodeCallbackCount] { ++decodeCallbackCount; });
    if (staleDecodeStarted || decodeCallbackCount != 1) {
        return fail(39);
    }

    const QStringList filters = supportedNameFilters();
    if (filters.size() < 2 ||
        !filters.first().startsWith(tr("All supported"), Qt::CaseInsensitive) ||
        !filters.first().contains(QStringLiteral("*.png"), Qt::CaseInsensitive) ||
        !filters.at(1).contains(QStringLiteral("*.png"), Qt::CaseInsensitive)) {
        return fail(1);
    }
    if (ketupaview::archive::isAvailable() &&
        (filters.size() < 3 ||
         !filters.first().contains(QStringLiteral("*.cbz"), Qt::CaseInsensitive) ||
         !filters.last().contains(QStringLiteral("*.cbz"), Qt::CaseInsensitive) ||
         !filters.last().contains(QStringLiteral("*.rar"), Qt::CaseInsensitive) ||
         !filters.last().contains(QStringLiteral("*.cbr"), Qt::CaseInsensitive))) {
        return fail(48);
    }
    // With video playback on, videos get their own group after the images and
    // are part of "All supported", but not of "Supported images".
    if (videoPlayback_->videoPagesEnabled() &&
        (filters.size() < 3 || !filters.at(2).contains(QStringLiteral("*.mp4")) ||
         !filters.first().contains(QStringLiteral("*.mp4")) ||
         filters.at(1).contains(QStringLiteral("*.mp4")))) {
        return fail(81);
    }

    QTemporaryDir directory;
    if (!directory.isValid()) {
        return fail(2);
    }

    QImage firstImage(80, 40, QImage::Format_ARGB32);
    firstImage.fill(Qt::red);
    QImage secondImage(160, 80, QImage::Format_ARGB32);
    secondImage.fill(Qt::blue);
    QImage sequenceImage(24, 24, QImage::Format_ARGB32);
    sequenceImage.fill(Qt::green);
    const QString firstPath = directory.filePath(QStringLiteral("a.png"));
    const QString secondPath = directory.filePath(QStringLiteral("b.png"));
    const QString page2Path = directory.filePath(QStringLiteral("page2.png"));
    const QString page10Path = directory.filePath(QStringLiteral("page10.png"));
    if (!firstImage.save(firstPath) || !secondImage.save(secondPath) ||
        !sequenceImage.save(page2Path) || !sequenceImage.save(page10Path)) {
        return fail(3);
    }

    const QString directoryOpenPath = directory.filePath(QStringLiteral("directory-open"));
    if (!QDir().mkpath(directoryOpenPath)) {
        return fail(4);
    }
    const QString directoryPage10 = QDir(directoryOpenPath).filePath(QStringLiteral("page10.png"));
    const QString directoryPage2 = QDir(directoryOpenPath).filePath(QStringLiteral("page2.png"));
    if (!sequenceImage.save(directoryPage10) || !sequenceImage.save(directoryPage2)) {
        return fail(5);
    }
    openImage(directoryOpenPath);
    if (!waitForPendingLoads(5000) || sourceSession_->currentPath() != directoryPage2 ||
        navigationController_->sequence().count() != 2 || navigationController_->sequence().currentIndex() != 0 ||
        !windowTitle().startsWith(QStringLiteral("page2.png"))) {
        return fail(6);
    }
    mediaControlPanel_->setFixedWidth(520);
    mediaControlPanel_->layout()->activate();
    auto *mediaCounter = mediaControlPanel_->findChild<QLabel *>(
        QStringLiteral("mediaImageCounter"));
    auto *mediaScrubber = mediaControlPanel_->findChild<QSlider *>(
        QStringLiteral("mediaImageScrubber"));
    auto *mediaOpenImage = mediaControlPanel_->findChild<QToolButton *>(
        QStringLiteral("mediaOpenImageButton"));
    auto *mediaOpenFolder = mediaControlPanel_->findChild<QToolButton *>(
        QStringLiteral("mediaOpenFolderButton"));
    auto *mediaZoomIn = mediaControlPanel_->findChild<QToolButton *>(
        QStringLiteral("mediaZoomInButton"));
    auto *mediaZoomOut = mediaControlPanel_->findChild<QToolButton *>(
        QStringLiteral("mediaZoomOutButton"));
    auto *mediaRotateLeft = mediaControlPanel_->findChild<QToolButton *>(
        QStringLiteral("mediaRotateLeftButton"));
    auto *mediaRotateRight = mediaControlPanel_->findChild<QToolButton *>(
        QStringLiteral("mediaRotateRightButton"));
    auto *mediaLock = mediaControlPanel_->findChild<QToolButton *>(
        QStringLiteral("mediaControlLockButton"));
    auto *mediaPrevious = mediaControlPanel_->findChild<QToolButton *>(
        QStringLiteral("mediaPreviousImageButton"));
    auto *mediaNext = mediaControlPanel_->findChild<QToolButton *>(
        QStringLiteral("mediaNextImageButton"));
    auto *hideTimer = mediaControlPanel_->findChild<QTimer *>(
        QStringLiteral("mediaControlHideTimer"));
    auto *navigationOpacity = mediaControlPanel_->findChild<QGraphicsOpacityEffect *>(
        QStringLiteral("mediaNavigationOpacityEffect"));
    // Sizes come from the active theme (the default one here).
    const int primaryDiameter = mediaControlPanel_->theme().primaryButton.diameter;
    const QSize primaryButtonSize(primaryDiameter, primaryDiameter);
    if (mediaCounter == nullptr || mediaScrubber == nullptr ||
        mediaOpenImage == nullptr || mediaOpenFolder == nullptr || mediaZoomIn == nullptr ||
        mediaZoomOut == nullptr || mediaRotateLeft == nullptr || mediaRotateRight == nullptr ||
        mediaLock == nullptr || mediaPrevious == nullptr || mediaNext == nullptr ||
        hideTimer == nullptr || navigationOpacity == nullptr ||
        mediaOpenImage->icon().isNull() ||
        mediaRotateLeft->icon().isNull() || mediaRotateRight->icon().isNull() ||
        mediaRotateLeft->icon().cacheKey() == mediaRotateRight->icon().cacheKey() ||
        mediaOpenImage->size() != primaryButtonSize ||
        mediaOpenFolder->size() != primaryButtonSize ||
        mediaPrevious->size() != primaryButtonSize || mediaNext->size() != primaryButtonSize ||
        mediaControlPanel_->height() != mediaControlPanel_->theme().height ||
        mediaOpenImage->geometry().y() != mediaOpenFolder->geometry().y() ||
        mediaOpenImage->geometry().right() >= mediaOpenFolder->geometry().left() ||
        mediaPrevious->geometry().y() != mediaNext->geometry().y() ||
        mediaPrevious->geometry().right() >= mediaNext->geometry().left() ||
        mediaCounter->text() != QStringLiteral("1/2") || mediaScrubber->maximum() != 1 ||
        mediaScrubber->value() != 0 ||
        mediaScrubber->geometry().center().x() != mediaControlPanel_->rect().center().x() ||
        mediaScrubber->geometry().center().y() >= mediaControlPanel_->height() / 2 ||
        mediaZoomIn->geometry().top() <= mediaScrubber->geometry().bottom() ||
        mediaZoomOut->geometry().top() != mediaZoomIn->geometry().top() ||
        hideTimer->interval() != 3000 ||
        qAbs(navigationOpacity->opacity() - 0.9) > 0.001) {
        return fail(53);
    }
    for (const QString &buttonName : {
             QStringLiteral("mediaOpenImageButton"), QStringLiteral("mediaOpenFolderButton"),
             QStringLiteral("mediaZoomInButton"), QStringLiteral("mediaZoomOutButton"),
             QStringLiteral("mediaRotateLeftButton"), QStringLiteral("mediaRotateRightButton"),
             QStringLiteral("mediaControlLockButton"), QStringLiteral("mediaPreviousImageButton"),
             QStringLiteral("mediaNextImageButton")}) {
        const auto *button = mediaControlPanel_->findChild<QToolButton *>(buttonName);
        // Round themes give circles; others their own corner radius.
        const int themeRadius = mediaControlPanel_->theme().buttonRadius;
        const int expectedRadius =
            button == nullptr ? 0
            : themeRadius == ketupaview::ui::themes::RoundRadius
                ? button->width() / 2
                : std::min(themeRadius, button->width() / 2);
        if (button == nullptr || button->width() != button->height() ||
            !button->styleSheet().contains(
                QStringLiteral("border-radius: %1px").arg(expectedRadius))) {
            return fail(63);
        }
    }
    mediaControlPanel_->show();
    mediaControlPanel_->updatePointerPosition(QPoint(-20, -20));
    if (mediaControlPanel_->isHidden() || !hideTimer->isActive()) {
        return fail(60);
    }
    hideTimer->stop();

    mediaControlPanel_->setControlPreferences(true, 0, 90);
    mediaControlPanel_->show();
    mediaControlPanel_->updatePointerPosition(QPoint(-20, -20));
    if (!mediaControlPanel_->isHidden()) {
        return fail(54);
    }
    mediaControlPanel_->updatePointerPosition(mediaControlPanel_->geometry().center());
    if (mediaControlPanel_->isHidden()) {
        return fail(55);
    }
    mediaLock->click();
    mediaControlPanel_->updatePointerPosition(QPoint(-20, -20));
    if (mediaControlPanel_->isHidden()) {
        return fail(56);
    }
    mediaLock->click();
    mediaControlPanel_->updatePointerPosition(QPoint(-20, -20));
    if (!mediaControlPanel_->isHidden()) {
        return fail(57);
    }
    mediaControlPanel_->setControlPreferences(false, 3, 50);
    mediaControlPanel_->updatePointerPosition(mediaControlPanel_->geometry().center());
    if (!mediaControlPanel_->isHidden() || mediaScrubber->isHidden() ||
        qAbs(navigationOpacity->opacity() - 0.5) > 0.001) {
        return fail(61);
    }
    mediaControlPanel_->setControlPreferences(true, 3, 50);
    if (mediaControlPanel_->isHidden() || mediaScrubber->isHidden() ||
        qAbs(navigationOpacity->opacity() - 0.5) > 0.001) {
        return fail(62);
    }
    mediaControlPanel_->setControlPreferences(true, 0, 90);
    mediaControlPanel_->show();
    const QPoint scrubberClickPosition(mediaScrubber->width() - 2,
                                       mediaScrubber->height() / 2);
    const QPoint scrubberClickGlobal = mediaScrubber->mapToGlobal(scrubberClickPosition);
    QMouseEvent scrubberClickPress(QEvent::MouseButtonPress, QPointF(scrubberClickPosition),
                                   QPointF(scrubberClickGlobal), Qt::LeftButton,
                                   Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(mediaScrubber, &scrubberClickPress);
    QMouseEvent scrubberClickRelease(QEvent::MouseButtonRelease, QPointF(scrubberClickPosition),
                                     QPointF(scrubberClickGlobal), Qt::LeftButton,
                                     Qt::NoButton, Qt::NoModifier);
    QCoreApplication::sendEvent(mediaScrubber, &scrubberClickRelease);
    if (!waitForPendingLoads(5000) ||
        navigationController_->sequence().currentIndex() != 1 ||
        mediaCounter->text() != QStringLiteral("2/2")) {
        return fail(69);
    }
    mediaScrubber->setSliderDown(true);
    mediaScrubber->setValue(0);
    mediaScrubber->setSliderDown(false);
    if (!waitForPendingLoads(5000) || sourceSession_->currentPath() != directoryPage2 ||
        navigationController_->sequence().currentIndex() != 0) {
        return fail(59);
    }
    const QPoint wheelPosition = mediaScrubber->rect().center();
    QWheelEvent wheelDown(QPointF(wheelPosition),
                          QPointF(mediaScrubber->mapToGlobal(wheelPosition)), QPoint(),
                          QPoint(0, -120), Qt::NoButton, Qt::NoModifier,
                          Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(mediaScrubber, &wheelDown);
    if (wheelDown.isAccepted() || navigationController_->sequence().currentIndex() != 0 ||
        mediaScrubber->value() != 0) {
        return fail(64);
    }
    const QPoint canvasWheelPosition = canvas_->mapFromGlobal(
        mediaScrubber->mapToGlobal(wheelPosition));
    QWheelEvent canvasWheelDown(QPointF(canvasWheelPosition),
                                QPointF(mediaScrubber->mapToGlobal(wheelPosition)), QPoint(),
                                QPoint(0, -120), Qt::NoButton, Qt::NoModifier,
                                Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(canvas_, &canvasWheelDown);
    if (!waitForPendingLoads(5000) ||
        navigationController_->sequence().currentIndex() != 1 || mediaScrubber->value() != 1) {
        return fail(66);
    }
    QWheelEvent wheelUp(QPointF(wheelPosition),
                        QPointF(mediaScrubber->mapToGlobal(wheelPosition)), QPoint(),
                        QPoint(0, 120), Qt::NoButton, Qt::NoModifier,
                        Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(mediaScrubber, &wheelUp);
    if (wheelUp.isAccepted() || navigationController_->sequence().currentIndex() != 1 ||
        mediaScrubber->value() != 1) {
        return fail(67);
    }
    QWheelEvent canvasWheelUp(QPointF(canvasWheelPosition),
                              QPointF(mediaScrubber->mapToGlobal(wheelPosition)), QPoint(),
                              QPoint(0, 120), Qt::NoButton, Qt::NoModifier,
                              Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(canvas_, &canvasWheelUp);
    if (!waitForPendingLoads(5000) ||
        navigationController_->sequence().currentIndex() != 0 || mediaScrubber->value() != 0) {
        return fail(68);
    }
    // A high-resolution wheel reports one notch as several events: still one page.
    const auto wheelHalfNotch = [&](int delta) {
        QWheelEvent half(QPointF(canvasWheelPosition),
                         QPointF(mediaScrubber->mapToGlobal(wheelPosition)), QPoint(),
                         QPoint(0, delta), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase,
                         false);
        QCoreApplication::sendEvent(canvas_, &half);
    };
    wheelHalfNotch(-60);
    const bool halfNotchStayed = navigationController_->sequence().currentIndex() == 0;
    wheelHalfNotch(-60);
    if (!halfNotchStayed || !waitForPendingLoads(5000) ||
        navigationController_->sequence().currentIndex() != 1) {
        return fail(88);
    }
    wheelHalfNotch(60);
    wheelHalfNotch(60);
    if (!waitForPendingLoads(5000) ||
        navigationController_->sequence().currentIndex() != 0) {
        return fail(89);
    }
    auto *toast = findChild<QWidget *>(QStringLiteral("toastNotification"));
    auto *toastMessage = findChild<QLabel *>(QStringLiteral("toastNotificationMessage"));
    if (toast == nullptr || toastMessage == nullptr || !preferences_.enableNotifications ||
        // The default theme's notification background at the 90% default opacity.
        !toast->styleSheet().contains(ketupaview::ui::themes::styleSheetRgba(
            ketupaview::ui::themes::withOpacity(
                ketupaview::ui::themes::builtInThemes().constFirst().notifications.background,
                90)))) {
        return fail(70);
    }
    const int toastInset =
        ketupaview::ui::themes::builtInThemes().constFirst().notifications.edgeInset;
    navigate(false);
    if (toast->isHidden() || toastMessage->text() != tr("First image") ||
        navigationController_->sequence().currentIndex() != 0 ||
        toast->geometry().top() != toastInset ||
        toast->geometry().right() != canvas_->width() - toastInset) {
        return fail(71);
    }
    navigate(true);
    if (!waitForPendingLoads(5000) || navigationController_->sequence().currentIndex() != 1) {
        return fail(72);
    }
    navigate(true);
    if (toast->isHidden() || toastMessage->text() != tr("Last image") ||
        navigationController_->sequence().currentIndex() != 1) {
        return fail(73);
    }
    navigate(false);
    if (!waitForPendingLoads(5000) || navigationController_->sequence().currentIndex() != 0) {
        return fail(74);
    }
    preferences_.enableNotifications = false;
    applyPreferences();
    navigate(false);
    if (!toast->isHidden()) {
        return fail(75);
    }
    preferences_.enableNotifications = true;
    applyPreferences();

    const QString emptyDirectoryPath = directory.filePath(QStringLiteral("empty-directory"));
    if (!QDir().mkpath(emptyDirectoryPath)) {
        return fail(7);
    }
    openImage(emptyDirectoryPath);
    if (!waitForPendingLoads(5000) || sourceSession_->currentPath() != directoryPage2 ||
        canvas_->imageSize() != sequenceImage.size() ||
        !statusBar()->currentMessage().contains(tr("No supported images"))) {
        return fail(8);
    }

    openImage(secondPath);
    if (!waitForPendingLoads(5000)) {
        return fail(9);
    }
    if (!canvas_->hasImage() || canvas_->imageSize() != secondImage.size() ||
        navigationController_->sequence().count() != 4 || navigationController_->sequence().currentIndex() != 1 ||
        !windowTitle().startsWith(QStringLiteral("b.png"))) {
        return fail(10);
    }

    navigate(true);
    if (!waitForPendingLoads(5000)) {
        return fail(11);
    }
    if (!windowTitle().startsWith(QStringLiteral("page2.png"))) {
        return fail(12);
    }
    navigate(true);
    if (!waitForPendingLoads(5000)) {
        return fail(13);
    }
    if (!windowTitle().startsWith(QStringLiteral("page10.png"))) {
        return fail(14);
    }
    navigate(false);
    navigate(false);
    if (!waitForPendingLoads(5000)) {
        return fail(15);
    }
    if (!windowTitle().startsWith(QStringLiteral("b.png"))) {
        return fail(16);
    }

    canvas_->resize(400, 300);
    canvas_->fitToWindow();
    QImage rendered(canvas_->size(), QImage::Format_ARGB32_Premultiplied);
    rendered.fill(Qt::transparent);
    canvas_->render(&rendered);
    if (rendered.pixelColor(200, 150) != QColor(Qt::blue)) {
        return fail(17);
    }

    canvas_->showActualSize();
    if (canvas_->zoomScale() != 1.0) {
        return fail(18);
    }
    canvas_->zoomIn();
    if (canvas_->zoomScale() <= 1.0) {
        return fail(19);
    }
    canvas_->fitToWindow();
    if (canvas_->zoomScale() <= 0.0) {
        return fail(20);
    }
    canvas_->fitToWidth();
    const double fitWidthScale = canvas_->zoomScale();
    canvas_->rotateBy(90);
    if (canvas_->displaySize() != QSize(secondImage.height(), secondImage.width()) ||
        std::abs(canvas_->zoomScale() - static_cast<double>(canvas_->width()) /
                                             secondImage.height()) > 1e-9) {
        return fail(21);
    }
    canvas_->rotateBy(-90);
    if (canvas_->displaySize() != secondImage.size() ||
        std::abs(canvas_->zoomScale() - fitWidthScale) > 1e-9) {
        return fail(22);
    }
    canvas_->showActualSize();
    canvas_->rotateBy(90);
    if (canvas_->displaySize() != QSize(secondImage.height(), secondImage.width()) ||
        canvas_->zoomScale() != 1.0) {
        return fail(23);
    }
    canvas_->rotateBy(-90);
    if (canvas_->displaySize() != secondImage.size() || canvas_->zoomScale() != 1.0) {
        return fail(24);
    }
    canvas_->fitToWindow();

    navigate(false);
    if (!waitForPendingLoads(5000)) {
        return fail(25);
    }
    if (canvas_->imageSize() != firstImage.size() ||
        !windowTitle().startsWith(QStringLiteral("a.png"))) {
        return fail(26);
    }

    QImage rapidImage(48, 24, QImage::Format_ARGB32);
    rapidImage.fill(Qt::yellow);
    const QString rapidFirstPath = directory.filePath(QStringLiteral("rapid1.png"));
    const QString rapidLastPath = directory.filePath(QStringLiteral("rapid2.png"));
    if (!rapidImage.save(rapidFirstPath) || !rapidImage.save(rapidLastPath)) {
        return fail(27);
    }
    openImage(rapidFirstPath);
    openImage(rapidLastPath);
    if (!waitForPendingLoads(5000) || !windowTitle().startsWith(QStringLiteral("rapid2.png"))) {
        return fail(28);
    }

    QImage burstImage(640, 480, QImage::Format_RGB32);
    QString finalBurstPath;
    constexpr int burstRequestCount = 12;
    for (int index = 0; index < burstRequestCount; ++index) {
        burstImage.fill(QColor((index * 31) % 256, (index * 67) % 256,
                               (index * 97) % 256));
        const QString filename = QStringLiteral("burst%1.png")
                                     .arg(index, 2, 10, QLatin1Char('0'));
        finalBurstPath = directory.filePath(filename);
        if (!burstImage.save(finalBurstPath)) {
            return fail(43);
        }
        openImage(finalBurstPath);
    }
    if (!waitForPendingLoads(10000) || sourceSession_->currentPath() != finalBurstPath ||
        !windowTitle().startsWith(QStringLiteral("burst11.png")) ||
        canvas_->imageSize() != burstImage.size() || imageLoadingController_->pendingLoadCount() != 0) {
        return fail(44);
    }

    const QString corruptPath = directory.filePath(QStringLiteral("corrupt.png"));
    QFile corruptFile(corruptPath);
    if (!corruptFile.open(QIODevice::WriteOnly) || corruptFile.write("not an image") < 0) {
        return fail(45);
    }
    corruptFile.close();
    openImage(corruptPath);
    // A file no format recognises is probed by every image plugin before it
    // fails; the installed Flatpak has many, so allow a slow runner the same
    // time as the burst above.
    if (!waitForPendingLoads(10000) || !canvas_->hasImage() ||
        !windowTitle().startsWith(QStringLiteral("burst11.png")) ||
        !canvas_->warningOverlayMessage().contains(tr("Could not open image")) ||
        !statusBar()->currentMessage().contains(tr("Could not open image"))) {
        return fail(46);
    }

    const QString settingsFile = directory.filePath(QStringLiteral("viewer-settings.ini"));
    MainWindow settingsToSave(nullptr, settingsFile);
    settingsToSave.resize(640, 480);
    settingsToSave.sourceSession_->setLastDirectory(directory.path());
    QCloseEvent closeEvent;
    settingsToSave.closeEvent(&closeEvent);
    MainWindow settingsRestored(nullptr, settingsFile);
    if (settingsRestored.size() != QSize(640, 480) ||
        settingsRestored.sourceSession_->lastDirectory() != directory.path()) {
        return fail(31);
    }

    MainWindow cacheProbe(nullptr, directory.filePath(QStringLiteral("cache-settings.ini")));
    cacheProbe.imageLoadingController_->setCacheMaximumCostKiB(8);
    QImage cacheFixture(32, 32, QImage::Format_ARGB32);
    cacheFixture.fill(Qt::cyan);
    cacheProbe.imageLoadingController_->cacheImage({"least-recent", {}}, cacheFixture);
    cacheProbe.imageLoadingController_->cacheImage({"most-recent", {}}, cacheFixture);
    if (cacheProbe.imageLoadingController_->cacheCostKiB() != 8 ||
        cacheProbe.imageLoadingController_->cachedImage({"least-recent", {}}) == nullptr) {
        return fail(40);
    }
    cacheProbe.imageLoadingController_->cacheImage({"new-entry", {}}, cacheFixture);
    if (cacheProbe.imageLoadingController_->cachedImage({"least-recent", {}}) == nullptr ||
        cacheProbe.imageLoadingController_->cachedImage({"most-recent", {}}) != nullptr ||
        cacheProbe.imageLoadingController_->cachedImage({"new-entry", {}}) == nullptr ||
        cacheProbe.imageLoadingController_->cacheCostKiB() > cacheProbe.imageLoadingController_->cacheMaximumCostKiB()) {
        return fail(41);
    }
    QImage oversizedFixture(64, 64, QImage::Format_ARGB32);
    cacheProbe.imageLoadingController_->cacheImage({"oversized", {}}, oversizedFixture);
    if (cacheProbe.imageLoadingController_->cachedImage({"oversized", {}}) != nullptr ||
        cacheProbe.imageLoadingController_->cacheCostKiB() > cacheProbe.imageLoadingController_->cacheMaximumCostKiB()) {
        return fail(42);
    }

    ImageCanvas transformCanvas;
    const int transformFailureStep = verifyCanvasTransformRendering(transformCanvas);
    if (transformFailureStep != 0) {
        return fail(transformFailureStep);
    }
    const QAction *fullscreenAction = findChild<QAction *>(QStringLiteral("toggleFullscreenAction"));
    const QAction *leaveFullscreenAction = findChild<QAction *>(QStringLiteral("leaveFullscreenAction"));
    const QAction *previousCollectionAction =
        findChild<QAction *>(QStringLiteral("previousCollectionAction"));
    const QAction *nextCollectionAction = findChild<QAction *>(QStringLiteral("nextCollectionAction"));
    const QAction *deleteCurrentFileAction =
        findChild<QAction *>(QStringLiteral("deleteCurrentFileAction"));
    const QAction *openNewInstanceAction =
        findChild<QAction *>(QStringLiteral("openNewInstanceAction"));
    const QAction *closeCurrentSourceAction =
        findChild<QAction *>(QStringLiteral("closeCurrentSourceAction"));
    if (fullscreenAction == nullptr ||
        fullscreenAction->shortcut() != QKeySequence(Qt::Key_F11) ||
        leaveFullscreenAction == nullptr ||
        leaveFullscreenAction->shortcut() != QKeySequence(Qt::Key_Escape) ||
        previousCollectionAction == nullptr ||
        previousCollectionAction->shortcut() != QKeySequence(Qt::CTRL | Qt::Key_Left) ||
        nextCollectionAction == nullptr ||
        nextCollectionAction->shortcut() != QKeySequence(Qt::CTRL | Qt::Key_Right) ||
        deleteCurrentFileAction == nullptr ||
        deleteCurrentFileAction->shortcut() != QKeySequence(Qt::Key_Delete) ||
        deleteCurrentFileAction->parent() != this || openNewInstanceAction == nullptr ||
        !openNewInstanceAction->shortcut().isEmpty() || closeCurrentSourceAction == nullptr ||
        !closeCurrentSourceAction->shortcut().isEmpty()) {
        return fail(36);
    }
    MainWindow shortcutWindow(nullptr, directory.filePath(QStringLiteral("shortcut-settings.ini")));
    const QAction *zoomInAction = shortcutWindow.findChild<QAction *>(QStringLiteral("zoomInAction"));
    const QAction *zoomOutAction = shortcutWindow.findChild<QAction *>(QStringLiteral("zoomOutAction"));
    if (zoomInAction == nullptr || zoomOutAction == nullptr ||
        !zoomInAction->shortcuts().contains(QKeySequence(Qt::Key_Plus)) ||
        !zoomInAction->shortcuts().contains(QKeySequence(Qt::SHIFT | Qt::Key_3)) ||
        !zoomInAction->shortcuts().contains(
            QKeySequence(Qt::Key_Plus | Qt::KeypadModifier)) ||
        !zoomOutAction->shortcuts().contains(QKeySequence(Qt::Key_Minus)) ||
        !zoomOutAction->shortcuts().contains(
            QKeySequence(Qt::Key_Minus | Qt::KeypadModifier))) {
        return fail(51);
    }
    openImage(firstPath);
    if (!waitForPendingLoads(5000)) {
        return fail(52);
    }
    const double initialZoomScale = canvas_->zoomScale();
    bool contextMenuWasShown = false;
    QTimer::singleShot(0, this, [this, &contextMenuWasShown, &contextMenuDiagnostics,
                                 initialZoomScale] {
        auto *popup = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        QAction *showInFolder = popup == nullptr
                                    ? nullptr
                                    : popup->findChild<QAction *>(
                                          QStringLiteral("contextShowInFolderAction"));
        QAction *deleteCurrentFile = popup == nullptr
                                         ? nullptr
                                          : popup->findChild<QAction *>(
                                                QStringLiteral("contextDeleteCurrentFileAction"));
        QAction *openNewInstance = popup == nullptr
                                       ? nullptr
                                       : popup->findChild<QAction *>(
                                             QStringLiteral("contextOpenNewInstanceAction"));
        QAction *closeCurrentSource = popup == nullptr
                                          ? nullptr
                                          : popup->findChild<QAction *>(
                                                QStringLiteral("contextCloseCurrentSourceAction"));
        bool menuStructureValid = false;
        if (popup != nullptr &&
            popup->objectName() == QStringLiteral("ketupaviewContextMenu") &&
            showInFolder != nullptr && showInFolder->isEnabled() &&
            deleteCurrentFile != nullptr && deleteCurrentFile->isEnabled() &&
            openNewInstance != nullptr && openNewInstance->isEnabled() &&
            closeCurrentSource != nullptr && closeCurrentSource->isEnabled() &&
            popup->findChild<QAction *>(QStringLiteral("contextFirstImageAction")) != nullptr &&
            popup->findChild<QAction *>(QStringLiteral("contextNextCollectionAction")) != nullptr &&
            popup->findChild<QAction *>(QStringLiteral("contextCopyImageAction")) != nullptr &&
            popup->findChild<QAction *>(QStringLiteral("contextExitAction")) != nullptr &&
             popup->findChild<QAction *>(QStringLiteral("contextResetZoomAction")) != nullptr) {
            const QList<QAction *> contextActions = popup->actions();
            const int openFolderIndex = contextActions.indexOf(
                popup->findChild<QAction *>(QStringLiteral("contextOpenFolderAction")));
            const int openNewIndex = contextActions.indexOf(openNewInstance);
            const int closeIndex = contextActions.indexOf(closeCurrentSource);
            const int deleteIndex = contextActions.indexOf(deleteCurrentFile);
            const int showInFolderIndex = contextActions.indexOf(showInFolder);
            const bool contextOrderValid =
                openFolderIndex >= 0 && openNewIndex == openFolderIndex + 1 &&
                closeIndex == openNewIndex + 1 && closeIndex + 1 < contextActions.size() &&
                contextActions.at(closeIndex + 1)->isSeparator() && deleteIndex > 0 &&
                deleteIndex + 1 < contextActions.size() &&
                contextActions.at(deleteIndex - 1)->isSeparator() &&
                contextActions.at(deleteIndex + 1)->isSeparator() &&
                showInFolderIndex < deleteIndex;
            menuStructureValid = contextOrderValid;
#if defined(Q_OS_WIN)
            const bool darkMode = preferences_.appearanceMode == ketupaview::AppearanceMode::Dark;
            const auto menuHasExpectedShadowFlag = [darkMode](const QMenu *menu) {
                return menu->windowFlags().testFlag(Qt::NoDropShadowWindowHint) == darkMode;
            };
            if (!menuHasExpectedShadowFlag(popup)) {
                menuStructureValid = false;
            } else {
                const auto submenus = popup->findChildren<QMenu *>();
                menuStructureValid = std::all_of(
                    submenus.cbegin(), submenus.cend(), menuHasExpectedShadowFlag);
            }
            if (darkMode &&
                !popup->styleSheet().contains(QStringLiteral("border-radius: 0px"))) {
                menuStructureValid = false;
            }
#else
            menuStructureValid = contextOrderValid;
#endif
        }
        auto *zoomMenu = popup == nullptr
                             ? nullptr
                             : popup->findChild<QMenu *>(QStringLiteral("contextZoomMenu"));
        QAction *zoomIn = zoomMenu == nullptr
                              ? nullptr
                              : zoomMenu->findChild<QAction *>(
                                    QStringLiteral("contextZoomInAction"));
        QAction *zoomOut = zoomMenu == nullptr
                               ? nullptr
                               : zoomMenu->findChild<QAction *>(
                                     QStringLiteral("contextZoomOutAction"));
        QAction *resetZoom = zoomMenu == nullptr
                                 ? nullptr
                                 : zoomMenu->findChild<QAction *>(
                                       QStringLiteral("contextResetZoomAction"));
        if (popup != nullptr && zoomMenu != nullptr && zoomIn != nullptr && zoomOut != nullptr &&
            resetZoom != nullptr) {
            const QRect submenuAnchor = popup->actionGeometry(zoomMenu->menuAction());
            zoomMenu->popup(popup->mapToGlobal(submenuAnchor.topRight()));
            QCoreApplication::processEvents();
            const auto clickMenuAction = [](QMenu *target, QAction *action) {
                const QPoint localPosition = target->actionGeometry(action).center();
                const QPoint globalPosition = target->mapToGlobal(localPosition);
                QMouseEvent press(QEvent::MouseButtonPress, QPointF(localPosition),
                                  QPointF(globalPosition), Qt::LeftButton, Qt::LeftButton,
                                  Qt::NoModifier);
                QCoreApplication::sendEvent(target, &press);
                QMouseEvent release(QEvent::MouseButtonRelease, QPointF(localPosition),
                                    QPointF(globalPosition), Qt::LeftButton, Qt::NoButton,
                                    Qt::NoModifier);
                QCoreApplication::sendEvent(target, &release);
                QCoreApplication::processEvents();
            };
            const bool zoomMenuOpened = zoomMenu->isVisible();
            clickMenuAction(zoomMenu, zoomIn);
            const bool zoomInKeptMenuOpen = popup->isVisible() && zoomMenu->isVisible() &&
                                            canvas_->zoomScale() > initialZoomScale;
            clickMenuAction(zoomMenu, zoomOut);
            const bool zoomOutKeptMenuOpen = popup->isVisible() && zoomMenu->isVisible() &&
                                             qAbs(canvas_->zoomScale() - initialZoomScale) < 1e-8;
            clickMenuAction(zoomMenu, zoomIn);
            clickMenuAction(zoomMenu, resetZoom);
            const bool resetZoomClosedMenu = !popup->isVisible() &&
                                             qAbs(canvas_->zoomScale() - initialZoomScale) < 1e-8;
            contextMenuWasShown = menuStructureValid && zoomMenuOpened &&
                                  zoomInKeptMenuOpen && zoomOutKeptMenuOpen &&
                                  resetZoomClosedMenu;
            contextMenuDiagnostics = QStringLiteral(
                "structure=%1 opened=%2 zoomInOpen=%3 zoomOutOpen=%4 resetClosed=%5 scale=%6/%7")
                                         .arg(menuStructureValid)
                                         .arg(zoomMenuOpened)
                                         .arg(zoomInKeptMenuOpen)
                                         .arg(zoomOutKeptMenuOpen)
                                         .arg(resetZoomClosedMenu)
                                         .arg(canvas_->zoomScale())
                                         .arg(initialZoomScale);
        } else {
            contextMenuDiagnostics = QStringLiteral("popup=%1 zoomMenu=%2 zoomIn=%3 zoomOut=%4 reset=%5")
                                         .arg(popup != nullptr)
                                         .arg(zoomMenu != nullptr)
                                         .arg(zoomIn != nullptr)
                                         .arg(zoomOut != nullptr)
                                         .arg(resetZoom != nullptr);
            contextMenuWasShown = false;
        }
        if (popup != nullptr) {
            popup->close();
        }
    });
    QContextMenuEvent contextEvent(QContextMenuEvent::Mouse, QPoint(10, 10),
                                   canvas_->mapToGlobal(QPoint(10, 10)));
    QCoreApplication::sendEvent(canvas_, &contextEvent);
    if (!contextEvent.isAccepted() || !contextMenuWasShown) {
        qWarning().noquote() << "Context menu diagnostics:" << contextMenuDiagnostics;
        return fail(50);
    }
    std::vector<ketupaview::ViewerCommand> dispatchedMouseCommands;
    transformCanvas.setCommandDispatcher(
        [&dispatchedMouseCommands](ketupaview::ViewerCommand command, std::optional<QPointF>) {
            dispatchedMouseCommands.push_back(command);
        });
    QMouseEvent backEvent(QEvent::MouseButtonPress, QPointF(20.0, 20.0), QPointF(20.0, 20.0),
                          Qt::BackButton, Qt::BackButton, Qt::NoModifier);
    QMouseEvent forwardEvent(QEvent::MouseButtonPress, QPointF(20.0, 20.0),
                             QPointF(20.0, 20.0), Qt::ForwardButton, Qt::ForwardButton,
                             Qt::NoModifier);
    QCoreApplication::sendEvent(&transformCanvas, &backEvent);
    QCoreApplication::sendEvent(&transformCanvas, &forwardEvent);
    if (dispatchedMouseCommands !=
        std::vector<ketupaview::ViewerCommand>{ketupaview::ViewerCommand::PreviousCollection,
                                              ketupaview::ViewerCommand::NextCollection}) {
        return fail(47);
    }
    auto mouseAssignments = ketupaview::ViewerPreferences::defaults().mouseActions;
    mouseAssignments[static_cast<int>(ketupaview::MouseInput::BackButton)] =
        ketupaview::MouseAction::NextPage;
    mouseAssignments[static_cast<int>(ketupaview::MouseInput::ForwardButton)] =
        ketupaview::MouseAction::PreviousCollection;
    transformCanvas.setMouseActions(mouseAssignments);
    dispatchedMouseCommands.clear();
    QCoreApplication::sendEvent(&transformCanvas, &backEvent);
    QCoreApplication::sendEvent(&transformCanvas, &forwardEvent);
    if (dispatchedMouseCommands !=
        std::vector<ketupaview::ViewerCommand>{ketupaview::ViewerCommand::NextPage,
                                              ketupaview::ViewerCommand::PreviousCollection}) {
        return fail(49);
    }

    {
        MainWindow closingWindow(nullptr, directory.filePath(QStringLiteral("closing-settings.ini")));
        closingWindow.openImage(firstPath);
        if (closingWindow.imageLoadingController_->pendingLoadCount() == 0) {
            return fail(37);
        }
    }

    QTemporaryDir deletionDirectory;
    if (!deletionDirectory.isValid()) {
        return fail(76);
    }
    const QString deleteFirstPath =
        deletionDirectory.filePath(QStringLiteral("delete-first.png"));
    const QString deleteSecondPath =
        deletionDirectory.filePath(QStringLiteral("delete-second.png"));
    if (!sequenceImage.save(deleteFirstPath) || !sequenceImage.save(deleteSecondPath)) {
        return fail(77);
    }
    MainWindow deleteWindow(nullptr,
                            deletionDirectory.filePath(QStringLiteral("delete-settings.ini")));
    deleteWindow.openImage(deleteFirstPath);
    QAction *deleteAction =
        deleteWindow.findChild<QAction *>(QStringLiteral("deleteCurrentFileAction"));
    if (!deleteWindow.waitForPendingLoads(5000) ||
        deleteWindow.sourceSession_->currentPath() != QFileInfo(deleteFirstPath).absoluteFilePath() ||
        deleteAction == nullptr) {
        return fail(78);
    }
    const auto answerDeleteConfirmation = [&deleteWindow, deleteAction](
                                             QMessageBox::StandardButton answer,
                                             const QString &expectedPath) {
        bool confirmationValid = false;
        QTimer::singleShot(0, &deleteWindow, [&confirmationValid, answer, expectedPath,
                                              &deleteWindow] {
            auto *confirmation = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            auto *noButton = confirmation == nullptr
                                 ? nullptr
                                 : confirmation->button(QMessageBox::No);
            auto *answerButton = confirmation == nullptr
                                     ? nullptr
                                     : confirmation->button(answer);
            if (confirmation != nullptr) {
                confirmationValid =
                    confirmation->objectName() ==
                        QStringLiteral("deleteCurrentFileConfirmation") &&
                    confirmation->text().contains(expectedPath) && noButton != nullptr &&
                    qobject_cast<QAbstractButton *>(confirmation->defaultButton()) == noButton &&
                    confirmation->focusWidget() == noButton;
                if (answerButton != nullptr) {
                    answerButton->click();
                } else {
                    confirmation->reject();
                }
            }
        });
        deleteAction->trigger();
        return confirmationValid;
    };
    if (!answerDeleteConfirmation(QMessageBox::No,
                                  QFileInfo(deleteFirstPath).absoluteFilePath()) ||
        !QFileInfo::exists(deleteFirstPath) || deleteWindow.sourceSession_->currentPath() !=
            QFileInfo(deleteFirstPath).absoluteFilePath()) {
        return fail(79);
    }
    if (!answerDeleteConfirmation(QMessageBox::Yes,
                                  QFileInfo(deleteFirstPath).absoluteFilePath()) ||
        QFileInfo::exists(deleteFirstPath) || !deleteWindow.waitForPendingLoads(5000) ||
        deleteWindow.sourceSession_->currentPath() != QFileInfo(deleteSecondPath).absoluteFilePath()) {
        return fail(80);
    }

    // Decoded pages away from the current one are released while turning
    // pages, and minimizing keeps only the page on screen until restored.
    QTemporaryDir memoryDirectory;
    QImage memoryPage(256, 256, QImage::Format_RGB32);
    memoryPage.fill(Qt::darkGreen);
    const qint64 pageKiB = memoryPage.sizeInBytes() / 1024;
    for (int index = 0; index < 12; ++index) {
        if (!memoryDirectory.isValid() ||
            !memoryPage.save(memoryDirectory.filePath(QStringLiteral("m%1.png").arg(index, 2, 10,
                                                                                    QChar(u'0'))))) {
            return fail(82);
        }
    }
    openImage(memoryDirectory.path());
    if (!waitForPendingLoads(5000) || navigationController_->sequence().count() != 12) {
        return fail(83);
    }
    for (int step = 0; step < 10; ++step) {
        dispatchCommand(ketupaview::ViewerCommand::NextPage);
        if (!waitForPendingLoads(5000)) {
            return fail(84);
        }
    }
    // Page 10 of 12: itself, the one page ahead and the two behind.
    const int nearbyCostKiB = imageLoadingController_->cacheCostKiB();
    if (navigationController_->sequence().currentIndex() != 10 || nearbyCostKiB <= 0 ||
        nearbyCostKiB > 4 * pageKiB) {
        return fail(85);
    }
    setWindowState(Qt::WindowMinimized);
    const int minimizedCostKiB = imageLoadingController_->cacheCostKiB();
    if (minimizedCostKiB <= 0 || minimizedCostKiB > pageKiB || !canvas_->hasImage()) {
        return fail(86);
    }
    setWindowState(Qt::WindowNoState);
    if (!waitForPendingLoads(5000) ||
        imageLoadingController_->cacheCostKiB() <= minimizedCostKiB) {
        return fail(87);
    }
    return true;
}
