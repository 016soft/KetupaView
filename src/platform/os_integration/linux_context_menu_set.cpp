#include "linux_context_menu_set.h"

#include "linux_file_manager_actions.h"

#include <QFileDevice>

#include <array>
#include <utility>

namespace ketupaview::platform::linux_detail {
namespace {

constexpr std::array<IntegrationFeature, 3> contextFeatures{
    IntegrationFeature::ImageAndCbzContextMenu,
    IntegrationFeature::ZipAnd7zContextMenu,
    IntegrationFeature::FolderContextMenu};

// KIO (KF6, and KF5 for files outside the system folders) and the script
// runners of Nautilus and Caja only run executable files.
constexpr QFileDevice::Permissions executableFile =
    QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner |
    QFileDevice::ReadGroup | QFileDevice::ExeGroup | QFileDevice::ReadOther |
    QFileDevice::ExeOther;
constexpr QFileDevice::Permissions readableFile =
    QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadGroup |
    QFileDevice::ReadOther;

bool scriptHasFeature(const OwnedFileState &state, const QString &path,
                      FileOwnership ownership, IntegrationFeature feature)
{
    return state.ownership == ownership && contextScriptFeatureEnabled(path, feature);
}

} // namespace

ContextMenuSet ContextMenuSet::inspect(const IntegrationOptions &options)
{
    ContextMenuSet set;
    set.options_ = options;
    set.catalog_ = &integrationCatalog();
    const QString owner = ownerIdentity(options);
    for (IntegrationFeature feature : contextFeatures) {
        set.groups_.insert(feature, {inspectOwnedFile(serviceMenuPath(options, feature), owner),
                                     inspectOwnedFile(nemoActionPath(options, feature), owner)});
    }
    for (ScriptFile *script : {&set.nautilus_, &set.caja_}) {
        script->fileManager = script == &set.caja_ ? ScriptFileManager::Caja
                                                   : ScriptFileManager::Nautilus;
        script->path = contextScriptPath(options, script->fileManager);
        script->state = inspectOwnedFile(script->path, owner);
    }
    return set;
}

QString ContextMenuSet::conflict(IntegrationFeature feature) const
{
    const GroupFiles group = groups_.value(feature);
    for (const OwnedFileState *state : {&group.dolphin, &group.nemo, &nautilus_.state, &caja_.state}) {
        if (state->ownership == FileOwnership::Unverified) {
            return state->error;
        }
    }
    return {};
}

bool ContextMenuSet::otherInstallationOwns(IntegrationFeature feature) const
{
    const GroupFiles group = groups_.value(feature);
    return group.dolphin.ownership == FileOwnership::OtherInstallation ||
           group.nemo.ownership == FileOwnership::OtherInstallation ||
           scriptHasFeature(nautilus_.state, nautilus_.path, FileOwnership::OtherInstallation,
                            feature) ||
           scriptHasFeature(caja_.state, caja_.path, FileOwnership::OtherInstallation, feature);
}

bool ContextMenuSet::hasOtherInstallation() const
{
    if (nautilus_.state.ownership == FileOwnership::OtherInstallation ||
        caja_.state.ownership == FileOwnership::OtherInstallation) {
        return true;
    }
    for (const GroupFiles &group : groups_) {
        if (group.dolphin.ownership == FileOwnership::OtherInstallation ||
            group.nemo.ownership == FileOwnership::OtherInstallation) {
            return true;
        }
    }
    return false;
}

ContextMenuLauncher ContextMenuSet::otherLauncher() const
{
    for (const GroupFiles &group : groups_) {
        for (const OwnedFileState *state : {&group.dolphin, &group.nemo}) {
            if (state->ownership == FileOwnership::OtherInstallation) {
                return contextMenuLauncher(state->body);
            }
        }
    }
    return contextMenuLauncher(nautilus_.state.ownership == FileOwnership::OtherInstallation
                                   ? nautilus_.state.body : caja_.state.body);
}

bool ContextMenuSet::thisInstallationOwnsAny() const
{
    if (nautilus_.state.ownership == FileOwnership::This ||
        caja_.state.ownership == FileOwnership::This) {
        return true;
    }
    for (const GroupFiles &group : groups_) {
        if (group.dolphin.ownership == FileOwnership::This ||
            group.nemo.ownership == FileOwnership::This) {
            return true;
        }
    }
    return false;
}

bool ContextMenuSet::anyPresent(IntegrationFeature feature) const
{
    const GroupFiles group = groups_.value(feature);
    return group.dolphin.ownership == FileOwnership::This ||
           group.nemo.ownership == FileOwnership::This ||
           scriptHasFeature(nautilus_.state, nautilus_.path, FileOwnership::This, feature) ||
           scriptHasFeature(caja_.state, caja_.path, FileOwnership::This, feature);
}

QStringList ContextMenuSet::missingFileManagers(IntegrationFeature feature) const
{
    const GroupFiles group = groups_.value(feature);
    const std::array<std::pair<const char *, bool>, 4> entries{{
        {"Dolphin", group.dolphin.ownership == FileOwnership::This},
        {"Nemo", group.nemo.ownership == FileOwnership::This},
        {"Nautilus", scriptHasFeature(nautilus_.state, nautilus_.path, FileOwnership::This, feature)},
        {"Caja", scriptHasFeature(caja_.state, caja_.path, FileOwnership::This, feature)},
    }};
    QStringList missing;
    for (const auto &[name, present] : entries) {
        if (!present) {
            missing.append(QString::fromLatin1(name));
        }
    }
    return missing.size() == static_cast<qsizetype>(entries.size()) ? QStringList() : missing;
}

bool ContextMenuSet::writeGroupFile(const QString &path, const QString &body, bool handover,
                                    QString *error) const
{
    const bool serviceMenu = path.endsWith(QStringLiteral(".desktop"));
    return writeOwned(path, body.toUtf8(), serviceMenu ? executableFile : readableFile,
                      ownerIdentity(options_), error, handover);
}

bool ContextMenuSet::writeGroup(IntegrationFeature feature, bool handover, QString *error) const
{
    return writeGroupFile(serviceMenuPath(options_, feature),
                          serviceMenuBody(feature, options_, *catalog_), handover, error) &&
           writeGroupFile(nemoActionPath(options_, feature),
                          nemoActionBody(feature, options_, *catalog_), handover, error);
}

bool ContextMenuSet::removeGroup(IntegrationFeature feature, bool handover, QString *error) const
{
    const QString owner = ownerIdentity(options_);
    return removeOwned(serviceMenuPath(options_, feature), owner, error, handover) &&
           removeOwned(nemoActionPath(options_, feature), owner, error, handover);
}

bool ContextMenuSet::completeGroup(IntegrationFeature feature, bool handover, QString *error) const
{
    const GroupFiles group = groups_.value(feature);
    const auto needsWrite = [handover](const OwnedFileState &state) {
        return state.ownership == FileOwnership::Missing ||
               (handover && state.ownership == FileOwnership::OtherInstallation);
    };
    if (needsWrite(group.dolphin) &&
        !writeGroupFile(serviceMenuPath(options_, feature),
                        serviceMenuBody(feature, options_, *catalog_), handover, error)) {
        return false;
    }
    return !needsWrite(group.nemo) ||
           writeGroupFile(nemoActionPath(options_, feature),
                          nemoActionBody(feature, options_, *catalog_), handover, error);
}

bool ContextMenuSet::writeScripts(const QSet<IntegrationFeature> &enabled, bool handover,
                                  QString *error) const
{
    // Both are attempted, so one blocked file manager does not hold the other
    // back; the first error is reported.
    const QString owner = ownerIdentity(options_);
    bool allWritten = true;
    for (const ScriptFile *script : {&nautilus_, &caja_}) {
        QString scriptError;
        const bool success = enabled.isEmpty()
            ? removeOwned(script->path, owner, &scriptError, handover)
            : writeOwned(script->path,
                         contextScriptBody(options_, script->fileManager, enabled).toUtf8(),
                         executableFile, owner, &scriptError, handover);
        if (!success && allWritten) {
            *error = scriptError;
        }
        allWritten = allWritten && success;
    }
    return allWritten;
}

} // namespace ketupaview::platform::linux_detail
