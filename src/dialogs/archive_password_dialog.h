#pragma once

#include <QCheckBox>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

class ArchivePasswordDialog final : public QDialog {
public:
    explicit ArchivePasswordDialog(const QString &archiveName, bool previousAttemptFailed,
                                   QWidget *parent = nullptr)
        : QDialog(parent)
    {
        const auto translate = [](const char *text) {
            return QCoreApplication::translate("ArchivePasswordDialog", text);
        };
        setWindowTitle(translate("Archive password"));
        setMinimumWidth(380);

        auto *layout = new QVBoxLayout(this);
        auto *message = new QLabel(
            previousAttemptFailed
                ? translate("The previous password did not unlock this archive. Try another one.")
                : translate("Enter the password for %1.").arg(archiveName), this);
        message->setWordWrap(true);
        layout->addWidget(message);

        passwordEdit_ = new QLineEdit(this);
        passwordEdit_->setEchoMode(QLineEdit::Password);
        passwordEdit_->setPlaceholderText(translate("Password"));
        auto *form = new QFormLayout;
        form->addRow(translate("Password:"), passwordEdit_);
        layout->addLayout(form);

        auto *showPassword = new QCheckBox(translate("Show password"), this);
        layout->addWidget(showPassword);
        connect(showPassword, &QCheckBox::toggled, this, [this](bool visible) {
            passwordEdit_->setEchoMode(visible ? QLineEdit::Normal : QLineEdit::Password);
        });

        remember_ = new QCheckBox(translate("Remember password until the application closes"), this);
        remember_->setChecked(true);
        layout->addWidget(remember_);

        tryOtherArchives_ = new QCheckBox(
            translate("Try this password for following archives"), this);
        tryOtherArchives_->setChecked(true);
        layout->addWidget(tryOtherArchives_);
        connect(remember_, &QCheckBox::toggled, tryOtherArchives_, &QWidget::setEnabled);

        auto *buttons = new QDialogButtonBox(
            QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
        auto *okButton = buttons->button(QDialogButtonBox::Ok);
        okButton->setEnabled(false);
        connect(passwordEdit_, &QLineEdit::textChanged, this,
                [okButton](const QString &text) { okButton->setEnabled(!text.isEmpty()); });
        connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        layout->addWidget(buttons);
        passwordEdit_->setFocus();
    }

    [[nodiscard]] QByteArray password() const { return passwordEdit_->text().toUtf8(); }
    [[nodiscard]] bool rememberUntilExit() const { return remember_->isChecked(); }
    [[nodiscard]] bool tryOtherArchives() const
    {
        return rememberUntilExit() && tryOtherArchives_->isChecked();
    }

private:
    QLineEdit *passwordEdit_ = nullptr;
    QCheckBox *remember_ = nullptr;
    QCheckBox *tryOtherArchives_ = nullptr;
};
