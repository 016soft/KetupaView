#include "os_integration_page.h"

#include "wrapped_note.h"

#include "platform/document_portal_path.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QGuiApplication>
#include <QLabel>
#include <QSignalBlocker>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

using ketupaview::FilePickerMode;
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

OsIntegrationPage::OsIntegrationPage(const ketupaview::ViewerPreferences &preferences,
                                     QWidget *parent,
                                     ketupaview::platform::IntegrationOptions integrationOptions)
    : QWidget(parent)
    , runner_(std::move(integrationOptions))
{
    setObjectName(QStringLiteral("osIntegrationPage"));
    auto *layout = new QVBoxLayout(this);
    // What runs in the background; hidden when idle.
    activityStatus_ = new QLabel(this);
    activityStatus_->setObjectName(QStringLiteral("osIntegrationActivity"));
    makeWrappedNote(activityStatus_);
    activityStatus_->hide();
    layout->addWidget(activityStatus_);
    auto *form = new QGridLayout;
    form->setColumnStretch(1, 1);

    // Put wrapped status labels directly in the grid. In particular, do not
    // place them inside QWidget form-row wrappers: their height-for-width
    // requirements can be lost when a desktop style uses a larger font.
    // makeWrappedNote() also keeps their minimum height at the wrapped
    // height, so a page without spare room still shows every line.
    int row = 0;
    const auto addGroup = [this, form, &row](const QString &label, const QString &text,
                                            const QString &name, QCheckBox **checkBox,
                                            QLabel **status) {
        auto *caption = new QLabel(label, this);
        *checkBox = new QCheckBox(text, this);
        (*checkBox)->setObjectName(name);
        *status = new QLabel(this);
        (*status)->setObjectName(name + QStringLiteral("Status"));
        makeWrappedNote((*status));
        (*status)->setMinimumWidth(0);
        form->addWidget(caption, row, 0, Qt::AlignTop);
        form->addWidget(*checkBox, row++, 1);
        form->addWidget(*status, row++, 1);
    };
    addGroup(tr("File associations"), tr("Make KetupaView available for images, CBZ and CBR"),
             QStringLiteral("osIntegrationAssociation"), &association_, &associationStatus_);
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
    makeWrappedNote(notice);
    layout->addWidget(notice);
    addFilePickerGroup(layout);
    errorStatus_ = new QLabel(this);
    errorStatus_->setObjectName(QStringLiteral("osIntegrationError"));
    makeWrappedNote(errorStatus_);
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
    connect(&runner_, &ketupaview::platform::IntegrationTaskRunner::inspected, this,
            &OsIntegrationPage::showStates);
    connect(&runner_, &ketupaview::platform::IntegrationTaskRunner::applied, this,
            &OsIntegrationPage::finishApplying);
    setPreferences(preferences);
    // The page opens at once; the rows fill in when the state was read.
    setBusy(tr("Checking the current integration state…"));
    runner_.inspect();
}

void OsIntegrationPage::addFilePickerGroup(QLayout *layout)
{
#ifdef Q_OS_LINUX
    auto *group = new QGroupBox(tr("File picker"), this);
    auto *form = new QFormLayout(group);
    form->setLabelAlignment(Qt::AlignLeft);
    filePicker_ = new QComboBox(group);
    filePicker_->setObjectName(QStringLiteral("filePickerMode"));
    filePicker_->addItem(tr("Automatic"), static_cast<int>(FilePickerMode::Automatic));
    filePicker_->addItem(tr("System file picker"), static_cast<int>(FilePickerMode::System));
    filePicker_->addItem(tr("Built-in file picker"), static_cast<int>(FilePickerMode::BuiltIn));
    form->addRow(tr("Open file and Open folder use"), filePicker_);
    form->addRow(createWrappedNote(
        tr("The system file picker matches your desktop. In a Flatpak on a system with an older "
           "desktop portal (before xdg-desktop-portal 1.19, for example Ubuntu 22.04 and 24.04), "
           "it does not tell KetupaView where the chosen file is: the file opens on its own, "
           "without the previous or next image, archive or folder. The built-in file picker "
           "always opens the real location, but looks different from your desktop."),
        group));

    // What Automatic chooses here. Inside a Flatpak this asks the portal once
    // (cached), the same answer the Open commands use.
    QString automatic;
    if (!ketupaview::platform::runningInFlatpak()) {
        automatic = tr("Automatic uses the system file picker: KetupaView is not running in a "
                       "Flatpak.");
    } else if (ketupaview::platform::documentPortalReportsHostPaths()) {
        automatic = tr("Automatic uses the system file picker: this system's desktop portal "
                       "reports file locations.");
    } else {
        automatic = tr("Automatic uses the built-in file picker: this system's desktop portal "
                       "cannot report file locations.");
    }
    QLabel *automaticStatus = createWrappedNote(automatic, group);
    automaticStatus->setObjectName(QStringLiteral("filePickerAutomaticStatus"));
    form->addRow(automaticStatus);
    layout->addWidget(group);
#else
    Q_UNUSED(layout)
#endif
}

void OsIntegrationPage::setPreferences(const ketupaview::ViewerPreferences &preferences)
{
    if (filePicker_ != nullptr) {
        filePicker_->setCurrentIndex(
            filePicker_->findData(static_cast<int>(preferences.filePicker)));
    }
}

void OsIntegrationPage::applyTo(ketupaview::ViewerPreferences &preferences) const
{
    if (filePicker_ != nullptr) {
        preferences.filePicker =
            static_cast<FilePickerMode>(filePicker_->currentData().toInt());
    }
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
    const bool initialized = checkBox->property("osIntegrationInitialized").toBool();
    if (!initialized) {
        // The OS state, not a user change: keep it out of touched_.
        const QSignalBlocker blocker(checkBox);
        checkBox->setChecked(found->enabled);
        checkBox->setProperty("osIntegrationInitialized", true);
    }
    checkBox->setEnabled(found->canModify);
    statusLabel->setText(tr("%1 — %2").arg(
        ketupaview::platform::IntegrationManager::statusName(found->status),
        found->explanation));
}

void OsIntegrationPage::setBusy(const QString &activity)
{
    for (QCheckBox *checkBox : {association_, imageAndCbz_, zipAnd7z_, folders_}) {
        checkBox->setEnabled(false);
    }
    activityStatus_->setText(activity);
    activityStatus_->show();
}

void OsIntegrationPage::showStates(const QVector<IntegrationState> &states)
{
    states_ = states;
    updateRow(IntegrationFeature::ImageAndCbzAssociation, association_, associationStatus_);
    updateRow(IntegrationFeature::ImageAndCbzContextMenu, imageAndCbz_, imageAndCbzStatus_);
    updateRow(IntegrationFeature::ZipAnd7zContextMenu, zipAnd7z_, zipAnd7zStatus_);
    updateRow(IntegrationFeature::FolderContextMenu, folders_, foldersStatus_);
    activityStatus_->hide();
    activityStatus_->clear();
}

bool OsIntegrationPage::hasPendingChanges() const
{
    return std::find(touched_.cbegin(), touched_.cend(), true) != touched_.cend();
}

bool OsIntegrationPage::startApplyingChanges()
{
    if (isBusy() || !hasPendingChanges()) {
        return false;
    }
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
    applying_ = true;
    setBusy(tr("Applying the integration changes…"));
    runner_.apply(std::move(requests));
    emit applyingChanged(true);
    // A quick apply finishes without anyone seeing this page.
    QTimer::singleShot(400, this, [this] {
        if (applying_) {
            emit needsAttention();
        }
    });
    return true;
}

void OsIntegrationPage::finishApplying(const QVector<IntegrationResult> &results,
                                       const QVector<IntegrationState> &states,
                                       const QString &desktopFileId)
{
    applying_ = false;
#ifdef Q_OS_LINUX
    // Registering or removing the AppImage's "Open with" entry changes which
    // desktop entry represents this copy. Windows created from now on use it;
    // windows that are already open keep their app ID until the next start.
    QGuiApplication::setDesktopFileName(desktopFileId);
#else
    Q_UNUSED(desktopFileId)
#endif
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
    showStates(states);
    emit applyingChanged(false);
    if (!failures.isEmpty()) {
        errorStatus_->setText(tr("Some integration changes were not applied. Current OS state was re-read; partial changes may already be active.\n%1")
                                  .arg(failures.join(QLatin1Char('\n'))));
        emit needsAttention();
        return;
    }
    touched_.fill(false);
    errorStatus_->clear();
    emit changesApplied();
}
