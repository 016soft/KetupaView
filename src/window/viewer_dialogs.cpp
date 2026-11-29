#include "viewer_dialogs.h"

#include "archive_password_dialog.h"
#include "../i18n/application_language_manager.h"
#include "../preferences/preferences_dialog.h"

#include <ketupaview/archive/archive_password_session.h>

#include <QAbstractButton>
#include <QCoreApplication>
#include <QFileInfo>
#include <QMessageBox>

namespace ketupaview::ui {

bool confirmCurrentFileDeletion(QWidget *parent, const QString &targetPath, bool deletingArchive)
{
    const QString confirmationText = deletingArchive
        ? QCoreApplication::translate(
              "MainWindow",
              "The current image is inside an archive. Delete the entire archive file?\n\n%1")
              .arg(targetPath)
        : QCoreApplication::translate("MainWindow", "Delete this image file?\n\n%1")
              .arg(targetPath);
    QMessageBox confirmation(QMessageBox::Warning,
                             QCoreApplication::translate("MainWindow", "Confirm deletion"),
                             confirmationText, QMessageBox::Yes | QMessageBox::No, parent);
    confirmation.setObjectName(QStringLiteral("deleteCurrentFileConfirmation"));
    confirmation.setDefaultButton(QMessageBox::No);
    confirmation.setEscapeButton(QMessageBox::No);
    if (QAbstractButton *noButton = confirmation.button(QMessageBox::No)) {
        noButton->setFocus(Qt::OtherFocusReason);
    }
    return confirmation.exec() == QMessageBox::Yes;
}

bool promptForArchivePassword(QWidget *parent, const QString &archivePath, bool retry)
{
    ArchivePasswordDialog dialog(QFileInfo(archivePath).fileName(), retry, parent);
    if (dialog.exec() != QDialog::Accepted) {
        return false;
    }
    ketupaview::archive::submitArchivePassword(archivePath, dialog.password(),
                                               dialog.rememberUntilExit(),
                                               dialog.tryOtherArchives());
    return true;
}

std::optional<ViewerPreferences> editPreferences(
    QWidget *parent, const ViewerPreferences &current,
    ketupaview::i18n::ApplicationLanguageManager *languageManager,
    const QString &themeFile, const QString &logFilePath,
    RememberedPositionsAccess rememberedPositions, AutomaticUpdateChecksAccess updateChecks,
    ThumbnailCacheAccess thumbnailCache)
{
    std::optional<ViewerPreferences> accepted;
    {
        // The dialog is destroyed before the language changes, so it never
        // retranslates itself while closing.
        PreferencesDialog dialog(current, parent, themeFile, logFilePath,
                                 std::move(rememberedPositions), std::move(updateChecks),
                                 std::move(thumbnailCache));
        if (dialog.exec() == QDialog::Accepted) {
            accepted = dialog.preferences();
        }
    }
    if (accepted && languageManager != nullptr) {
        const QString effectiveLanguage = languageManager->activate(accepted->language);
        if (accepted->language != QStringLiteral("system") &&
            effectiveLanguage != accepted->language) {
            accepted->language = effectiveLanguage;
        }
    }
    return accepted;
}

} // namespace ketupaview::ui
