#include "main_window.h"
#include "image/image_canvas.h"
#include "navigation/image_navigation_controller.h"
#include <ketupaview/archive/archive_backend.h>
#include <QCoreApplication>
#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QMessageBox>
#include <QMouseEvent>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QTimer>

bool MainWindow::archiveSmokeTest(const QString &archivePath, const QString &emptyArchivePath,
                                  int *failureStep)
{
    if (!ketupaview::archive::isAvailable()) {
        return false;
    }
    const auto fail = [this, failureStep](int step) {
        if (failureStep != nullptr) {
            *failureStep = step;
        }
        qWarning().noquote() << "archive smoke test failed at step" << step
                             << "archive=" << currentPath_
                             << "entry=" << currentEntryPath_
                             << "status=" << statusBar()->currentMessage();
        return false;
    };
    if (failureStep != nullptr) {
        *failureStep = 0;
    }
    auto *toastMessage = findChild<QLabel *>(QStringLiteral("toastNotificationMessage"));
    if (toastMessage == nullptr) {
        return fail(19);
    }
    openImage(archivePath);
    if (!waitForPendingLoads(5000)) {
        return fail(11);
    }
    if (currentPath_ != QFileInfo(archivePath).absoluteFilePath()) {
        return fail(12);
    }
    if (currentEntryPath_ != QStringLiteral("nested/page2.png")) {
        return fail(13);
    }
    if (navigationController_->sequence().count() != 2) {
        return fail(14);
    }
    if (!canvas_->hasImage()) {
        return fail(15);
    }
    navigate(true);
    if (!waitForPendingLoads(5000) ||
        currentEntryPath_ != QStringLiteral("nested/page10.png")) {
        return fail(2);
    }
    navigate(false);
    if (!waitForPendingLoads(5000) ||
        currentEntryPath_ != QStringLiteral("nested/page2.png")) {
        return fail(3);
    }
    preferences_.archivePageBoundary = ketupaview::NavigationBoundary::Wrap;
    navigate(false);
    if (!waitForPendingLoads(5000) ||
        currentEntryPath_ != QStringLiteral("nested/page10.png")) {
        return fail(4);
    }
    preferences_.archivePageBoundary = ketupaview::NavigationBoundary::Stop;
    navigate(true);
    if (currentEntryPath_ != QStringLiteral("nested/page10.png")) {
        return fail(5);
    }

    preferences_.mouseActions = ketupaview::ViewerPreferences::defaults().mouseActions;
    canvas_->setMouseActions(preferences_.mouseActions);
    QMouseEvent forwardCollectionEvent(QEvent::MouseButtonPress, QPointF(20.0, 20.0),
                                       QPointF(20.0, 20.0), Qt::ForwardButton,
                                       Qt::ForwardButton, Qt::NoModifier);
    QCoreApplication::sendEvent(canvas_, &forwardCollectionEvent);
    if (!waitForPendingLoads(5000) || !currentEntryPath_.isEmpty() ||
        !QFileInfo(currentPath_).absolutePath().endsWith(QStringLiteral("z-folder")) ||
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
        currentEntryPath_ != QStringLiteral("nested/page2.png") ||
        toastMessage->text() !=
            tr("Opened archive: %1").arg(QFileInfo(
                navigationController_->currentCollectionLocation()).fileName())) {
        return fail(7);
    }

    preferences_.rememberCollectionPosition = true;
    navigate(true);
    if (!waitForPendingLoads(5000) ||
        currentEntryPath_ != QStringLiteral("nested/page10.png")) {
        return fail(9);
    }
    navigateCollection(true);
    if (!waitForPendingLoads(5000) || !currentEntryPath_.isEmpty() ||
        !QFileInfo(currentPath_).absolutePath().endsWith(QStringLiteral("z-folder"))) {
        return fail(10);
    }
    navigateCollection(false);
    if (!waitForPendingLoads(5000) ||
        currentEntryPath_ != QStringLiteral("nested/page10.png")) {
        return fail(16);
    }

    preferences_.rememberCollectionPosition = false;
    navigateCollection(true);
    if (!waitForPendingLoads(5000) || !currentEntryPath_.isEmpty()) {
        return fail(17);
    }
    navigateCollection(false);
    if (!waitForPendingLoads(5000) ||
        currentEntryPath_ != QStringLiteral("nested/page2.png")) {
        return fail(18);
    }

    const QString previousTitle = windowTitle();
    openImage(emptyArchivePath);
    if (!waitForPendingLoads(5000) ||
        currentEntryPath_ != QStringLiteral("nested/page2.png") ||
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
    if (!waitForPendingLoads(5000) || currentPath_ != QFileInfo(archiveCopyPath).absoluteFilePath() ||
        currentEntryPath_.isEmpty() || deleteAction == nullptr) {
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
        !currentPath_.isEmpty() || canvas_->hasImage()) {
        return fail(23);
    }
    return true;
}

bool MainWindow::archiveSizeLimitSmokeTest(const QString &archivePath, int *failureStep)
{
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
                             << "entry=" << currentEntryPath_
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
        currentEntryPath_ != QStringLiteral("nested/page1.png") || !canvas_->hasImage()) {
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
    if (currentEntryPath_ != QStringLiteral("nested/page1.png") || !canvas_->hasImage()) {
        return finish(fail(5));
    }
    if (!canvas_->warningOverlayMessage().contains(tr("configured size limit"))) {
        return finish(fail(6));
    }

    navigate(true);
    if (!waitForPendingLoads(10000) ||
        currentEntryPath_ != QStringLiteral("nested/page3.png") ||
        !canvas_->warningOverlayMessage().isEmpty() || !canvas_->hasImage()) {
        return finish(fail(7));
    }

    navigate(true);
    if (!waitForPendingLoads(10000) ||
        currentEntryPath_ != QStringLiteral("nested/page3.png") || !canvas_->hasImage() ||
        !canvas_->warningOverlayMessage().contains(tr("Could not open image:"))) {
        return finish(fail(8));
    }

    navigate(true);
    if (!waitForPendingLoads(10000) ||
        currentEntryPath_ != QStringLiteral("nested/page5.png") ||
        !canvas_->warningOverlayMessage().isEmpty() || !canvas_->hasImage()) {
        return finish(fail(9));
    }
    return finish(true);
}
