#include "general_preferences_page.h"

#include "core/supported_languages.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QPushButton>
#include <QSpinBox>

namespace {

void selectData(QComboBox *combo, const QVariant &data)
{
    combo->setCurrentIndex(combo->findData(data));
}

QComboBox *createBoundaryCombo(const QString &stop, const QString &wrap, QWidget *page)
{
    auto *combo = new QComboBox(page);
    combo->addItem(stop, static_cast<int>(ketupaview::NavigationBoundary::Stop));
    combo->addItem(wrap, static_cast<int>(ketupaview::NavigationBoundary::Wrap));
    return combo;
}

} // namespace

GeneralPreferencesPage::GeneralPreferencesPage(const ketupaview::ViewerPreferences &preferences,
                                               RememberedPositionsAccess rememberedPositions,
                                               AutomaticUpdateChecksAccess updateChecks,
                                               QWidget *parent)
    : QWidget(parent)
    , updateChecks_(std::move(updateChecks))
{
    auto *form = new QFormLayout(this);
    form->setLabelAlignment(Qt::AlignLeft);
    rememberDirectory_ = new QCheckBox(tr("Remember the last opened directory"), this);
    rememberCollectionPosition_ = new QCheckBox(
        tr("Remember the last image when switching folders or archives"), this);
    rememberCollectionPosition_->setObjectName(QStringLiteral("rememberCollectionPosition"));
    rememberCollectionPosition_->setToolTip(
        tr("When revisiting a folder or archive, reopen the image you last viewed there."));
    rememberCollectionPosition_->setChecked(preferences.rememberCollectionPosition);
    // Created after the check box holds the stored value: turning it off
    // later offers to forget the remembered positions.
    rememberedPositions_ = new RememberedPositionsControls(
        rememberCollectionPosition_, preferences.rememberedPositionLimit,
        std::move(rememberedPositions), this);
    alwaysOnTop_ = new QCheckBox(tr("Keep KetupaView above other windows"), this);
    language_ = new QComboBox(this);
    language_->setObjectName(QStringLiteral("languageCombo"));
    language_->addItem(tr("System default"), QStringLiteral("system"));
    for (const ketupaview::SupportedLanguage &language : ketupaview::SupportedLanguages) {
        language_->addItem(language.code == ketupaview::SourceLanguageCode
                               ? tr("English")
                               : language.nativeName.toString(),
                           language.code.toString());
    }
    escapeBehavior_ = new QComboBox(this);
    escapeBehavior_->addItem(tr("Exit fullscreen"),
                             static_cast<int>(ketupaview::EscapeBehavior::ExitFullscreen));
    escapeBehavior_->addItem(tr("Close the window"),
                             static_cast<int>(ketupaview::EscapeBehavior::CloseWindow));
    escapeBehavior_->addItem(tr("Do nothing"),
                             static_cast<int>(ketupaview::EscapeBehavior::DoNothing));
    folderPageBoundary_ = createBoundaryCombo(tr("Stop at the first/last image"),
                                              tr("Wrap to the opposite image"), this);
    folderPageBoundary_->setObjectName(QStringLiteral("folderPageBoundary"));
    archivePageBoundary_ = createBoundaryCombo(tr("Stop at the first/last archive page"),
                                               tr("Wrap within the archive"), this);
    archivePageBoundary_->setObjectName(QStringLiteral("archivePageBoundary"));
    collectionBoundary_ = createBoundaryCombo(tr("Stop at the first/last collection"),
                                              tr("Wrap to the opposite collection"), this);
    collectionBoundary_->setObjectName(QStringLiteral("collectionBoundary"));

    form->addRow(rememberDirectory_);
    form->addRow(rememberCollectionPosition_);
    form->addRow(tr("Remembered folders and archives"), rememberedPositions_->limitBox());
    form->addRow(rememberedPositions_->clearButton());
    form->addRow(alwaysOnTop_);
    form->addRow(tr("Language"), language_);
    form->addRow(tr("Escape key"), escapeBehavior_);
    form->addRow(tr("Folder image boundary"), folderPageBoundary_);
    form->addRow(tr("Archive page boundary"), archivePageBoundary_);
    form->addRow(tr("First/last folder/archive"), collectionBoundary_);
    if (updateChecks_.available()) {
        automaticUpdateChecks_ = new QCheckBox(tr("Check for updates automatically"), this);
        automaticUpdateChecks_->setObjectName(QStringLiteral("automaticUpdateChecks"));
        automaticUpdateChecks_->setToolTip(
            tr("Once a day, look for a newer KetupaView release. Nothing is installed "
               "without asking. Help > Check for updates works either way."));
        automaticUpdateChecks_->setChecked(updateChecks_.enabled());
        form->addRow(automaticUpdateChecks_);
    }
    setPreferences(preferences);
}

void GeneralPreferencesPage::setPreferences(const ketupaview::ViewerPreferences &preferences)
{
    rememberDirectory_->setChecked(preferences.rememberLastDirectory);
    rememberCollectionPosition_->setChecked(preferences.rememberCollectionPosition);
    rememberedPositions_->setLimit(preferences.rememberedPositionLimit);
    alwaysOnTop_->setChecked(preferences.alwaysOnTop);
    selectData(language_, preferences.language);
    selectData(escapeBehavior_, static_cast<int>(preferences.escapeBehavior));
    selectData(folderPageBoundary_, static_cast<int>(preferences.folderPageBoundary));
    selectData(archivePageBoundary_, static_cast<int>(preferences.archivePageBoundary));
    selectData(collectionBoundary_, static_cast<int>(preferences.collectionBoundary));
}

void GeneralPreferencesPage::applyTo(ketupaview::ViewerPreferences &preferences) const
{
    preferences.rememberLastDirectory = rememberDirectory_->isChecked();
    preferences.rememberCollectionPosition = rememberCollectionPosition_->isChecked();
    preferences.rememberedPositionLimit = rememberedPositions_->limit();
    preferences.alwaysOnTop = alwaysOnTop_->isChecked();
    preferences.language = language_->currentData().toString();
    preferences.escapeBehavior =
        static_cast<ketupaview::EscapeBehavior>(escapeBehavior_->currentData().toInt());
    preferences.folderPageBoundary =
        static_cast<ketupaview::NavigationBoundary>(folderPageBoundary_->currentData().toInt());
    preferences.archivePageBoundary =
        static_cast<ketupaview::NavigationBoundary>(archivePageBoundary_->currentData().toInt());
    preferences.collectionBoundary =
        static_cast<ketupaview::NavigationBoundary>(collectionBoundary_->currentData().toInt());
}

void GeneralPreferencesPage::restoreDefaults()
{
    setPreferences(ketupaview::ViewerPreferences::defaults());
    if (automaticUpdateChecks_ != nullptr) {
        automaticUpdateChecks_->setChecked(true);
    }
}

void GeneralPreferencesPage::saveUpdateCheckChoice() const
{
    if (automaticUpdateChecks_ != nullptr) {
        updateChecks_.setEnabled(automaticUpdateChecks_->isChecked());
    }
}
