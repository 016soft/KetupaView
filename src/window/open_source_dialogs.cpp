#include "open_source_dialogs.h"

#include <ketupaview/archive/archive_format.h>

#include <QCoreApplication>
#include <QFileDialog>
#include <QFileInfo>

namespace ketupaview::ui {

QStringList imageOpenNameFilters(const QStringList &imageExtensions, bool archivesAvailable)
{
    QStringList patterns;
    for (const QString &extension : imageExtensions) {
        patterns.append(QStringLiteral("*.") + extension);
    }
    patterns.removeDuplicates();
    patterns.sort(Qt::CaseInsensitive);
    QStringList filters;

    QStringList allSupportedPatterns = patterns;
    if (archivesAvailable) {
        allSupportedPatterns.append(ketupaview::archive::archiveNamePatterns());
        allSupportedPatterns.sort(Qt::CaseInsensitive);
    }
    if (!allSupportedPatterns.isEmpty()) {
        filters.append(QCoreApplication::translate("MainWindow", "All supported (%1)")
                           .arg(allSupportedPatterns.join(QLatin1Char(' '))));
    }
    if (!patterns.isEmpty()) {
        filters.append(QCoreApplication::translate("MainWindow", "Supported images (%1)")
                           .arg(patterns.join(QLatin1Char(' '))));
    }
    if (archivesAvailable) {
        // Kept literal because it is a translation key; it must list the
        // same suffixes as ketupaview::archive::ArchiveExtensions.
        filters.append(QCoreApplication::translate(
            "MainWindow", "ZIP / CBZ / 7z / RAR / CBR archives (*.zip *.cbz *.7z *.rar *.cbr)"));
    }
    return filters;
}

QString openDialogStartDirectory(const QString &currentPath, const QString &lastDirectory)
{
    return currentPath.isEmpty() ? lastDirectory : QFileInfo(currentPath).absolutePath();
}

QString askForImageFile(QWidget *parent, const QString &startDirectory,
                        const QStringList &nameFilters)
{
    const QString allFiles = QCoreApplication::translate("MainWindow", "All files (*)");
    const QString filter = nameFilters.isEmpty()
                               ? allFiles
                               : nameFilters.join(QStringLiteral(";;")) + QStringLiteral(";;") +
                                     allFiles;
    return QFileDialog::getOpenFileName(
        parent, QCoreApplication::translate("MainWindow", "Open image"), startDirectory, filter);
}

QString askForImageFolder(QWidget *parent, const QString &startDirectory)
{
    return QFileDialog::getExistingDirectory(
        parent, QCoreApplication::translate("MainWindow", "Open image folder"), startDirectory,
        QFileDialog::ShowDirsOnly);
}

} // namespace ketupaview::ui
