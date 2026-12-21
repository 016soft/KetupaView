#include "main_window_smoke_tests.h"
#include "navigation/source_session.h"

#include "image/image_canvas.h"
#include "image/image_loading_controller.h"
#include "navigation/image_navigation_controller.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStatusBar>
#include <QTextStream>
#include <QTemporaryDir>

bool MainWindowSmokeTests::rarArchiveSmokeTest(const QString &rar3Path, const QString &rar5Path,
                                     const QString &solidRar5Path, const QString &cbrPath,
                                     int *failureStep)
{
    const auto everyPageStepLoads = loadEveryPageStep();
    const auto fail = [this, failureStep](int step) {
        if (failureStep != nullptr) {
            *failureStep = step;
        }
        QTextStream(stderr) << "RAR/CBR smoke test failed at step " << step
                            << " archive=" << sourceSession_->currentPath()
                            << " entry=" << sourceSession_->currentEntryPath()
                            << " status=" << statusBar()->currentMessage() << Qt::endl;
        return false;
    };
    if (failureStep != nullptr) {
        *failureStep = 0;
    }

    const QStringList filters = supportedNameFilters();
    if (filters.join(QLatin1Char('\n')).contains(QStringLiteral("*.rar *.cbr")) == false) {
        return fail(1);
    }

    openImage(rar3Path);
    if (!waitForPendingLoads(10000) || sourceSession_->currentEntryPath() != QStringLiteral("nested/page2.png") ||
        navigationController_->sequence().count() != 2 ||
        canvas_->currentImage().pixelColor(0, 0) != QColor(20, 60, 220)) {
        return fail(2);
    }
    navigate(true);
    if (!waitForPendingLoads(10000) || sourceSession_->currentEntryPath() != QStringLiteral("nested/page10.png") ||
        canvas_->currentImage().pixelColor(0, 0) != QColor(220, 30, 40)) {
        return fail(3);
    }
    navigate(false);
    if (!waitForPendingLoads(10000) || sourceSession_->currentEntryPath() != QStringLiteral("nested/page2.png")) {
        return fail(4);
    }

    openImage(rar5Path);
    const bool rar5Loaded = waitForPendingLoads(10000);
    const QColor rar5Pixel = canvas_->currentImage().pixelColor(0, 0);
    if (!rar5Loaded || sourceSession_->currentEntryPath() != QStringLiteral("nested/page2.png") ||
        navigationController_->sequence().count() != 3 || rar5Pixel != QColor(20, 60, 220)) {
        QTextStream(stderr) << "RAR5 UI state loaded=" << rar5Loaded
                            << " entry=" << sourceSession_->currentEntryPath()
                            << " pages=" << navigationController_->sequence().count()
                            << " pixel=" << rar5Pixel.name()
                            << " warning=" << canvas_->warningOverlayMessage()
                            << " status=" << statusBar()->currentMessage() << Qt::endl;
        return fail(5);
    }
    navigate(true);
    if (!waitForPendingLoads(10000) || sourceSession_->currentEntryPath() != QStringLiteral("nested/page10.png")) {
        return fail(6);
    }
    navigate(true);
    if (!waitForPendingLoads(10000) || sourceSession_->currentEntryPath() != QStringLiteral("日本語/雪.png") ||
        canvas_->currentImage().pixelColor(0, 0) != QColor(170, 50, 190)) {
        return fail(7);
    }

    openImage(solidRar5Path);
    if (!waitForPendingLoads(10000) || sourceSession_->currentEntryPath() != QStringLiteral("nested/page2.png") ||
        navigationController_->sequence().count() != 3) {
        return fail(8);
    }
    navigate(true);
    if (!waitForPendingLoads(10000) || sourceSession_->currentEntryPath() != QStringLiteral("nested/page10.png")) {
        return fail(9);
    }
    navigate(false);
    if (!waitForPendingLoads(10000) || sourceSession_->currentEntryPath() != QStringLiteral("nested/page2.png")) {
        return fail(10);
    }

    const int previousLimit = preferences_.archiveImageEntryLimitMiB;
    preferences_.archiveImageEntryLimitMiB = 1;
    applyPreferences();
    openImage(cbrPath);
    if (!waitForPendingLoads(10000) || sourceSession_->currentEntryPath() != QStringLiteral("nested/page1.png") ||
        navigationController_->sequence().count() != 6) {
        preferences_.archiveImageEntryLimitMiB = previousLimit;
        applyPreferences();
        return fail(11);
    }
    navigate(true);
    const auto &sequenceAfterOversize = navigationController_->sequence();
    if (!waitForPendingLoads(10000) || sequenceAfterOversize.currentIndex() != 1 ||
        sequenceAfterOversize.currentPage().entryPath != "nested/page2.png" ||
        sourceSession_->currentEntryPath() != QStringLiteral("nested/page1.png") || !canvas_->hasImage() ||
        !canvas_->warningOverlayMessage().contains(tr("configured size limit"))) {
        preferences_.archiveImageEntryLimitMiB = previousLimit;
        applyPreferences();
        return fail(12);
    }
    navigate(true);
    if (!waitForPendingLoads(10000) || sourceSession_->currentEntryPath() != QStringLiteral("nested/page3.png") ||
        !canvas_->warningOverlayMessage().isEmpty() ||
        canvas_->currentImage().pixelColor(0, 0) != QColor(30, 190, 70)) {
        preferences_.archiveImageEntryLimitMiB = previousLimit;
        applyPreferences();
        return fail(13);
    }
    auto prefetched = navigationController_->sequence();
    if (!prefetched.next() ||
        imageLoadingController_->cachedImage(prefetched.currentPage(), preferences_.autoOrientation) ==
            nullptr) {
        preferences_.archiveImageEntryLimitMiB = previousLimit;
        applyPreferences();
        return fail(14);
    }
    navigate(true);
    if (!waitForPendingLoads(10000) || sourceSession_->currentEntryPath() != QStringLiteral("nested/page10.png")) {
        preferences_.archiveImageEntryLimitMiB = previousLimit;
        applyPreferences();
        return fail(15);
    }
    navigate(true);
    if (!waitForPendingLoads(10000) ||
        sourceSession_->currentEntryPath() != QStringLiteral("nested/page10.png") || !canvas_->hasImage() ||
        !canvas_->warningOverlayMessage().contains(tr("Could not open image:"))) {
        preferences_.archiveImageEntryLimitMiB = previousLimit;
        applyPreferences();
        return fail(16);
    }
    navigate(true);
    if (!waitForPendingLoads(10000) || sourceSession_->currentEntryPath() != QStringLiteral("日本語/雪.png") ||
        !canvas_->warningOverlayMessage().isEmpty()) {
        preferences_.archiveImageEntryLimitMiB = previousLimit;
        applyPreferences();
        return fail(17);
    }
    preferences_.archiveImageEntryLimitMiB = previousLimit;
    applyPreferences();

    QTemporaryDir cliSettings;
    if (!cliSettings.isValid()) {
        return fail(18);
    }
    QString viewerName = QStringLiteral("ketupaview");
#if defined(Q_OS_WIN)
    viewerName += QStringLiteral(".exe");
#endif
    const QString viewerPath = QDir(QCoreApplication::applicationDirPath()).filePath(viewerName);
    if (!QFileInfo(viewerPath).isFile() ||
        QFileInfo(viewerPath).canonicalFilePath() ==
            QFileInfo(QCoreApplication::applicationFilePath()).canonicalFilePath()) {
        return fail(19);
    }
    const auto runCli = [&viewerPath, &cliSettings](const QStringList &arguments) {
        QProcess process;
        process.setProgram(viewerPath);
        process.setArguments(arguments);
        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        environment.insert(QStringLiteral("KETUPAVIEW_TEST_CLI_PROBE"), QStringLiteral("1"));
        environment.insert(QStringLiteral("KETUPAVIEW_TEST_CLI_EXPECT_EMPTY"), QStringLiteral("0"));
        environment.insert(QStringLiteral("KETUPAVIEW_TEST_SETTINGS_ROOT"), cliSettings.path());
        process.setProcessEnvironment(environment);
        process.start();
        if (!process.waitForStarted(5000) || !process.waitForFinished(30000)) {
            process.kill();
            process.waitForFinished();
            return false;
        }
        return process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
    };
    if (!runCli({cbrPath}) ||
        !runCli({QStringLiteral("--archive-index"), QStringLiteral("1"), rar3Path}) ||
        !runCli({QStringLiteral("--archive-entry"), QStringLiteral("nested/page10.png"),
                 cbrPath})) {
        return fail(20);
    }

    QTemporaryDir rememberedSettings;
    if (!rememberedSettings.isValid()) {
        return fail(21);
    }
    const QString settingsFile = rememberedSettings.filePath(QStringLiteral("ketupaview.ini"));
    {
        MainWindow rememberingWindow(nullptr, settingsFile);
        rememberingWindow.preferences_.rememberCollectionPosition = true;
        rememberingWindow.applyPreferences();
        rememberingWindow.openImage(cbrPath);
        if (!rememberingWindow.waitForPendingLoads(10000)) {
            return fail(22);
        }
        for (int index = 0; index < 3; ++index) {
            rememberingWindow.navigationCommands_->navigatePage(true);
            if (!rememberingWindow.waitForPendingLoads(10000)) {
                return fail(23);
            }
        }
        if (rememberingWindow.sourceSession_->currentEntryPath() != QStringLiteral("nested/page10.png")) {
            return fail(24);
        }
        rememberingWindow.savePreferences();
    }
    MainWindow restoredWindow(nullptr, settingsFile);
    restoredWindow.openImage(cbrPath);
    if (!restoredWindow.waitForPendingLoads(10000) ||
        restoredWindow.sourceSession_->currentEntryPath() != QStringLiteral("nested/page10.png")) {
        return fail(25);
    }

    QTemporaryDir collectionDirectory;
    if (!collectionDirectory.isValid()) {
        return fail(28);
    }
    const QString neighboringRar = collectionDirectory.filePath(QStringLiteral("01-rar.rar"));
    const QString neighboringCbr = collectionDirectory.filePath(QStringLiteral("02-comic.cbr"));
    if (!QFile::copy(rar3Path, neighboringRar) || !QFile::copy(cbrPath, neighboringCbr)) {
        return fail(29);
    }
    MainWindow collectionWindow(
        nullptr, collectionDirectory.filePath(QStringLiteral("collection-settings.ini")));
    collectionWindow.openImage(neighboringRar);
    if (!collectionWindow.waitForPendingLoads(10000)) {
        return fail(30);
    }
    QElapsedTimer switchTimer;
    switchTimer.start();
    collectionWindow.navigationCommands_->navigateCollection(true);
    if (!collectionWindow.waitForPendingLoads(10000) ||
        QFileInfo(collectionWindow.sourceSession_->currentPath()).fileName() != QStringLiteral("02-comic.cbr")) {
        return fail(31);
    }
    QTextStream(stdout) << "RAR_UI_PERF collection_rar_to_cbr_ns="
                        << switchTimer.nsecsElapsed() << Qt::endl;
    switchTimer.restart();
    collectionWindow.navigationCommands_->navigateCollection(false);
    if (!collectionWindow.waitForPendingLoads(10000) ||
        QFileInfo(collectionWindow.sourceSession_->currentPath()).fileName() != QStringLiteral("01-rar.rar")) {
        return fail(32);
    }
    QTextStream(stdout) << "RAR_UI_PERF collection_cbr_to_rar_ns="
                        << switchTimer.nsecsElapsed() << Qt::endl;

    if (!dragDropSmokeTest(rar3Path, QStringLiteral("nested/page2.png"))) {
        return fail(33);
    }
    if (!dragDropSmokeTest(cbrPath, QStringLiteral("nested/page1.png"))) {
        return fail(34);
    }
    return true;
}
