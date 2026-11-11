#include "main_window_smoke_tests.h"
#include "image/image_canvas.h"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileInfo>
#include <QImage>
#include <QThread>

bool MainWindowSmokeTests::animationPlaybackSmokeTest(const QString &imagePath,
                                           const QString &archivePath,
                                           const QString &archiveEntryPath)
{
    const auto renderedCenterColor = [this] {
        QImage rendered(canvas_->size(), QImage::Format_ARGB32_Premultiplied);
        rendered.fill(Qt::transparent);
        canvas_->render(&rendered);
        return rendered.pixelColor(rendered.width() / 2, rendered.height() / 2);
    };
    const auto animationChangesFrame = [this, &renderedCenterColor] {
        const QColor firstColor = renderedCenterColor();
        if (!firstColor.isValid()) {
            return false;
        }
        QElapsedTimer timer;
        timer.start();
        while (timer.elapsed() < 1500) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
            if (renderedCenterColor() != firstColor) {
                return true;
            }
            QThread::msleep(2);
        }
        return false;
    };

    openImage(imagePath);
    if (!waitForPendingLoads(5000) || currentPath_ != QFileInfo(imagePath).absoluteFilePath() ||
        !currentEntryPath_.isEmpty() || !animationChangesFrame()) {
        return false;
    }

    openImage(archivePath, 0, QStringLiteral("smoke_test"), std::nullopt,
              archiveEntryPath);
    return waitForPendingLoads(5000) &&
           currentPath_ == QFileInfo(archivePath).absoluteFilePath() &&
           currentEntryPath_ == archiveEntryPath &&
           animationChangesFrame();
}
