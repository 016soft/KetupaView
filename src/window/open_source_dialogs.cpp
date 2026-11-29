#include "open_source_dialogs.h"

#include "../platform/document_portal_path.h"

#include <ketupaview/archive/archive_format.h>

#include <QCoreApplication>
#include <QFileDialog>
#include <QFileInfo>

namespace ketupaview::ui {

namespace {

QStringList namePatterns(const QStringList &extensions)
{
    QStringList patterns;
    for (const QString &extension : extensions) {
        patterns.append(QStringLiteral("*.") + extension);
    }
    patterns.removeDuplicates();
    patterns.sort(Qt::CaseInsensitive);
    return patterns;
}

// Qt's own dialog sizes itself to its widest filter label, and the "All
// supported" label lists every pattern (~2600 px wide on the Flatpak).
// Showing only the label names keeps it near 600 px; the patterns still apply.
QFileDialog::Options pickerOptions(ketupaview::FilePickerMode picker,
                                   QFileDialog::Options options = {})
{
    if (usesBuiltInFilePicker(picker)) {
        options |= QFileDialog::DontUseNativeDialog | QFileDialog::HideNameFilterDetails;
    }
    return options;
}

} // namespace

QStringList imageOpenNameFilters(const QStringList &imageExtensions,
                                 const QStringList &videoExtensions, bool archivesAvailable)
{
    const QStringList videoPatterns = namePatterns(videoExtensions);
    QStringList patterns = namePatterns(imageExtensions);
    // PageFormats::extensions includes the video suffixes for discovery.
    patterns.removeIf([&videoPatterns](const QString &pattern) {
        return videoPatterns.contains(pattern);
    });
    QStringList filters;

    QStringList allSupportedPatterns = patterns + videoPatterns;
    allSupportedPatterns.sort(Qt::CaseInsensitive);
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
    if (!videoPatterns.isEmpty()) {
        filters.append(QCoreApplication::translate("MainWindow", "Videos (%1)")
                           .arg(videoPatterns.join(QLatin1Char(' '))));
    }
    if (archivesAvailable) {
        // Kept literal because it is a translation key; it must list the
        // same suffixes as ketupaview::archive::ArchiveExtensions.
        filters.append(QCoreApplication::translate(
            "MainWindow", "ZIP / CBZ / 7z / RAR / CBR archives (*.zip *.cbz *.7z *.rar *.cbr)"));
    }
    return filters;
}

bool usesBuiltInFilePicker(ketupaview::FilePickerMode mode, bool automaticChoosesBuiltIn)
{
    switch (mode) {
    case ketupaview::FilePickerMode::System: return false;
    case ketupaview::FilePickerMode::BuiltIn: return true;
    case ketupaview::FilePickerMode::Automatic: return automaticChoosesBuiltIn;
    }
    return automaticChoosesBuiltIn;
}

bool usesBuiltInFilePicker(ketupaview::FilePickerMode mode)
{
#ifdef Q_OS_LINUX
    // Only Automatic needs the (cached) portal probe.
    return mode == ketupaview::FilePickerMode::Automatic
               ? ketupaview::platform::fileDialogsNeedBuiltInPicker()
               : usesBuiltInFilePicker(mode, false);
#else
    Q_UNUSED(mode)
    return false;
#endif
}

QString openDialogStartDirectory(const QString &currentPath, const QString &lastDirectory)
{
    return currentPath.isEmpty() ? lastDirectory : QFileInfo(currentPath).absolutePath();
}

QString askForImageFile(QWidget *parent, const QString &startDirectory,
                        const QStringList &nameFilters, ketupaview::FilePickerMode picker)
{
    const QString allFiles = QCoreApplication::translate("MainWindow", "All files (*)");
    const QString filter = nameFilters.isEmpty()
                               ? allFiles
                               : nameFilters.join(QStringLiteral(";;")) + QStringLiteral(";;") +
                                     allFiles;
    return QFileDialog::getOpenFileName(
        parent, QCoreApplication::translate("MainWindow", "Open image"), startDirectory, filter,
        nullptr, pickerOptions(picker));
}

QString askForImageFolder(QWidget *parent, const QString &startDirectory,
                          ketupaview::FilePickerMode picker)
{
    return QFileDialog::getExistingDirectory(
        parent, QCoreApplication::translate("MainWindow", "Open image folder"), startDirectory,
        pickerOptions(picker, QFileDialog::ShowDirsOnly));
}

} // namespace ketupaview::ui
