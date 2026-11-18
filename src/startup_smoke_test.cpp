#include "main_window.h"
#include "window/source_session.h"

#include "image/image_canvas.h"
#include "image/image_loading_controller.h"
#include "navigation/image_navigation_controller.h"

#include <ketupaview/archive/archive_format.h>

#include <QFileInfo>
#include <QStatusBar>

namespace {

constexpr int kStartupSmokeImageLoadTimeoutMs = 30000;

} // namespace

bool MainWindow::startupSmokeTest(const QString &path, bool expectEmpty,
                                  std::optional<std::size_t> archiveIndex,
                                  const QString &archiveEntryPath)
{
    openImage(path, 0, QStringLiteral("programmatic"), archiveIndex, archiveEntryPath);
    if (expectEmpty) {
        return waitForPendingLoads(kStartupSmokeImageLoadTimeoutMs) &&
               imageLoadingController_->pendingLoadCount() == 0 && !canvas_->hasImage() &&
               statusBar()->currentMessage().startsWith(
                   tr("No supported images in folder: %1").section(QStringLiteral("%1"), 0, 0));
    }
    if (archiveIndex || !archiveEntryPath.isEmpty()) {
        return waitForPendingLoads(kStartupSmokeImageLoadTimeoutMs) && canvas_->hasImage() &&
               sourceSession_->currentPath() == QFileInfo(path).absoluteFilePath() &&
               !sourceSession_->currentEntryPath().isEmpty() &&
               (!archiveEntryPath.isEmpty()
                    ? sourceSession_->currentEntryPath() == archiveEntryPath
                    : navigationController_->sequence().currentIndex() == *archiveIndex);
    }
    if (QFileInfo(path).isFile()) {
        if (ketupaview::archive::isArchiveFormat(
                ketupaview::archive::archiveFormatForPath(path))) {
            return waitForPendingLoads(kStartupSmokeImageLoadTimeoutMs) &&
                   canvas_->hasImage() &&
                   sourceSession_->currentPath() == QFileInfo(path).absoluteFilePath() &&
                   !sourceSession_->currentEntryPath().isEmpty() &&
                   navigationController_->sequence().count() > 0;
        }
        return waitForPendingLoads(kStartupSmokeImageLoadTimeoutMs) && canvas_->hasImage() &&
               sourceSession_->currentPath() == QFileInfo(path).absoluteFilePath() &&
               sourceSession_->currentEntryPath().isEmpty() && navigationController_->sequence().count() == 1;
    }
    if (!waitForPendingLoads(kStartupSmokeImageLoadTimeoutMs) || !canvas_->hasImage() ||
        navigationController_->sequence().count() != 2 ||
        navigationController_->sequence().currentIndex() != 0 ||
        QFileInfo(sourceSession_->currentPath()).fileName() != QStringLiteral("page2.png") ||
        !sourceSession_->currentEntryPath().isEmpty()) {
        return false;
    }
    return true;
}
