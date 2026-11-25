#include "update_dialogs.h"

#include <QCheckBox>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QMessageBox>
#include <QPushButton>

namespace ketupaview::update {
namespace {

QCheckBox *addAutomaticChecksBox(QMessageBox &box, bool checked)
{
    auto *checkBox = new QCheckBox(QCoreApplication::translate("UpdateDialogs", "Check for updates automatically"), &box);
    checkBox->setObjectName(QStringLiteral("updateAutomaticChecks"));
    checkBox->setChecked(checked);
    box.setCheckBox(checkBox);
    return checkBox;
}

} // namespace

OfferChoice askAboutUpdate(QWidget *parent, const UpdateOffer &offer, const OfferOptions &options,
                           bool *automaticChecks)
{
    QMessageBox box(parent);
    box.setObjectName(QStringLiteral("updateOfferDialog"));
    box.setIcon(QMessageBox::Information);
    box.setWindowTitle(QCoreApplication::translate("UpdateDialogs", "Update available"));
    box.setText(QCoreApplication::translate("UpdateDialogs", "KetupaView %1 is available. You have version %2.")
                    .arg(offer.release.version.toString(),
                         QCoreApplication::applicationVersion()));
    QString details;
    if (options.canInstall) {
        details = QCoreApplication::translate("UpdateDialogs", "KetupaView will download the new version, close, update itself "
                            "and start again.");
        if (options.needsAdministrator) {
            details += QLatin1Char(' ') +
                       QCoreApplication::translate("UpdateDialogs", "Windows will ask for administrator permission, because "
                                 "KetupaView is installed for all users.");
        }
    } else {
        details = QCoreApplication::translate("UpdateDialogs", "Download the new version from the KetupaView website.");
    }
    box.setInformativeText(details);
    if (!offer.release.notes.isEmpty()) {
        box.setDetailedText(offer.release.notes);
    }
    QCheckBox *checkBox =
        options.showAutomaticChecks ? addAutomaticChecksBox(box, *automaticChecks) : nullptr;

    QPushButton *install = nullptr;
    QPushButton *downloadPage = nullptr;
    if (options.canInstall) {
        install = box.addButton(QCoreApplication::translate("UpdateDialogs", "Install and restart"), QMessageBox::AcceptRole);
        install->setObjectName(QStringLiteral("updateInstallButton"));
    } else {
        downloadPage = box.addButton(QCoreApplication::translate("UpdateDialogs", "Open download page"), QMessageBox::AcceptRole);
        downloadPage->setObjectName(QStringLiteral("updateDownloadPageButton"));
    }
    QPushButton *skip = box.addButton(QCoreApplication::translate("UpdateDialogs", "Skip this version"), QMessageBox::DestructiveRole);
    skip->setObjectName(QStringLiteral("updateSkipButton"));
    QPushButton *later = box.addButton(QCoreApplication::translate("UpdateDialogs", "Later"), QMessageBox::RejectRole);
    later->setObjectName(QStringLiteral("updateLaterButton"));
    box.setDefaultButton(install != nullptr ? install : downloadPage);
    box.setEscapeButton(later);
    box.exec();

    if (checkBox != nullptr) {
        *automaticChecks = checkBox->isChecked();
    }
    if (box.clickedButton() == install && install != nullptr) {
        return OfferChoice::Install;
    }
    if (box.clickedButton() == downloadPage && downloadPage != nullptr) {
        return OfferChoice::OpenDownloadPage;
    }
    if (box.clickedButton() == skip) {
        return OfferChoice::SkipVersion;
    }
    return OfferChoice::Later;
}

void showUpToDate(QWidget *parent, bool showAutomaticChecks, bool *automaticChecks)
{
    QMessageBox box(parent);
    box.setObjectName(QStringLiteral("updateUpToDateDialog"));
    box.setIcon(QMessageBox::Information);
    box.setWindowTitle(QCoreApplication::translate("UpdateDialogs", "No update available"));
    box.setText(QCoreApplication::translate("UpdateDialogs", "You are using the newest version of KetupaView (%1).")
                    .arg(QCoreApplication::applicationVersion()));
    QCheckBox *checkBox =
        showAutomaticChecks ? addAutomaticChecksBox(box, *automaticChecks) : nullptr;
    box.setStandardButtons(QMessageBox::Ok);
    box.exec();
    if (checkBox != nullptr) {
        *automaticChecks = checkBox->isChecked();
    }
}

void showNoPublishedRelease(QWidget *parent)
{
    QMessageBox box(parent);
    box.setObjectName(QStringLiteral("updateNoReleaseDialog"));
    box.setIcon(QMessageBox::Information);
    box.setWindowTitle(QCoreApplication::translate("UpdateDialogs", "No update available"));
    box.setText(QCoreApplication::translate("UpdateDialogs", "No published KetupaView release was found."));
    box.setStandardButtons(QMessageBox::Ok);
    box.exec();
}

void showUpdateError(QWidget *parent, const QString &title, const QString &message)
{
    QMessageBox box(parent);
    box.setObjectName(QStringLiteral("updateErrorDialog"));
    box.setIcon(QMessageBox::Warning);
    box.setWindowTitle(title);
    box.setText(message);
    box.setInformativeText(
        QCoreApplication::translate("UpdateDialogs", "You can also download the newest version from the KetupaView website."));
    QPushButton *downloadPage =
        box.addButton(QCoreApplication::translate("UpdateDialogs", "Open download page"), QMessageBox::ActionRole);
    box.addButton(QMessageBox::Close);
    box.exec();
    if (box.clickedButton() == downloadPage) {
        QDesktopServices::openUrl(DownloadPageUrl);
    }
}

FailedUpdateChoice showFailedUpdate(QWidget *parent, const PendingUpdate &pending,
                                    bool installerAvailable)
{
    QMessageBox box(parent);
    box.setObjectName(QStringLiteral("updateFailedDialog"));
    box.setIcon(QMessageBox::Warning);
    box.setWindowTitle(QCoreApplication::translate("UpdateDialogs", "Update not completed"));
    box.setText(QCoreApplication::translate("UpdateDialogs", "The update to KetupaView %1 did not complete. Version %2 is still "
                          "installed and works as before.")
                    .arg(pending.toVersion, pending.fromVersion));
    QString details = QCoreApplication::translate("UpdateDialogs", "You can run the downloaded installer with its usual window, "
                                "or download the new version from the KetupaView website.");
    if (QFileInfo::exists(pending.logPath)) {
        details += QStringLiteral("\n\n") + QCoreApplication::translate("UpdateDialogs", "Installer log: %1")
                                                .arg(QDir::toNativeSeparators(pending.logPath));
    }
    box.setInformativeText(details);
    QPushButton *runInstaller = nullptr;
    if (installerAvailable) {
        runInstaller = box.addButton(QCoreApplication::translate("UpdateDialogs", "Run installer"), QMessageBox::AcceptRole);
        runInstaller->setObjectName(QStringLiteral("updateRunInstallerButton"));
    }
    QPushButton *openLog = nullptr;
    if (QFileInfo::exists(pending.logPath)) {
        openLog = box.addButton(QCoreApplication::translate("UpdateDialogs", "Open log"), QMessageBox::ActionRole);
    }
    QPushButton *downloadPage =
        box.addButton(QCoreApplication::translate("UpdateDialogs", "Open download page"), QMessageBox::ActionRole);
    box.addButton(QMessageBox::Close);
    // "Open log" keeps the box open so the user can decide afterwards.
    if (openLog != nullptr) {
        openLog->disconnect();
        QObject::connect(openLog, &QPushButton::clicked, &box, [&pending] {
            QDesktopServices::openUrl(QUrl::fromLocalFile(pending.logPath));
        });
    }
    box.exec();
    if (box.clickedButton() == downloadPage) {
        QDesktopServices::openUrl(DownloadPageUrl);
    }
    if (runInstaller != nullptr && box.clickedButton() == runInstaller) {
        return FailedUpdateChoice::RunInstaller;
    }
    return FailedUpdateChoice::Close;
}

} // namespace ketupaview::update
