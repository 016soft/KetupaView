#include "flatpak_update_dialog.h"

#include <QCheckBox>
#include <QClipboard>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace ketupaview::update {

QString flatpakUpdateCommands(const Version &version, bool systemInstallation)
{
    const QString asset = releaseAssetName(PackageKind::LinuxFlatpak, version);
    // Not /tmp: another user could have placed a file of that name there.
    const QString file = QStringLiteral("~/") + asset;
    return QStringLiteral("curl -fL -o %1 https://github.com/016soft/KetupaView/releases/download/v%2/%3 &&\n"
                          "flatpak install %4 %1 &&\n"
                          "rm %1")
        .arg(file, version.toString(), asset,
             systemInstallation ? QStringLiteral("--system") : QStringLiteral("--user"));
}

OfferChoice askAboutFlatpakUpdate(QWidget *parent, const UpdateOffer &offer,
                                  bool systemInstallation, bool *automaticChecks)
{
    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("flatpakUpdateDialog"));
    dialog.setWindowTitle(QCoreApplication::translate("UpdateDialogs", "Update available"));
    auto *layout = new QVBoxLayout(&dialog);

    auto *title = new QLabel(
        QCoreApplication::translate("UpdateDialogs", "KetupaView %1 is available. You have version %2.")
            .arg(offer.release.version.toString(), QCoreApplication::applicationVersion()),
        &dialog);
    layout->addWidget(title);
    auto *instructions = new QLabel(
        QCoreApplication::translate("FlatpakUpdateDialog",
                                    "To update the Flatpak, run these commands in a terminal. Then close "
                                    "KetupaView and start it again."),
        &dialog);
    instructions->setWordWrap(true);
    layout->addWidget(instructions);

    const QString commandText = flatpakUpdateCommands(offer.release.version, systemInstallation);
    auto *commands = new QPlainTextEdit(commandText, &dialog);
    commands->setObjectName(QStringLiteral("flatpakUpdateCommands"));
    commands->setAccessibleName(
        QCoreApplication::translate("FlatpakUpdateDialog", "Update commands"));
    commands->setReadOnly(true);
    commands->setTabChangesFocus(true);
    commands->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    const QFontMetrics metrics(commands->font());
    commands->setMinimumWidth(metrics.averageCharWidth() * 72);
    // The download address wraps: room for the three commands without scrolling.
    commands->setFixedHeight(metrics.lineSpacing() * 7);
    layout->addWidget(commands);

    if (!offer.release.notes.isEmpty() && offer.release.pageUrl.scheme() == QStringLiteral("https")) {
        auto *notes = new QLabel(
            QStringLiteral("<a href=\"%1\">%2</a>")
                .arg(QString::fromLatin1(offer.release.pageUrl.toEncoded()).toHtmlEscaped(),
                     QCoreApplication::translate("FlatpakUpdateDialog", "Release notes").toHtmlEscaped()),
            &dialog);
        notes->setOpenExternalLinks(true);
        layout->addWidget(notes);
    }
    auto *checks = new QCheckBox(
        QCoreApplication::translate("UpdateDialogs", "Check for updates automatically"), &dialog);
    checks->setObjectName(QStringLiteral("updateAutomaticChecks"));
    checks->setChecked(*automaticChecks);
    layout->addWidget(checks);

    OfferChoice choice = OfferChoice::Later;
    auto *buttons = new QDialogButtonBox(&dialog);
    const auto addButton = [&](const char *name, const QString &text, QDialogButtonBox::ButtonRole role) {
        QPushButton *button = buttons->addButton(text, role);
        button->setObjectName(QLatin1String(name));
        return button;
    };
    const auto closeWith = [&](QPushButton *button, OfferChoice result) {
        QObject::connect(button, &QPushButton::clicked, &dialog, [&dialog, &choice, result] {
            choice = result;
            dialog.accept();
        });
    };
    QPushButton *copy = addButton(
        "updateCopyCommandsButton",
        QCoreApplication::translate("FlatpakUpdateDialog", "Copy commands"), QDialogButtonBox::ActionRole);
    QObject::connect(copy, &QPushButton::clicked, &dialog, [copy, commandText] {
        QGuiApplication::clipboard()->setText(commandText);
        copy->setText(QCoreApplication::translate("FlatpakUpdateDialog", "Copied"));
    });
    closeWith(addButton("updateDownloadPageButton",
                        QCoreApplication::translate("UpdateDialogs", "Open download page"),
                        QDialogButtonBox::ActionRole),
              OfferChoice::OpenDownloadPage);
    closeWith(addButton("updateSkipButton",
                        QCoreApplication::translate("UpdateDialogs", "Skip this version"),
                        QDialogButtonBox::DestructiveRole),
              OfferChoice::SkipVersion);
    closeWith(addButton("updateLaterButton", QCoreApplication::translate("UpdateDialogs", "Later"),
                        QDialogButtonBox::RejectRole),
              OfferChoice::Later);
    copy->setDefault(true);
    copy->setFocus();
    layout->addWidget(buttons);

    dialog.exec();
    *automaticChecks = checks->isChecked();
    return choice;
}

} // namespace ketupaview::update
