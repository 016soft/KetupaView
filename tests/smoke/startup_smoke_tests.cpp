#include "main_window.h"
#include "image/image_canvas.h"
#include <ketupaview/archive/archive_format.h>
#include "image/image_loading_controller.h"
#include "navigation/image_navigation_controller.h"
#include "window/title_bar_button.h"
#include "window/window_chrome.h"

#include <QAction>
#include <QCoreApplication>
#include <QDir>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QImage>
#include <QLabel>
#include <QLayout>
#include <QMenu>
#include <QMenuBar>
#include <QMimeData>
#include <QStatusBar>
#include <QToolButton>
#include <QUrl>

namespace {

constexpr int kStartupSmokeImageLoadTimeoutMs = 30000;

} // namespace

bool MainWindow::smokeTest() const
{
    const QLayout *titleLayout = windowChrome_->titleBar() == nullptr ? nullptr : windowChrome_->titleBar()->layout();
    const QImage iconSource(QStringLiteral(":/icons/ketupaview.png"));
    const QLabel *titleIcon = windowChrome_->titleBar() == nullptr
                                  ? nullptr
                                  : windowChrome_->titleBar()->findChild<QLabel *>(
                                      QStringLiteral("ketupaviewWindowIcon"));
    const QMenu *helpMenu = windowChrome_->menuBar() == nullptr
                                ? nullptr
                                : windowChrome_->menuBar()->findChild<QMenu *>(
                                      QStringLiteral("helpMenu"));
    const QAction *checkForUpdatesAction =
        findChild<QAction *>(QStringLiteral("checkForUpdatesAction"));
    const QAction *aboutAction = findChild<QAction *>(QStringLiteral("aboutAction"));
    const auto hasVisibleGlyph = [](QToolButton *button) {
        if (button == nullptr) {
            return false;
        }
        const QImage image = button->grab().toImage();
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                if (image.pixelColor(x, y).alpha() != 0) {
                    return true;
                }
            }
        }
        return false;
    };
    return windowTitle() == QStringLiteral("KetupaView") && canvas_ != nullptr &&
           iconSource.size() == QSize(2048, 2048) && titleIcon != nullptr &&
           !titleIcon->pixmap(Qt::ReturnByValue).isNull() &&
           centralWidget() == windowChrome_->centralContainer() && canvas_->parentWidget() == windowChrome_->centralContainer() &&
           windowChrome_->menuBar() != nullptr && windowChrome_->titleBar() != nullptr && !canvas_->hasImage() &&
           !windowIcon().isNull() && windowChrome_->minimizeButton() != nullptr && windowChrome_->maximizeButton() != nullptr &&
           windowChrome_->fullscreenButton() != nullptr && windowChrome_->closeButton() != nullptr &&
            titleLayout != nullptr && titleLayout->indexOf(windowChrome_->fullscreenButton()) <
                                         titleLayout->indexOf(windowChrome_->maximizeButton()) &&
            titleLayout->indexOf(windowChrome_->maximizeButton()) <
                titleLayout->indexOf(windowChrome_->minimizeButton()) &&
            titleLayout->indexOf(windowChrome_->minimizeButton()) <
                titleLayout->indexOf(windowChrome_->closeButton()) &&
            static_cast<const ketupaview::ui::TitleBarButton *>(
                windowChrome_->fullscreenButton())->glyph() ==
                ketupaview::ui::TitleBarGlyph::Fullscreen &&
            static_cast<const ketupaview::ui::TitleBarButton *>(
                windowChrome_->maximizeButton())->glyph() ==
                ketupaview::ui::TitleBarGlyph::Maximize &&
            static_cast<const ketupaview::ui::TitleBarButton *>(
                windowChrome_->minimizeButton())->glyph() ==
                ketupaview::ui::TitleBarGlyph::Minimize &&
            static_cast<const ketupaview::ui::TitleBarButton *>(
                windowChrome_->closeButton())->glyph() ==
                ketupaview::ui::TitleBarGlyph::Close &&
            hasVisibleGlyph(windowChrome_->fullscreenButton()) &&
            hasVisibleGlyph(windowChrome_->maximizeButton()) &&
            hasVisibleGlyph(windowChrome_->minimizeButton()) &&
            hasVisibleGlyph(windowChrome_->closeButton()) &&
            windowChrome_->titleBar()->styleSheet().contains(QStringLiteral("border-radius: 0px")) &&
            findChild<QAction *>(QStringLiteral("exitAction")) != nullptr &&
            helpMenu != nullptr && helpMenu->actions().size() == 2 &&
            checkForUpdatesAction != nullptr && !checkForUpdatesAction->isEnabled() &&
            aboutAction != nullptr;
}

bool MainWindow::startupSmokeTest(const QString &path, bool expectEmpty,
                                  std::optional<std::size_t> archiveIndex,
                                  const QString &archiveEntryPath)
{
    openImage(path, 0, QStringLiteral("programmatic"), archiveIndex, archiveEntryPath);
    if (expectEmpty) {
        return waitForPendingLoads(kStartupSmokeImageLoadTimeoutMs) &&
               imageLoadingController_->pendingLoadCount() == 0 && !canvas_->hasImage() &&
               statusBar()->currentMessage().contains(tr("No supported images in folder"));
    }
    if (archiveIndex || !archiveEntryPath.isEmpty()) {
        return waitForPendingLoads(kStartupSmokeImageLoadTimeoutMs) && canvas_->hasImage() &&
               currentPath_ == QFileInfo(path).absoluteFilePath() &&
               !currentEntryPath_.isEmpty() &&
               (!archiveEntryPath.isEmpty()
                    ? currentEntryPath_ == archiveEntryPath
                    : navigationController_->sequence().currentIndex() == *archiveIndex);
    }
    if (QFileInfo(path).isFile()) {
        if (ketupaview::archive::isArchiveFormat(
                ketupaview::archive::archiveFormatForPath(path))) {
            return waitForPendingLoads(kStartupSmokeImageLoadTimeoutMs) &&
                   canvas_->hasImage() &&
                   currentPath_ == QFileInfo(path).absoluteFilePath() &&
                   !currentEntryPath_.isEmpty() &&
                   navigationController_->sequence().count() > 0;
        }
        return waitForPendingLoads(kStartupSmokeImageLoadTimeoutMs) && canvas_->hasImage() &&
               currentPath_ == QFileInfo(path).absoluteFilePath() &&
               currentEntryPath_.isEmpty() && navigationController_->sequence().count() == 1;
    }
    if (!waitForPendingLoads(kStartupSmokeImageLoadTimeoutMs) || !canvas_->hasImage() ||
        navigationController_->sequence().count() != 2 ||
        navigationController_->sequence().currentIndex() != 0 ||
        QFileInfo(currentPath_).fileName() != QStringLiteral("page2.png") ||
        !currentEntryPath_.isEmpty()) {
        return false;
    }
    return true;
}

bool MainWindow::dragDropSmokeTest(const QString &path, const QString &expectedEntryPath)
{
    const QString absolutePath = QFileInfo(path).absoluteFilePath();
    const auto dropOn = [this, &absolutePath, &expectedEntryPath](QWidget *target) {
        QMimeData mimeData;
        mimeData.setUrls({QUrl(QStringLiteral("https://example.invalid/ignored.png")),
                          QUrl::fromLocalFile(absolutePath)});

        QDragEnterEvent enter(QPoint(20, 20), Qt::CopyAction, &mimeData, Qt::LeftButton,
                              Qt::NoModifier);
        QCoreApplication::sendEvent(target, &enter);
        if (!enter.isAccepted()) {
            return false;
        }
        QDragMoveEvent move(QPoint(20, 20), Qt::CopyAction, &mimeData, Qt::LeftButton,
                            Qt::NoModifier);
        QCoreApplication::sendEvent(target, &move);
        if (!move.isAccepted()) {
            return false;
        }
        QDropEvent drop(QPointF(20, 20), Qt::CopyAction, &mimeData, Qt::LeftButton,
                        Qt::NoModifier);
        QCoreApplication::sendEvent(target, &drop);
        return drop.isAccepted() && waitForPendingLoads(5000) && canvas_->hasImage() &&
               currentPath_ == absolutePath && currentEntryPath_ == expectedEntryPath;
    };

    return dropOn(canvas_) && dropOn(this);
}
