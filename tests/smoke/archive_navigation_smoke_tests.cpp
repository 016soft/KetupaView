#include "main_window_smoke_tests.h"
#include "navigation/source_session.h"
#include "image/image_canvas.h"
#include "navigation/image_navigation_controller.h"
#include "archive/archive_backend.h"
#include <QCoreApplication>
#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMessageBox>
#include <QMouseEvent>
#include <QProcess>
#include <QProcessEnvironment>
#include <QSettings>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QTimer>

bool MainWindowSmokeTests::archiveSmokeTest(const QString &archivePath, const QString &emptyArchivePath,
                                  int *failureStep)
{
    const auto everyPageStepLoads = loadEveryPageStep();
    if (!ketupaview::archive::isAvailable()) {
        return false;
    }
    const auto fail = [this, failureStep](int step) {
        if (failureStep != nullptr) {
            *failureStep = step;
        }
        qWarning().noquote() << "archive smoke test failed at step" << step
                             << "archive=" << sourceSession_->currentPath()
                             << "entry=" << sourceSession_->currentEntryPath()
                             << "status=" << statusBar()->currentMessage();
        return false;
    };
    if (failureStep != nullptr) {
        *failureStep = 0;
    }
    preferences_.rememberCollectionPosition = false;
    auto *toastMessage = findChild<QLabel *>(QStringLiteral("toastNotificationMessage"));
    if (toastMessage == nullptr) {
        return fail(19);
    }
    openImage(archivePath);
    if (!waitForPendingLoads(5000)) {
        return fail(11);
    }
    if (sourceSession_->currentPath() != QFileInfo(archivePath).absoluteFilePath()) {
        return fail(12);
    }
    if (sourceSession_->currentEntryPath() != QStringLiteral("nested/page2.png")) {
        return fail(13);
    }
    if (navigationController_->sequence().count() != 2) {
        return fail(14);
    }
    if (!canvas_->hasImage()) {
        return fail(15);
    }
    openImage(archivePath, 0, QStringLiteral("smoke_test"), 1);
    if (!waitForPendingLoads(5000) ||
        sourceSession_->currentEntryPath() != QStringLiteral("nested/page10.png") ||
        navigationController_->sequence().currentIndex() != 1) {
        return fail(24);
    }
    openImage(archivePath, 0, QStringLiteral("smoke_test"), std::nullopt,
              QStringLiteral("nested/page2.png"));
    if (!waitForPendingLoads(5000) ||
        sourceSession_->currentEntryPath() != QStringLiteral("nested/page2.png") ||
        navigationController_->sequence().currentIndex() != 0) {
        return fail(25);
    }

    QString viewerExecutableName = QStringLiteral("ketupaview");
#if defined(Q_OS_WIN)
    viewerExecutableName += QStringLiteral(".exe");
#endif
    const QString viewerExecutable =
        QDir(QCoreApplication::applicationDirPath()).filePath(viewerExecutableName);
    const QString archiveTestExecutable =
        QFileInfo(QCoreApplication::applicationFilePath()).canonicalFilePath();
    if (!QFileInfo(viewerExecutable).isFile() ||
        QFileInfo(viewerExecutable).canonicalFilePath() == archiveTestExecutable) {
        return fail(32);
    }
    const auto runArchiveCliTarget = [viewerExecutable](const QStringList &arguments) {
        QProcess process;
        process.setProgram(viewerExecutable);
        process.setArguments(arguments);
        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        environment.insert(QStringLiteral("KETUPAVIEW_TEST_CLI_PROBE"), QStringLiteral("1"));
        environment.insert(QStringLiteral("KETUPAVIEW_TEST_CLI_EXPECT_EMPTY"), QStringLiteral("0"));
        process.setProcessEnvironment(environment);
        process.start();
        if (!process.waitForStarted(5000) || !process.waitForFinished(30000)) {
            process.kill();
            process.waitForFinished();
            return false;
        }
        return process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
    };
    if (!runArchiveCliTarget({QStringLiteral("--archive-index"), QStringLiteral("1"),
                              archivePath}) ||
        !runArchiveCliTarget({QStringLiteral("--archive-entry"),
                              QStringLiteral("nested/page10.png"), archivePath})) {
        return fail(26);
    }

    QTemporaryDir rememberedSettingsDirectory;
    if (!rememberedSettingsDirectory.isValid()) {
        return fail(27);
    }
    const QString rememberedSettingsPath = rememberedSettingsDirectory.filePath(
        QStringLiteral("ketupaview.ini"));
    const QString positionDataDirectory = rememberedSettingsDirectory.filePath(
        QStringLiteral("collection-positions"));
    {
        QSettings legacySettings(rememberedSettingsPath, QSettings::IniFormat);
        legacySettings.setValue(QStringLiteral("files/rememberedPages"),
                                QStringLiteral("legacy remembered-page map"));
        legacySettings.sync();
    }
    {
        MainWindow rememberingWindow(nullptr, rememberedSettingsPath);
        rememberingWindow.preferences_.rememberCollectionPosition = true;
        rememberingWindow.applyPreferences();
        rememberingWindow.openImage(archivePath);
        if (!rememberingWindow.waitForPendingLoads(5000) ||
            rememberingWindow.sourceSession_->currentEntryPath() != QStringLiteral("nested/page2.png") ||
            QFileInfo::exists(positionDataDirectory)) {
            return fail(28);
        }
        rememberingWindow.navigationCommands_->navigatePage(true);
        if (!rememberingWindow.waitForPendingLoads(5000) ||
            rememberingWindow.sourceSession_->currentEntryPath() != QStringLiteral("nested/page10.png")) {
            return fail(29);
        }
        // Positions are written in the background; the window flushes them on close.
        (void)rememberingWindow.navigationController_->flushPositions(5000);
        const QStringList stateFiles = QDir(positionDataDirectory).entryList(
            {QStringLiteral("*.json")}, QDir::Files | QDir::NoDotAndDotDot);
        if (stateFiles.size() != 1) {
            return fail(33);
        }
        QFile stateFile(QDir(positionDataDirectory).filePath(stateFiles.front()));
        if (!stateFile.open(QIODevice::ReadOnly)) {
            return fail(34);
        }
        const QByteArray stateBytes = stateFile.readAll();
        const QJsonObject position = QJsonDocument::fromJson(stateBytes).object();
        // The file must not reveal which archive it belongs to.
        if (position.contains(QStringLiteral("collectionPath")) ||
            stateBytes.contains(QFileInfo(archivePath).fileName().toUtf8()) ||
            stateFiles.front().contains(QFileInfo(archivePath).completeBaseName()) ||
            position.value(QStringLiteral("check")).toString().size() != 64 ||
            position.value(QStringLiteral("lastPageIndex")).toInt(-1) != 1 ||
            position.value(QStringLiteral("totalPages")).toInt(-1) != 2) {
            return fail(35);
        }
        rememberingWindow.savePreferences();
    }
    QSettings rememberedIni(rememberedSettingsPath, QSettings::IniFormat);
    if (rememberedIni.contains(QStringLiteral("files/rememberedPages"))) {
        return fail(36);
    }
    MainWindow restoredWindow(nullptr, rememberedSettingsPath);
    restoredWindow.openImage(archivePath);
    auto *closeCurrentSourceAction = restoredWindow.findChild<QAction *>(
        QStringLiteral("closeCurrentSourceAction"));
    if (closeCurrentSourceAction == nullptr ||
        !restoredWindow.waitForPendingLoads(5000) ||
        restoredWindow.sourceSession_->currentEntryPath() != QStringLiteral("nested/page10.png")) {
        return fail(30);
    }
    closeCurrentSourceAction->trigger();
    if (!restoredWindow.sourceSession_->currentPath().isEmpty() ||
        !restoredWindow.sourceSession_->currentEntryPath().isEmpty() || restoredWindow.canvas_->hasImage() ||
        restoredWindow.navigationController_->sequence().hasCurrent() ||
        restoredWindow.windowTitle() != QStringLiteral("KetupaView") ||
        restoredWindow.statusBar()->currentMessage() != tr("Open an image to begin")) {
        return fail(31);
    }

    const QString rememberedFolderPath = rememberedSettingsDirectory.filePath(
        QStringLiteral("remembered-folder"));
    if (!QDir().mkpath(rememberedFolderPath) ||
        !QImage(9, 6, QImage::Format_ARGB32).save(
            QDir(rememberedFolderPath).filePath(QStringLiteral("page1.png"))) ||
        !QImage(9, 6, QImage::Format_ARGB32).save(
            QDir(rememberedFolderPath).filePath(QStringLiteral("page2.png")))) {
        return fail(37);
    }
    restoredWindow.openImage(rememberedFolderPath);
    if (!restoredWindow.waitForPendingLoads(5000) ||
        QFileInfo(restoredWindow.sourceSession_->currentPath()).fileName() != QStringLiteral("page1.png")) {
        return fail(38);
    }
    restoredWindow.navigationCommands_->navigatePage(true);
    if (!restoredWindow.waitForPendingLoads(5000) ||
        QFileInfo(restoredWindow.sourceSession_->currentPath()).fileName() != QStringLiteral("page2.png")) {
        return fail(39);
    }
    (void)restoredWindow.navigationController_->flushPositions(5000);
    const QStringList allPositionFiles = QDir(positionDataDirectory).entryList(
        {QStringLiteral("*.json")}, QDir::Files | QDir::NoDotAndDotDot);
    if (allPositionFiles.size() != 2) {
        return fail(40);
    }
    MainWindow restoredFolderWindow(nullptr, rememberedSettingsPath);
    restoredFolderWindow.openImage(rememberedFolderPath);
    if (!restoredFolderWindow.waitForPendingLoads(5000) ||
        QFileInfo(restoredFolderWindow.sourceSession_->currentPath()).fileName() != QStringLiteral("page2.png")) {
        return fail(41);
    }

    navigate(true);
    if (!waitForPendingLoads(5000) ||
        sourceSession_->currentEntryPath() != QStringLiteral("nested/page10.png")) {
        return fail(2);
    }
    navigate(false);
    if (!waitForPendingLoads(5000) ||
        sourceSession_->currentEntryPath() != QStringLiteral("nested/page2.png")) {
        return fail(3);
    }
    preferences_.archivePageBoundary = ketupaview::NavigationBoundary::Wrap;
    navigate(false);
    if (!waitForPendingLoads(5000) ||
        sourceSession_->currentEntryPath() != QStringLiteral("nested/page10.png")) {
        return fail(4);
    }
    preferences_.archivePageBoundary = ketupaview::NavigationBoundary::Stop;
    navigate(true);
    if (sourceSession_->currentEntryPath() != QStringLiteral("nested/page10.png")) {
        return fail(5);
    }

    preferences_.mouseActions = ketupaview::ViewerPreferences::defaults().mouseActions;
    canvas_->setMouseActions(preferences_.mouseActions);
    QMouseEvent forwardCollectionEvent(QEvent::MouseButtonPress, QPointF(20.0, 20.0),
                                       QPointF(20.0, 20.0), Qt::ForwardButton,
                                       Qt::ForwardButton, Qt::NoModifier);
    QCoreApplication::sendEvent(canvas_, &forwardCollectionEvent);
    if (!waitForPendingLoads(5000) || !sourceSession_->currentEntryPath().isEmpty() ||
        !QFileInfo(sourceSession_->currentPath()).absolutePath().endsWith(QStringLiteral("z-folder")) ||
        navigationController_->sequence().count() != 1 ||
        toastMessage->text() !=
            tr("Opened folder: %1").arg(QFileInfo(
                navigationController_->currentCollectionLocation()).fileName())) {
        return fail(6);
    }
    QMouseEvent backCollectionEvent(QEvent::MouseButtonPress, QPointF(20.0, 20.0),
                                    QPointF(20.0, 20.0), Qt::BackButton,
                                    Qt::BackButton, Qt::NoModifier);
    QCoreApplication::sendEvent(canvas_, &backCollectionEvent);
    if (!waitForPendingLoads(5000) ||
        sourceSession_->currentEntryPath() != QStringLiteral("nested/page2.png") ||
        toastMessage->text() !=
            tr("Opened archive: %1").arg(QFileInfo(
                navigationController_->currentCollectionLocation()).fileName())) {
        return fail(7);
    }

    preferences_.rememberCollectionPosition = true;
    navigate(true);
    if (!waitForPendingLoads(5000) ||
        sourceSession_->currentEntryPath() != QStringLiteral("nested/page10.png")) {
        return fail(9);
    }
    navigateCollection(true);
    if (!waitForPendingLoads(5000) || !sourceSession_->currentEntryPath().isEmpty() ||
        !QFileInfo(sourceSession_->currentPath()).absolutePath().endsWith(QStringLiteral("z-folder"))) {
        return fail(10);
    }
    navigateCollection(false);
    if (!waitForPendingLoads(5000) ||
        sourceSession_->currentEntryPath() != QStringLiteral("nested/page10.png")) {
        return fail(16);
    }

    preferences_.rememberCollectionPosition = false;
    navigateCollection(true);
    if (!waitForPendingLoads(5000) || !sourceSession_->currentEntryPath().isEmpty()) {
        return fail(17);
    }
    navigateCollection(false);
    if (!waitForPendingLoads(5000) ||
        sourceSession_->currentEntryPath() != QStringLiteral("nested/page2.png")) {
        return fail(18);
    }

    const QString previousTitle = windowTitle();
    openImage(emptyArchivePath);
    if (!waitForPendingLoads(5000) ||
        sourceSession_->currentEntryPath() != QStringLiteral("nested/page2.png") ||
        windowTitle() != previousTitle ||
        !statusBar()->currentMessage().contains(tr("No supported images in archive"))) {
        return fail(8);
    }

    QTemporaryDir deletionDirectory;
    if (!deletionDirectory.isValid()) {
        return fail(20);
    }
    const QString archiveCopyPath = QDir(deletionDirectory.path()).filePath(
        QStringLiteral("delete-%1").arg(QFileInfo(archivePath).fileName()));
    if (!QFile::copy(archivePath, archiveCopyPath)) {
        return fail(21);
    }
    openImage(archiveCopyPath);
    auto *deleteAction = findChild<QAction *>(QStringLiteral("deleteCurrentFileAction"));
    if (!waitForPendingLoads(5000) || sourceSession_->currentPath() != QFileInfo(archiveCopyPath).absoluteFilePath() ||
        sourceSession_->currentEntryPath().isEmpty() || deleteAction == nullptr) {
        return fail(22);
    }
    bool archiveConfirmationValid = false;
    QTimer::singleShot(0, this, [this, &archiveConfirmationValid, archiveCopyPath] {
        auto *confirmation = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        auto *yesButton = confirmation == nullptr
                              ? nullptr
                              : confirmation->button(QMessageBox::Yes);
        archiveConfirmationValid =
            confirmation != nullptr &&
            confirmation->objectName() == QStringLiteral("deleteCurrentFileConfirmation") &&
            confirmation->text().contains(QFileInfo(archiveCopyPath).absoluteFilePath()) &&
            confirmation->text().contains(tr("entire archive"), Qt::CaseInsensitive) &&
            yesButton != nullptr;
        if (yesButton != nullptr) {
            yesButton->click();
        } else if (confirmation != nullptr) {
            confirmation->reject();
        }
    });
    deleteAction->trigger();
    if (!archiveConfirmationValid || QFileInfo::exists(archiveCopyPath) ||
        !sourceSession_->currentPath().isEmpty() || canvas_->hasImage()) {
        return fail(23);
    }
    return true;
}

bool MainWindowSmokeTests::archiveSizeLimitSmokeTest(const QString &archivePath, int *failureStep)
{
    const auto everyPageStepLoads = loadEveryPageStep();
    const int previousLimit = preferences_.archiveImageEntryLimitMiB;
    const auto finish = [this, previousLimit](bool result) {
        preferences_.archiveImageEntryLimitMiB = previousLimit;
        applyPreferences();
        return result;
    };
    const auto fail = [this, failureStep](int step) {
        if (failureStep != nullptr) {
            *failureStep = step;
        }
        qWarning().noquote() << "archive size-limit smoke test failed at step" << step
                             << "entry=" << sourceSession_->currentEntryPath()
                             << "warning=" << canvas_->warningOverlayMessage();
        return false;
    };
    if (failureStep != nullptr) {
        *failureStep = 0;
    }

    preferences_.archiveImageEntryLimitMiB = 1;
    applyPreferences();
    openImage(archivePath);
    if (!waitForPendingLoads(10000) ||
        sourceSession_->currentEntryPath() != QStringLiteral("nested/page1.png") || !canvas_->hasImage()) {
        return finish(fail(1));
    }

    navigate(true);
    if (!waitForPendingLoads(10000)) {
        return finish(fail(2));
    }
    if (navigationController_->sequence().currentIndex() != 1) {
        return finish(fail(3));
    }
    if (navigationController_->sequence().currentPage().entryPath != "nested/page2.png") {
        return finish(fail(4));
    }
    if (sourceSession_->currentEntryPath() != QStringLiteral("nested/page1.png") || !canvas_->hasImage()) {
        return finish(fail(5));
    }
    if (!canvas_->warningOverlayMessage().contains(tr("configured size limit"))) {
        return finish(fail(6));
    }

    navigate(true);
    if (!waitForPendingLoads(10000) ||
        sourceSession_->currentEntryPath() != QStringLiteral("nested/page3.png") ||
        !canvas_->warningOverlayMessage().isEmpty() || !canvas_->hasImage()) {
        return finish(fail(7));
    }

    navigate(true);
    if (!waitForPendingLoads(10000) ||
        sourceSession_->currentEntryPath() != QStringLiteral("nested/page3.png") || !canvas_->hasImage() ||
        !canvas_->warningOverlayMessage().contains(tr("Could not open image:"))) {
        return finish(fail(8));
    }

    navigate(true);
    if (!waitForPendingLoads(10000) ||
        sourceSession_->currentEntryPath() != QStringLiteral("nested/page5.png") ||
        !canvas_->warningOverlayMessage().isEmpty() || !canvas_->hasImage()) {
        return finish(fail(9));
    }
    return finish(true);
}
