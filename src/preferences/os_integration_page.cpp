#include "os_integration_page.h"

#include <QCheckBox>
#include <QFormLayout>
#include <QLabel>
#include <QVBoxLayout>

#include <algorithm>

using ketupaview::platform::IntegrationFeature;
using ketupaview::platform::IntegrationRequest;
using ketupaview::platform::IntegrationResult;
using ketupaview::platform::IntegrationState;
using ketupaview::platform::IntegrationStatus;

namespace {

std::size_t featureIndex(IntegrationFeature feature)
{
    return static_cast<std::size_t>(feature);
}

} // namespace

OsIntegrationPage::OsIntegrationPage(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("osIntegrationPage"));
    auto *layout = new QVBoxLayout(this);
    auto *form = new QFormLayout;

    auto *associationBlock = new QWidget(this);
    auto *associationLayout = new QVBoxLayout(associationBlock);
    associationLayout->setContentsMargins(0, 0, 0, 0);
    association_ = new QCheckBox(tr("Make KetupaView available for images, CBZ and CBR"), associationBlock);
    association_->setObjectName(QStringLiteral("osIntegrationAssociation"));
    associationStatus_ = new QLabel(associationBlock);
    associationStatus_->setObjectName(QStringLiteral("osIntegrationAssociationStatus"));
    associationStatus_->setWordWrap(true);
    associationLayout->addWidget(association_);
    associationLayout->addWidget(associationStatus_);
    form->addRow(tr("File associations"), associationBlock);

    const auto addGroup = [this, form](const QString &label, const QString &text,
                                      const QString &name, QCheckBox **checkBox,
                                      QLabel **status) {
        auto *block = new QWidget(this);
        auto *row = new QVBoxLayout(block);
        row->setContentsMargins(0, 0, 0, 0);
        *checkBox = new QCheckBox(text, block);
        (*checkBox)->setObjectName(name);
        *status = new QLabel(block);
        (*status)->setObjectName(name + QStringLiteral("Status"));
        (*status)->setWordWrap(true);
        row->addWidget(*checkBox);
        row->addWidget(*status);
        form->addRow(label, block);
    };
    addGroup(tr("Context menu"), tr("Images, CBZ and CBR"),
             QStringLiteral("osIntegrationImagesCbz"), &imageAndCbz_, &imageAndCbzStatus_);
    addGroup(tr("Context menu"), tr("ZIP, 7z and RAR"),
             QStringLiteral("osIntegrationZip7z"), &zipAnd7z_, &zipAnd7zStatus_);
    addGroup(tr("Context menu"), tr("Folders"),
             QStringLiteral("osIntegrationFolders"), &folders_, &foldersStatus_);
    layout->addLayout(form);

    auto *notice = new QLabel(
        tr("File associations make KetupaView an available Open With choice; they do not change the default app. ZIP, 7z and RAR are context-menu-only."),
        this);
    notice->setWordWrap(true);
    layout->addWidget(notice);
    errorStatus_ = new QLabel(this);
    errorStatus_->setObjectName(QStringLiteral("osIntegrationError"));
    errorStatus_->setWordWrap(true);
    layout->addWidget(errorStatus_);
    layout->addStretch(1);

    const auto track = [this](IntegrationFeature feature) {
        connect(feature == IntegrationFeature::ImageAndCbzAssociation ? association_
                : feature == IntegrationFeature::ImageAndCbzContextMenu ? imageAndCbz_
                : feature == IntegrationFeature::ZipAnd7zContextMenu ? zipAnd7z_ : folders_,
                &QCheckBox::toggled, this, [this, feature] { touched_[featureIndex(feature)] = true; });
    };
    track(IntegrationFeature::ImageAndCbzAssociation);
    track(IntegrationFeature::ImageAndCbzContextMenu);
    track(IntegrationFeature::ZipAnd7zContextMenu);
    track(IntegrationFeature::FolderContextMenu);
    refreshStates();
    touched_.fill(false);
}

void OsIntegrationPage::updateRow(IntegrationFeature feature, QCheckBox *checkBox,
                                  QLabel *statusLabel)
{
    const auto found = std::find_if(states_.cbegin(), states_.cend(),
        [feature](const IntegrationState &state) { return state.feature == feature; });
    if (found == states_.cend()) {
        checkBox->setEnabled(false);
        statusLabel->setText(tr("Integration status is unavailable."));
        return;
    }
    const bool wasBlocked = checkBox->property("osIntegrationInitialized").toBool();
    if (!wasBlocked) {
        checkBox->setChecked(found->enabled);
        checkBox->setProperty("osIntegrationInitialized", true);
    }
    checkBox->setEnabled(found->canModify);
    statusLabel->setText(tr("%1 — %2").arg(manager_.statusName(found->status), found->explanation));
}

void OsIntegrationPage::refreshStates()
{
    states_ = manager_.inspect();
    updateRow(IntegrationFeature::ImageAndCbzAssociation, association_, associationStatus_);
    updateRow(IntegrationFeature::ImageAndCbzContextMenu, imageAndCbz_, imageAndCbzStatus_);
    updateRow(IntegrationFeature::ZipAnd7zContextMenu, zipAnd7z_, zipAnd7zStatus_);
    updateRow(IntegrationFeature::FolderContextMenu, folders_, foldersStatus_);
}

bool OsIntegrationPage::applyChanges()
{
    const std::array<QCheckBox *, 4> checkBoxes{association_, imageAndCbz_, zipAnd7z_, folders_};
    const std::array<IntegrationFeature, 4> features{
        IntegrationFeature::ImageAndCbzAssociation,
        IntegrationFeature::ImageAndCbzContextMenu,
        IntegrationFeature::ZipAnd7zContextMenu,
        IntegrationFeature::FolderContextMenu};
    QVector<IntegrationRequest> requests;
    for (std::size_t index = 0; index < checkBoxes.size(); ++index) {
        if (touched_[index]) {
            requests.append({features[index], checkBoxes[index]->isChecked()});
        }
    }
    if (requests.isEmpty()) {
        return true;
    }
    const QVector<IntegrationResult> results = manager_.apply(requests);
    QStringList failures;
    for (const IntegrationResult &result : results) {
        if (!result.success) {
            const QString label = result.feature == IntegrationFeature::ImageAndCbzAssociation
                ? tr("File associations") :
                result.feature == IntegrationFeature::ImageAndCbzContextMenu ? tr("Images, CBZ and CBR") :
                result.feature == IntegrationFeature::ZipAnd7zContextMenu ? tr("ZIP, 7z and RAR") : tr("Folders");
            failures.append(tr("%1: %2").arg(label, result.diagnostic));
        }
    }
    refreshStates();
    if (!failures.isEmpty()) {
        errorStatus_->setText(tr("Some integration changes were not applied. Current OS state was re-read; partial changes may already be active.\n%1")
                                  .arg(failures.join(QLatin1Char('\n'))));
        return false;
    }
    touched_.fill(false);
    errorStatus_->clear();
    return true;
}
