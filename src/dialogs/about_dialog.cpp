#include "about_dialog.h"

#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFont>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QPixmap>
#include <QVBoxLayout>

namespace {

constexpr int AboutDialogMinimumWidth = 480;
constexpr int AboutDialogMaximumWidth = 640;
constexpr int AboutDialogExtraHeight = 80;

QLabel *makeTextLabel(const QString &text, const QString &objectName, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setObjectName(objectName);
    label->setWordWrap(true);
    return label;
}

} // namespace

namespace ketupaview::ui {

void showAboutDialog(QWidget *parent)
{
    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("ketupaviewAboutDialog"));
    dialog.setWindowTitle(QCoreApplication::translate("AboutDialog", "About KetupaView"));
    dialog.setWindowIcon(QIcon(QStringLiteral(":/icons/ketupaview.png")));

    auto *layout = new QVBoxLayout(&dialog);
    auto *identityLayout = new QHBoxLayout;
    auto *logo = new QLabel(&dialog);
    logo->setObjectName(QStringLiteral("aboutLogoLabel"));
    logo->setAccessibleName(QCoreApplication::translate("AboutDialog", "KetupaView logo"));
    logo->setAlignment(Qt::AlignCenter);
    const QPixmap logoPixmap(QStringLiteral(":/icons/ketupaview.png"));
    logo->setPixmap(logoPixmap.scaled(72, 72, Qt::KeepAspectRatio,
                                      Qt::SmoothTransformation));
    identityLayout->addWidget(logo, 0, Qt::AlignTop);

    auto *identityTextLayout = new QVBoxLayout;
    auto *productName = new QLabel(QStringLiteral("KetupaView"), &dialog);
    QFont productFont = productName->font();
    productFont.setBold(true);
    productFont.setPointSize(productFont.pointSize() + 2);
    productName->setFont(productFont);
    identityTextLayout->addWidget(productName);
    identityTextLayout->addWidget(makeTextLabel(
        QCoreApplication::translate("AboutDialog", "Version: %1")
            .arg(QCoreApplication::applicationVersion()),
        QStringLiteral("aboutVersionLabel"), &dialog));
    identityTextLayout->addWidget(makeTextLabel(
        QCoreApplication::translate("AboutDialog", "Build time: %1")
            .arg(QString::fromLatin1(__DATE__ " " __TIME__)),
        QStringLiteral("aboutBuildTimeLabel"), &dialog));

    auto *homepage = new QLabel(
        QStringLiteral("<a href=\"https://ketupaview.com\">https://ketupaview.com</a>"),
        &dialog);
    homepage->setObjectName(QStringLiteral("aboutHomepageLabel"));
    homepage->setOpenExternalLinks(true);
    homepage->setTextInteractionFlags(Qt::TextBrowserInteraction);
    identityTextLayout->addWidget(homepage);
    identityLayout->addLayout(identityTextLayout, 1);
    layout->addLayout(identityLayout);

    layout->addWidget(makeTextLabel(
        QCoreApplication::translate(
            "AboutDialog", "KetupaView is free and open-source software licensed under the GNU "
                           "General Public License version 3 only (GPL-3.0-only)."),
        QStringLiteral("aboutLicenseModelLabel"), &dialog));

    // Only the link text is translated; the licence itself is the English
    // original at gnu.org.
    auto *licenseLink = new QLabel(
        QStringLiteral("<a href=\"https://www.gnu.org/licenses/gpl-3.0.html\">%1</a>")
            .arg(QCoreApplication::translate("AboutDialog",
                                             "GNU General Public License v3 (GPL-3.0-only)")
                     .toHtmlEscaped()),
        &dialog);
    licenseLink->setObjectName(QStringLiteral("aboutLicenseLink"));
    licenseLink->setOpenExternalLinks(true);
    licenseLink->setTextInteractionFlags(Qt::TextBrowserInteraction);
    layout->addWidget(licenseLink);

    auto *warranty = makeTextLabel(
        QCoreApplication::translate(
            "AboutDialog", "This program is distributed in the hope that it will be useful, but "
                           "WITHOUT ANY WARRANTY; without even the implied warranty of "
                           "MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE."),
        QStringLiteral("aboutWarrantyLabel"), &dialog);
    layout->addWidget(warranty);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok, &dialog);
    buttons->setObjectName(QStringLiteral("aboutDialogButtons"));
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    layout->addWidget(buttons);

    // The text wraps, so the height a width needs comes from the layout. The
    // minimum always fits every label; the maximum allows only modest growth,
    // and the dialog cannot be maximized.
    const int minimumHeight = layout->totalHeightForWidth(AboutDialogMinimumWidth);
    dialog.setMinimumSize(AboutDialogMinimumWidth, minimumHeight);
    dialog.setMaximumSize(AboutDialogMaximumWidth, minimumHeight + AboutDialogExtraHeight);
    dialog.setWindowFlag(Qt::WindowMaximizeButtonHint, false);
    dialog.resize(dialog.minimumSize());
    dialog.exec();
}

} // namespace ketupaview::ui
