#include "viewer_text.h"

#include "../image/image_source_catalog.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>

namespace ketupaview::ui {

QString viewerWindowTitle(const QString &currentPath, const QString &currentEntryPath,
                          bool showImageInformation)
{
    if (currentPath.isEmpty() || !showImageInformation) {
        return QCoreApplication::translate("MainWindow", "KetupaView");
    }
    if (!currentEntryPath.isEmpty()) {
        return QCoreApplication::translate("MainWindow", "%1 — %2 — KetupaView")
            .arg(QFileInfo(currentEntryPath).fileName(), QFileInfo(currentPath).fileName());
    }
    return QCoreApplication::translate("MainWindow", "%1 — KetupaView")
        .arg(QFileInfo(currentPath).fileName());
}

QString canvasToolTip(const ViewerPreferences &preferences)
{
    if (!preferences.showTooltips) {
        return {};
    }
    if (!preferences.moveWindowByDraggingImage) {
        return QCoreApplication::translate("MainWindow",
                                           "Use the mouse wheel to zoom; drag to pan");
    }
    return preferences.enableImagePanningAfterZoom
        ? QCoreApplication::translate(
              "MainWindow",
              "Use the mouse wheel to zoom; drag to move the window or pan the image after zooming")
        : QCoreApplication::translate("MainWindow",
                                      "Use the mouse wheel to zoom; drag to move the window");
}

QString imageOpenFailureMessage(const QString &error, bool sizeLimitExceeded)
{
    QString warning = QCoreApplication::translate("MainWindow", "Could not open image: %1")
                          .arg(error);
    if (sizeLimitExceeded) {
        warning += QCoreApplication::translate(
            "MainWindow", "\nIncrease the archive image limit in Preferences to open it.");
    }
    return warning;
}

QString collectionOpenedMessage(const QString &collectionLocation, const QString &currentPath,
                                bool archive)
{
    const QString collectionPath = collectionLocation.isEmpty() ? currentPath
                                                                : collectionLocation;
    QString collectionName = QFileInfo(collectionPath).fileName();
    if (collectionName.isEmpty()) {
        collectionName = QDir::toNativeSeparators(QDir::cleanPath(collectionPath));
    }
    return archive
        ? QCoreApplication::translate("MainWindow", "Opened archive: %1").arg(collectionName)
        : QCoreApplication::translate("MainWindow", "Opened folder: %1").arg(collectionName);
}

QString imageDisplayCacheIdentity(const ImageReference &source, bool autoOrientation,
                                  int archiveLimitMiB)
{
    const std::string sourceKey = source.cacheKey();
    QString key = QString::fromUtf8(sourceKey.data(), static_cast<qsizetype>(sourceKey.size()));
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

QString pathAfterDeletion(bool deletingArchive, const ImageSequence &sequence,
                          const std::optional<QString> &nextCollection,
                          const std::optional<QString> &previousCollection)
{
    if (deletingArchive) {
        return nextCollection.value_or(previousCollection.value_or(QString()));
    }
    ImageSequence neighbor = sequence;
    if (!neighbor.next() && !neighbor.previous()) {
        return {};
    }
    return neighbor.hasCurrent() ? fromUtf8Path(neighbor.currentPage().containerPath)
                                 : QString();
}

QString loadingActivityTitle(LoadingActivityKind kind)
{
    switch (kind) {
    case LoadingActivityKind::Image:
        return QCoreApplication::translate("MainWindow", "Loading image…");
    case LoadingActivityKind::VideoExtraction:
        return QCoreApplication::translate("MainWindow", "Extracting video…");
    case LoadingActivityKind::PageList:
        return QCoreApplication::translate("MainWindow", "Loading image list…");
    case LoadingActivityKind::Collection:
        return QCoreApplication::translate("MainWindow", "Opening collection…");
    case LoadingActivityKind::Video:
        return QCoreApplication::translate("MainWindow", "Loading video…");
    case LoadingActivityKind::None:
        break;
    }
    return {};
}

} // namespace ketupaview::ui
