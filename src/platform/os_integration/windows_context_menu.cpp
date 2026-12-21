#include "windows_context_menu.h"

#ifdef Q_OS_WIN

#include "integration_catalog.h"
#include "windows_registration_owner.h"
#include "windows_registry.h"
#include "../../i18n/system_text.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QFileInfo>

#include <windows.h>

namespace ketupaview::platform::windows_detail {
namespace {

constexpr auto VerbPrefix = "KetupaView.ViewWithKetupaView.";
constexpr auto DigestValue = "KetupaViewEntryHash";

QStringList extensionsFor(IntegrationFeature feature)
{
    const IntegrationCatalog &catalog = integrationCatalog();
    if (feature == IntegrationFeature::ImageAndCbzContextMenu) {
        return catalog.imageExtensions;
    }
    if (feature == IntegrationFeature::ZipAnd7zContextMenu) {
        return catalog.archiveExtensions;
    }
    // The folders group has no extensions.
    return {};
}

// The extensions a group writes verbs for; the folder group has one verb,
// keyed by an empty extension.
QStringList verbExtensions(IntegrationFeature feature)
{
    if (feature == IntegrationFeature::FolderContextMenu) {
        return {QString()};
    }
    return extensionsFor(feature);
}

QString shellRoot(IntegrationFeature feature, const QString &extension)
{
    if (feature == IntegrationFeature::FolderContextMenu) {
        return registryPath(QStringLiteral("Directory\\shell"));
    }
    return registryPath(QStringLiteral("SystemFileAssociations\\.") + extension +
                        QStringLiteral("\\shell"));
}

QString entryDigest(const QString &path)
{
    const QString owner = readValue(path, ownerValueName()).string;
    const QString label = readValue(path, QStringLiteral("MUIVerb")).string;
    const QString icon = readValue(path, QStringLiteral("Icon")).string;
    const QString selectionModel = readValue(path, QStringLiteral("MultiSelectModel")).string;
    const QString command = readValue(path + QStringLiteral("\\command"), {}).string;
    if (owner.isEmpty() || label.isEmpty() || icon.isEmpty() ||
        selectionModel.isEmpty() || command.isEmpty()) {
        return {};
    }
    const QString manifest = owner + QChar(0) + label + QChar(0) + icon + QChar(0) +
                             selectionModel + QChar(0) + command;
    return QString::fromLatin1(QCryptographicHash::hash(manifest.toUtf8(),
        QCryptographicHash::Sha256).toHex());
}

bool digestMatchesOwner(const QString &path, const QString &owner)
{
    const QString actualOwner = readValue(path, ownerValueName()).string;
    if (actualOwner.compare(owner, Qt::CaseInsensitive) != 0) {
        return false;
    }
    const QString expected = entryDigest(path);
    const QString stored = readValue(path, QString::fromLatin1(DigestValue)).string;
    return !expected.isEmpty() && stored == expected;
}

} // namespace

WindowsContextMenu::WindowsContextMenu(const IntegrationOptions &options)
    : executable_(normalizedExecutable(options.executablePath))
    , verbName_(QString::fromLatin1(VerbPrefix) + executableId(options.executablePath))
{
}

QString WindowsContextMenu::verbKey(IntegrationFeature feature, const QString &extension) const
{
    return shellRoot(feature, extension) + QLatin1Char('\\') + verbName_;
}

bool WindowsContextMenu::isOwnedVerb(const QString &path) const
{
    return digestMatchesOwner(path, executable_);
}

IntegrationState WindowsContextMenu::inspect(IntegrationFeature feature) const
{
    const bool available = QFileInfo(executable_).isExecutable();
    const QStringList extensions = verbExtensions(feature);
    int present = 0;
    bool conflict = false;
    bool stale = false;
    for (const QString &extension : extensions) {
        const QString key = verbKey(feature, extension);
        if (keyExists(key)) {
            ++present;
            conflict = conflict || !isOwnedVerb(key);
        }
        stale = stale || staleVerbExists(feature, extension);
    }
    const bool enabled = present == extensions.size() && !extensions.isEmpty() && !conflict;
    const IntegrationStatus status = conflict ? IntegrationStatus::Conflict
        : enabled ? IntegrationStatus::Enabled
        : stale ? IntegrationStatus::NeedsRepair
        : present > 0 ? IntegrationStatus::NeedsRepair
        : available ? IntegrationStatus::Available : IntegrationStatus::Unsupported;
    return {feature, status, enabled, available && !conflict,
            stale ? QCoreApplication::translate("OsIntegration", "A moved portable Explorer verb was found; enabling this group will remove only stale entries whose executable is missing.")
                  : QCoreApplication::translate("OsIntegration", "Uses a per-user legacy Explorer verb. Windows 11 shows it under Show more options; multi-selection behavior still needs VM verification.")};
}

bool WindowsContextMenu::apply(IntegrationFeature feature, bool enabled, QString *error) const
{
    const QStringList extensions = verbExtensions(feature);
    if (extensions.isEmpty()) {
        return false;
    }
    for (const QString &extension : extensions) {
        if (enabled && !removeStaleVerbs(feature, extension, error)) {
            return false;
        }
        if (!applyVerb(verbKey(feature, extension), enabled, error)) {
            return false;
        }
    }
    return true;
}

bool WindowsContextMenu::applyVerb(const QString &path, bool enabled, QString *error) const
{
    if (!enabled) {
        if (!keyExists(path)) {
            return true;
        }
        if (!isOwnedVerb(path)) {
            *error = QCoreApplication::translate("OsIntegration", "A Windows context-menu entry is not owned by this KetupaView installation.");
            return false;
        }
        const LSTATUS status = deleteTree(path);
        if (status != ERROR_SUCCESS) {
            *error = registryError(status);
            return false;
        }
        return true;
    }
    if (keyExists(path) && !isOwnedVerb(path)) {
        *error = QCoreApplication::translate("OsIntegration", "A Windows context-menu entry already exists and was left unchanged.");
        return false;
    }
    // Explorer shows the verb in one language: the system's.
    const QString label = ketupaview::i18n::translateForSystem(
        "OsIntegration", QT_TRANSLATE_NOOP("OsIntegration", "View with KetupaView"));
    const QString icon = executable_ + QStringLiteral(",0");
    // Player makes Explorer invoke one process. %1 passes the first selected
    // item only, matching KetupaView's command-line selection policy.
    const QString command = QStringLiteral("\"") + executable_ + QStringLiteral("\" -- \"%1\"");
    const QList<QPair<QString, QString>> values{
        {ownerValueName(), executable_},
        {QStringLiteral("MUIVerb"), label},
        {QStringLiteral("Icon"), icon},
        {QStringLiteral("MultiSelectModel"), QStringLiteral("Player")}};
    for (const auto &[name, value] : values) {
        const LSTATUS status = setString(path, name, value);
        if (status != ERROR_SUCCESS) {
            *error = registryError(status);
            return false;
        }
    }
    const LSTATUS commandStatus = setString(path + QStringLiteral("\\command"), {}, command);
    if (commandStatus != ERROR_SUCCESS) {
        *error = registryError(commandStatus);
        return false;
    }
    const QString digest = entryDigest(path);
    if (digest.isEmpty() ||
        setString(path, QString::fromLatin1(DigestValue), digest) != ERROR_SUCCESS) {
        *error = QCoreApplication::translate("OsIntegration", "Could not verify ownership of the Windows context-menu entry.");
        return false;
    }
    return true;
}

bool WindowsContextMenu::staleVerbExists(IntegrationFeature feature,
                                         const QString &extension) const
{
    const QString root = shellRoot(feature, extension);
    for (const QString &name : registrySubKeyNames(root)) {
        if (!name.startsWith(QString::fromLatin1(VerbPrefix)) || name == verbName_) {
            continue;
        }
        const QString owner =
            readValue(root + QLatin1Char('\\') + name, ownerValueName()).string;
        if (!owner.isEmpty() && !QFileInfo::exists(owner)) {
            return true;
        }
    }
    return false;
}

bool WindowsContextMenu::removeStaleVerbs(IntegrationFeature feature, const QString &extension,
                                          QString *error) const
{
    const QString root = shellRoot(feature, extension);
    for (const QString &name : registrySubKeyNames(root)) {
        if (!name.startsWith(QString::fromLatin1(VerbPrefix)) || name == verbName_) {
            continue;
        }
        const QString path = root + QLatin1Char('\\') + name;
        const QString owner = readValue(path, ownerValueName()).string;
        if (owner.isEmpty() || QFileInfo::exists(owner)) {
            continue;
        }
        const QString command = readValue(path + QStringLiteral("\\command"), {}).string;
        const QString expectedLegacy = QStringLiteral("\"") + owner + QStringLiteral("\" -- %*");
        const QString expectedFirstItem = QStringLiteral("\"") + owner +
                                          QStringLiteral("\" -- \"%1\"");
        if ((command != expectedLegacy && command != expectedFirstItem) ||
            !digestMatchesOwner(path, owner)) {
            *error = QCoreApplication::translate("OsIntegration", "A stale Explorer verb was modified; it was left untouched.");
            return false;
        }
        if (deleteTree(path) != ERROR_SUCCESS) {
            *error = QCoreApplication::translate("OsIntegration", "Could not remove a stale owned Explorer verb.");
            return false;
        }
    }
    return true;
}

} // namespace ketupaview::platform::windows_detail

#endif // Q_OS_WIN
