#include "i18n/application_language_manager.h"
#include "i18n/system_text.h"
#include "app/main_window.h"
#include "dialogs/archive_password_dialog.h"
#include "preferences/preferences_dialog.h"
#include "preferences/preferences_page_navigator.h"
#include "core/supported_languages.h"
#include "core/viewer_preferences.h"
#include "core/version.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QKeySequence>
#include <QLabel>
#include <QLayout>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QTabWidget>
#include <QTimer>
#include <QToolButton>
#include <QTranslator>

#include <array>
#include <iostream>

namespace {

bool check(bool condition, const char *description)
{
    if (!condition) {
        std::cerr << "FAIL: " << description << '\n';
        return false;
    }
    std::cout << "PASS: " << description << std::endl;
    return true;
}

bool chooseLanguageAndPress(MainWindow &window, const QString &language,
                            QDialogButtonBox::StandardButton button)
{
    QTimer::singleShot(0, [&window, language, button] {
        auto *dialog = window.findChild<PreferencesDialog *>(
            QStringLiteral("ketupaviewPreferencesDialog"));
        if (dialog == nullptr) {
            return;
        }
        auto *combo = dialog->findChild<QComboBox *>(QStringLiteral("languageCombo"));
        auto *buttons = dialog->findChild<QDialogButtonBox *>();
        if (combo == nullptr || buttons == nullptr) {
            return;
        }
        const int index = combo->findData(language);
        if (index < 0) {
            return;
        }
        combo->setCurrentIndex(index);
        if (QPushButton *buttonWidget = buttons->button(button)) {
            buttonWidget->click();
        }
    });
    QAction *preferences = window.findChild<QAction *>(QStringLiteral("preferencesAction"));
    if (preferences == nullptr) {
        return false;
    }
    preferences->trigger();
    return true;
}

bool reopenPreferencesAndCancel(MainWindow &window, const QString &expectedTitle,
                                const QString &expectedGeneralTab)
{
    bool localized = false;
    QTimer::singleShot(0, [&window, &localized, expectedTitle, expectedGeneralTab] {
        auto *dialog = window.findChild<PreferencesDialog *>(
            QStringLiteral("ketupaviewPreferencesDialog"));
        if (dialog == nullptr) {
            return;
        }
        auto *tabs = dialog->findChild<PreferencesPageNavigator *>(QStringLiteral("preferencesPages"));
        auto *buttons = dialog->findChild<QDialogButtonBox *>();
        localized = tabs != nullptr && buttons != nullptr &&
                    dialog->windowTitle() == expectedTitle &&
                    tabs->pageTitle(0) == expectedGeneralTab;
        if (buttons != nullptr) {
            buttons->button(QDialogButtonBox::Cancel)->click();
        }
    });
    QAction *preferences = window.findChild<QAction *>(QStringLiteral("preferencesAction"));
    if (preferences == nullptr) {
        return false;
    }
    preferences->trigger();
    return localized;
}

// Every text of the archive password dialog, first attempt and retry.
QStringList passwordDialogTexts()
{
    QStringList texts;
    for (const bool retry : {false, true}) {
        const ArchivePasswordDialog dialog(QStringLiteral("example.zip"), retry);
        texts.append(dialog.windowTitle());
        for (const auto *label : dialog.findChildren<QLabel *>()) {
            texts.append(label->text());
        }
        for (const auto *checkBox : dialog.findChildren<QCheckBox *>()) {
            texts.append(checkBox->text());
        }
    }
    return texts;
}

// "Password:" alone is the same word in Italian, so only phrases are compared.
bool everyPhraseDiffers(const QStringList &texts, const QStringList &english)
{
    if (texts.size() != english.size()) {
        return false;
    }
    for (qsizetype index = 0; index < texts.size(); ++index) {
        if (english.at(index).contains(QLatin1Char(' ')) && texts.at(index) == english.at(index)) {
            return false;
        }
    }
    return true;
}

} // namespace

int main(int argc, char **argv)
{
    QApplication application(argc, argv);
    QCoreApplication::setApplicationVersion(QStringLiteral(KETUPAVIEW_VERSION_STRING));
    bool ok = true;
    const std::array<QString, 4> languages{QStringLiteral("hu"), QStringLiteral("ja"),
                                           QStringLiteral("de"), QStringLiteral("it")};
    const std::array<QString, 4> fileMenuTexts{QStringLiteral("&Fájl"),
                                               QStringLiteral("ファイル(&F)"),
                                               QStringLiteral("&Datei"),
                                               QStringLiteral("&File")};
    const std::array<QString, 4> mouseInputTexts{QStringLiteral("Bal gomb"),
                                                 QStringLiteral("左ボタン"),
                                                 QStringLiteral("Linke Maustaste"),
                                                 QStringLiteral("Pulsante sinistro")};
    const std::array<QString, 4> pluralTexts{QStringLiteral("Diavetítés: 2 másodperc"),
                                             QStringLiteral("スライドショー: 2 秒"),
                                             QStringLiteral("Diashow: 2 Sekunden"),
                                              QStringLiteral("Presentazione: 2 secondi")};
    const std::array<QString, 4> integrationTabTexts{
        QStringLiteral("Operációs rendszer integráció"), QStringLiteral("OS統合"),
        QStringLiteral("Betriebssystemintegration"), QStringLiteral("Integrazione sistema operativo")};
    const std::array<QString, 4> integrationGroupTexts{
        QStringLiteral("Képek, CBZ és CBR"), QStringLiteral("画像、CBZ、CBR"),
        QStringLiteral("Bilder, CBZ und CBR"), QStringLiteral("Immagini, CBZ e CBR")};
    const std::array<QString, 4> versionTexts{
        QStringLiteral("Verzió: %1"), QStringLiteral("バージョン: %1"),
        QStringLiteral("Version: %1"), QStringLiteral("Versione: %1")};

    const QStringList englishPasswordDialog = passwordDialogTexts();
    {
        ketupaview::i18n::ApplicationLanguageManager manager(&application);
        for (std::size_t index = 0; index < languages.size(); ++index) {
            const QString language = languages[index];
            ok &= check(manager.activate(language) == language,
                        "each embedded language catalog loads");
            ok &= check(QCoreApplication::translate("MainWindow", "&File") ==
                            fileMenuTexts[index],
                        "embedded menu translation is applied");
            ok &= check(QCoreApplication::translate("AboutDialog", "Version: %1")
                            .arg(QCoreApplication::applicationVersion()) ==
                            versionTexts[index].arg(QStringLiteral(KETUPAVIEW_VERSION_STRING)),
                        "About version label translates while preserving the project version");
            ok &= check(QCoreApplication::translate("ViewerPreferences", "Left button") ==
                            mouseInputTexts[index],
                        "preferences action and mouse-input strings are translated");
            ok &= check(QCoreApplication::translate("PreferencesDialog", "OS Integration") ==
                            integrationTabTexts[index] &&
                        QCoreApplication::translate("OsIntegrationPage", "Images, CBZ and CBR") ==
                            integrationGroupTexts[index] &&
                        QCoreApplication::translate("OsIntegration", "Registration conflict") !=
                            QStringLiteral("Registration conflict"),
                        "OS integration Preferences and status strings use the selected catalog");
            ok &= check(QCoreApplication::translate(
                            "ArchiveErrors", "Archive has too many entries") !=
                            QStringLiteral("Archive has too many entries"),
                        "archive backend errors use the selected application language");
            ok &= check(QCoreApplication::translate(
                            "AboutDialog",
                            "This program is distributed in the hope that it will be useful, "
                            "but WITHOUT ANY WARRANTY; without even the implied warranty of "
                            "MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.") !=
                                QStringLiteral("This program is distributed in the hope that it "
                                               "will be useful, but WITHOUT ANY WARRANTY; without "
                                               "even the implied warranty of MERCHANTABILITY or "
                                               "FITNESS FOR A PARTICULAR PURPOSE."),
                        "the About dialog's licence and warranty text is translated");
            ok &= check(QCoreApplication::translate("ketupaview::ui::QtVideoPlayer",
                                                    "The video could not be played.") !=
                                QStringLiteral("The video could not be played.") &&
                            QCoreApplication::translate("ArchiveErrors",
                                                        "Archive reading was cancelled") !=
                                QStringLiteral("Archive reading was cancelled") &&
                            QCoreApplication::translate("ArchiveErrors",
                                                        "the password is missing or wrong") !=
                                QStringLiteral("the password is missing or wrong"),
                        "video module, archive header and archive failure strings are in the "
                        "catalog");
            ok &= check(everyPhraseDiffers(passwordDialogTexts(), englishPasswordDialog),
                        "the archive password dialog is translated");
            ok &= check(ketupaview::i18n::translateFor(language, "OsIntegration",
                                                       "KetupaView image viewer") ==
                            QCoreApplication::translate("OsIntegration",
                                                        "KetupaView image viewer") &&
                            ketupaview::i18n::translateFor(language, "OsIntegration",
                                                           "KetupaView image viewer") !=
                                QStringLiteral("KetupaView image viewer"),
                        "OS text is looked up in each language's catalog directly");
            ok &= check(QCoreApplication::translate(
                            "ViewerPreferences", "Slideshow: %n second(s)", nullptr, 2) ==
                            pluralTexts[index],
                        "each locale uses its compiled plural form");
            QTranslator resourceCheck;
            ok &= check(resourceCheck.load(
                            ketupaview::i18n::ApplicationLanguageManager::catalogResourcePath(
                                language)),
                        "compiled catalog is present in the application resource");
        }

        // Desktop entries carry every translation; the source language is
        // English and is never listed.
        const auto commentTranslations = ketupaview::i18n::translationsOf(
            "OsIntegration", "Image viewer with folder and archive navigation");
        bool everyLanguageListed = commentTranslations.size() == languages.size();
        for (const auto &translation : commentTranslations) {
            everyLanguageListed = everyLanguageListed && translation.language != QStringLiteral("en") &&
                                  !translation.text.isEmpty();
        }
        ok &= check(everyLanguageListed &&
                        ketupaview::i18n::translateFor(QStringLiteral("en"), "OsIntegration",
                                                       "KetupaView image viewer") ==
                            QStringLiteral("KetupaView image viewer"),
                    "desktop entry text lists each translated language once");
        ok &= check(ketupaview::i18n::ApplicationLanguageManager::systemLanguage(
                        {QStringLiteral("fr-FR"), QStringLiteral("de-AT")}) ==
                        QStringLiteral("de"),
                    "system language matching accepts regional variants in preference order");
        ok &= check(ketupaview::i18n::ApplicationLanguageManager::systemLanguage(
                        {QStringLiteral("ja-JP")}) == QStringLiteral("ja"),
                    "Japanese regional system language selects the Japanese catalog");
        ok &= check(ketupaview::i18n::ApplicationLanguageManager::systemLanguage(
                        {QStringLiteral("fr-FR"), QStringLiteral("zh-Hans")}) ==
                        QStringLiteral("en"),
                    "unsupported system languages fall back to English");
        ok &= check(ketupaview::i18n::ApplicationLanguageManager::normalizedLanguage(
                        QStringLiteral("not-a-language")) == QStringLiteral("system"),
                    "unknown saved language codes normalize to system mode");

        // The shared language table must match the CMake translation list and
        // every entry must have an embedded catalog.
        QStringList tableLanguages;
        bool everyCatalogEmbedded = true;
        for (const ketupaview::SupportedLanguage &supported : ketupaview::SupportedLanguages) {
            const QString code = supported.code.toString();
            if (supported.code != ketupaview::SourceLanguageCode) {
                tableLanguages.append(code);
            }
            QTranslator catalog;
            everyCatalogEmbedded &= catalog.load(
                ketupaview::i18n::ApplicationLanguageManager::catalogResourcePath(code));
            everyCatalogEmbedded &=
                ketupaview::i18n::ApplicationLanguageManager::normalizedLanguage(
                    code.toUpper()) == code;
        }
        ok &= check(tableLanguages == QStringLiteral(KETUPAVIEW_TRANSLATED_LANGUAGES)
                                          .split(QLatin1Char(',')),
                    "supported-language table matches CMake I18N_TRANSLATED_LANGUAGES");
        ok &= check(everyCatalogEmbedded,
                    "every supported language has an embedded catalog and normalizes");

        (void)manager.activate(QStringLiteral("en"));
        const QString englishPlural = QCoreApplication::translate(
            "ViewerPreferences", "Slideshow: %n second(s)", nullptr, 2);
        ok &= check(englishPlural == QStringLiteral("Slideshow: 2 seconds"),
                    "English catalog supplies the correct plural form");
        ok &= check(QCoreApplication::translate("ViewerPreferences", "Left button") ==
                        QStringLiteral("Left button"),
                    "switching back to English removes the previous locale translator");
        (void)manager.activate(QStringLiteral("ja"));
        const QString japanesePlural = QCoreApplication::translate(
            "ViewerPreferences", "Slideshow: %n second(s)", nullptr, 2);
        ok &= check(!japanesePlural.contains(QStringLiteral("second")) &&
                        japanesePlural.contains(QStringLiteral("2")),
                    "Japanese catalog substitutes the plural count without English wording");
    }

    {
        QTemporaryDir invalidCatalogs;
        QFile corruptCatalog(invalidCatalogs.filePath(QStringLiteral("ketupaview_de.qm")));
        ok &= check(corruptCatalog.open(QIODevice::WriteOnly),
                    "temporary corrupt catalog fixture can be created");
        corruptCatalog.write("not a Qt translation catalog");
        corruptCatalog.close();
        QFile englishResource(
            ketupaview::i18n::ApplicationLanguageManager::catalogResourcePath(
                QStringLiteral("en")));
        QFile englishCopy(invalidCatalogs.filePath(QStringLiteral("ketupaview_en.qm")));
        ok &= check(englishResource.open(QIODevice::ReadOnly) &&
                        englishCopy.open(QIODevice::WriteOnly) &&
                        englishCopy.write(englishResource.readAll()) > 0,
                    "valid English plural catalog can be used as a fallback fixture");
        englishCopy.close();
        ketupaview::i18n::ApplicationLanguageManager missingManager(
            &application, invalidCatalogs.path());
        ok &= check(missingManager.activate(QStringLiteral("de")) == QStringLiteral("en"),
                    "missing or corrupt catalogs fall back to the embedded English catalog");
        ok &= check(QCoreApplication::translate("ViewerPreferences",
                                                "Slideshow: %n second(s)", nullptr, 2) ==
                        QStringLiteral("Slideshow: 2 seconds"),
                    "English fallback translator supplies plural forms");
    }

    QTemporaryDir settingsDirectory;
    if (!settingsDirectory.isValid()) {
        return 1;
    }
    const QString settingsPath = settingsDirectory.filePath(QStringLiteral("ketupaview.ini"));
    {
        QSettings settings(settingsPath, QSettings::IniFormat);
        settings.setValue(ketupaview::generalSettingsKey(u"language"), QStringLiteral("en"));
        settings.sync();
    }

    ketupaview::i18n::ApplicationLanguageManager manager(&application);
    (void)manager.activate(QStringLiteral("en"));
    MainWindow window(nullptr, settingsPath, &manager);
    window.show();
    application.processEvents();
    QMenu *fileMenu = window.findChild<QMenu *>(QStringLiteral("fileMenu"));
    QMenu *helpMenu = window.findChild<QMenu *>(QStringLiteral("helpMenu"));
    QAction *openAction = window.findChild<QAction *>(QStringLiteral("openImageAction"));
    QAction *preferencesAction = window.findChild<QAction *>(QStringLiteral("preferencesAction"));
    QAction *checkForUpdatesAction =
        window.findChild<QAction *>(QStringLiteral("checkForUpdatesAction"));
    QAction *aboutAction = window.findChild<QAction *>(QStringLiteral("aboutAction"));
    QToolButton *mediaOpenImage =
        window.findChild<QToolButton *>(QStringLiteral("mediaOpenImageButton"));
    ok &= check(fileMenu != nullptr && openAction != nullptr && preferencesAction != nullptr &&
                    mediaOpenImage != nullptr && helpMenu != nullptr &&
                    checkForUpdatesAction != nullptr && aboutAction != nullptr,
                "main window exposes its menu actions and media controls");
    if (fileMenu == nullptr || openAction == nullptr || preferencesAction == nullptr ||
        mediaOpenImage == nullptr || helpMenu == nullptr || checkForUpdatesAction == nullptr ||
        aboutAction == nullptr) {
        return 1;
    }
    ok &= check(helpMenu->actions().size() == 2 &&
                    helpMenu->actions().front() == checkForUpdatesAction &&
                    checkForUpdatesAction->isEnabled(),
                "Help contains Check for updates and the About action");

    // Shortcuts are applied by QAction objectName, so every command ID in the
    // shared table must name an action that exists in the main window.
    QStringList commandsWithoutAction;
    for (const QString &commandId : ketupaview::keyboardCommandIds()) {
        if (window.findChild<QAction *>(commandId) == nullptr) {
            commandsWithoutAction.append(commandId);
        }
    }
    ok &= check(commandsWithoutAction.isEmpty(),
                "every keyboard command ID matches a main-window QAction");

    bool aboutDialogContentCorrect = false;
    bool aboutDialogSizeBounded = false;
    QTimer::singleShot(0, [&window, &aboutDialogContentCorrect, &aboutDialogSizeBounded] {
        QDialog *dialog = window.findChild<QDialog *>(QStringLiteral("ketupaviewAboutDialog"));
        if (dialog == nullptr) {
            return;
        }
        // The minimum must fit all wrapped text; the maximum stays close to it
        // and the dialog offers no maximize button.
        const QSize minimum = dialog->minimumSize();
        const QSize maximum = dialog->maximumSize();
        aboutDialogSizeBounded =
            dialog->layout() != nullptr && minimum.width() >= 480 &&
            minimum.height() >= dialog->layout()->totalHeightForWidth(minimum.width()) &&
            maximum.width() >= minimum.width() && maximum.width() <= 640 &&
            maximum.height() >= minimum.height() &&
            maximum.height() <= minimum.height() + 120 &&
            dialog->width() >= minimum.width() && dialog->width() <= maximum.width() &&
            dialog->height() >= minimum.height() && dialog->height() <= maximum.height() &&
            !dialog->windowFlags().testFlag(Qt::WindowMaximizeButtonHint);
        const QLabel *logo = dialog->findChild<QLabel *>(QStringLiteral("aboutLogoLabel"));
        const QLabel *version =
            dialog->findChild<QLabel *>(QStringLiteral("aboutVersionLabel"));
        const QLabel *buildTime =
            dialog->findChild<QLabel *>(QStringLiteral("aboutBuildTimeLabel"));
        const QLabel *homepage =
            dialog->findChild<QLabel *>(QStringLiteral("aboutHomepageLabel"));
        const QLabel *license =
            dialog->findChild<QLabel *>(QStringLiteral("aboutLicenseModelLabel"));
        const QLabel *licenseLink =
            dialog->findChild<QLabel *>(QStringLiteral("aboutLicenseLink"));
        const QLabel *warranty =
            dialog->findChild<QLabel *>(QStringLiteral("aboutWarrantyLabel"));
        aboutDialogContentCorrect =
            logo != nullptr && !logo->pixmap(Qt::ReturnByValue).isNull() &&
            version != nullptr &&
            version->text() ==
                QStringLiteral("Version: %1").arg(QStringLiteral(KETUPAVIEW_VERSION_STRING)) &&
            buildTime != nullptr && buildTime->text().startsWith(QStringLiteral("Build time: ")) &&
            homepage != nullptr && homepage->text().contains(QStringLiteral("https://ketupaview.com")) &&
            license != nullptr && license->text().contains(QStringLiteral("GPL-3.0-only")) &&
            licenseLink != nullptr &&
            licenseLink->text().contains(QStringLiteral("https://www.gnu.org/licenses/gpl-3.0.html")) &&
            warranty != nullptr &&
            warranty->text() == QStringLiteral(
                "This program is distributed in the hope that it will be useful, but WITHOUT "
                "ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS "
                "FOR A PARTICULAR PURPOSE.");
        dialog->accept();
    });
    aboutAction->trigger();
    ok &= check(aboutDialogContentCorrect,
                "About dialog shows the logo, homepage, GPL model, warranty, project version, and build time");
    ok &= check(aboutDialogSizeBounded,
                "About dialog has a content-fitting minimum, a small maximum, and no maximize button");
    const QKeySequence originalShortcut = openAction->shortcut();
    const QList<QAction *> originalActions = fileMenu->actions();
    (void)manager.activate(QStringLiteral("de"));
    application.processEvents();
    ok &= check(fileMenu->title() == QStringLiteral("&Datei"),
                "live language change retranslates the existing menu");
    ok &= check(helpMenu->title() == QStringLiteral("&Hilfe"),
                "live language change retranslates the Help menu");
    ok &= check(mediaOpenImage->accessibleName() == QStringLiteral("Bild öffnen"),
                "live language change retranslates existing accessibility labels");
    QMessageBox qtStandardDialog(QMessageBox::Question, QStringLiteral("Question"),
                                 QStringLiteral("Continue?"),
                                 QMessageBox::Yes | QMessageBox::No, &window);
    QString yesText = qtStandardDialog.button(QMessageBox::Yes)->text();
    QString noText = qtStandardDialog.button(QMessageBox::No)->text();
    yesText.remove(QLatin1Char('&'));
    noText.remove(QLatin1Char('&'));
    ok &= check(QCoreApplication::translate("QPlatformTheme", "&Yes") == QStringLiteral("&Ja") &&
                    yesText == QStringLiteral("Ja") && noText == QStringLiteral("Nein"),
                "merged Qt standard-widget translations are available with embedded catalogs");
    ok &= check(openAction->shortcut() == originalShortcut &&
                    fileMenu->actions() == originalActions,
                "language changes preserve action identity, order, and shortcuts");

    ok &= check(chooseLanguageAndPress(window, QStringLiteral("hu"),
                                        QDialogButtonBox::Ok),
                "Preferences dialog accepts a selected language");
    application.processEvents();
    ok &= check(manager.effectiveLanguage() == QStringLiteral("hu") &&
                    fileMenu->title() == QStringLiteral("&Fájl") &&
                    window.statusBar()->currentMessage() ==
                        QStringLiteral("A kezdéshez nyisson meg egy képet"),
                "pressing OK applies the new UI language immediately");
    QSettings savedSettings(settingsPath, QSettings::IniFormat);
    ok &= check(savedSettings.value(ketupaview::generalSettingsKey(u"language")).toString() ==
                    QStringLiteral("hu"),
                "language changes persist the stable language code");
    ok &= check(reopenPreferencesAndCancel(window, QStringLiteral("Beállítások"),
                                            QStringLiteral("Általános")),
                "reopened Preferences uses the newly selected language");

    ok &= check(chooseLanguageAndPress(window, QStringLiteral("ja"),
                                        QDialogButtonBox::Cancel),
                "Preferences dialog can be cancelled after editing language");
    ok &= check(manager.effectiveLanguage() == QStringLiteral("hu") &&
                    savedSettings.value(ketupaview::generalSettingsKey(u"language")).toString() ==
                        QStringLiteral("hu"),
                "Cancel leaves the active and persisted languages unchanged");

    window.close();
    return ok ? 0 : 2;
}
