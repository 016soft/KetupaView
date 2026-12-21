#include "windows_portable_association.h"

#ifdef Q_OS_WIN

#include "integration_catalog.h"
#include "windows_registration_owner.h"
#include "windows_registry.h"
#include "../../i18n/system_text.h"

#include <QCoreApplication>
#include <QFileInfo>

#include <windows.h>

#include <algorithm>

namespace ketupaview::platform::windows_detail {
namespace {

constexpr auto RegisteredApplicationsKey = "Software\\RegisteredApplications";
constexpr auto ApplicationPrefix = "KetupaView.Portable.";
constexpr auto CapabilitiesPrefix = "Software\\KetupaView\\Capabilities\\";
// The file type name Explorer shows for files opened by a portable
// registration. The installer writes its own translation of the same text.
constexpr const char *ProgIdDescription =
    QT_TRANSLATE_NOOP("OsIntegration", "KetupaView image viewer");

QString registeredApplicationsPath()
{
    return QString::fromLatin1(RegisteredApplicationsKey);
}

QString openWithProgIdsPath(const QString &extension)
{
    return registryPath(QStringLiteral(".") + extension + QStringLiteral("\\OpenWithProgids"));
}

// Written in the system language at registration, which may have changed
// since, so any of the shipped translations is ours.
bool isProgIdDescription(const QString &description)
{
    if (description == QString::fromUtf8(ProgIdDescription)) {
        return true;
    }
    const auto translations = ketupaview::i18n::translationsOf("OsIntegration", ProgIdDescription);
    return std::any_of(translations.cbegin(), translations.cend(),
                       [&description](const auto &translation) {
                           return translation.text == description;
                       });
}

bool progIdMatches(const QString &path, const QString &owner)
{
    const QString description = readValue(path, {}).string;
    const QString icon = readValue(path + QStringLiteral("\\DefaultIcon"), {}).string;
    const QString command = readValue(path + QStringLiteral("\\shell\\open\\command"), {}).string;
    return isProgIdDescription(description) &&
           icon == QStringLiteral("\"") + owner + QStringLiteral("\",0") &&
           command == QStringLiteral("\"") + owner + QStringLiteral("\" -- \"%1\"");
}

// Another portable copy's registration whose owner executable is gone: its
// capabilities key (named by its RegisteredApplications value) and owner.
struct StaleRegistration final {
    QString capabilities;
    QString owner;
};

QVector<StaleRegistration> staleRegistrations(const QString &currentName)
{
    QVector<StaleRegistration> stale;
    const QString registrationPath = registeredApplicationsPath();
    for (const QString &name : registryValueNames(registrationPath)) {
        if (!name.startsWith(QString::fromLatin1(ApplicationPrefix)) || name == currentName) {
            continue;
        }
        const RegistryValue registered = readValue(registrationPath, name);
        const QString suffix = name.mid(QString::fromLatin1(ApplicationPrefix).size());
        // A missing value reads as empty and never matches.
        if (registered.string != QString::fromLatin1(CapabilitiesPrefix) + suffix) {
            continue;
        }
        const QString owner = readValue(registered.string, ownerValueName()).string;
        if (!owner.isEmpty() && !QFileInfo::exists(owner)) {
            stale.append({registered.string, owner});
        }
    }
    return stale;
}

bool removeStaleRegistrations(const QString &currentName, QString *error)
{
    const QString registrationPath = registeredApplicationsPath();
    for (const StaleRegistration &registration : staleRegistrations(currentName)) {
        const QString fileAssociations = registration.capabilities + QStringLiteral("\\FileAssociations");
        const QStringList extensions = registryValueNames(fileAssociations);
        for (const QString &extension : extensions) {
            const QString prog = readValue(fileAssociations, extension).string;
            const QString progPath = registryPath(prog);
            const RegistryValue progOwner = readValue(progPath, ownerValueName());
            if (!progOwner.exists ||
                progOwner.string.compare(registration.owner, Qt::CaseInsensitive) != 0 ||
                !progIdMatches(progPath, registration.owner)) {
                *error = QCoreApplication::translate("OsIntegration", "A stale portable registration contains a modified ProgID; it was left untouched.");
                return false;
            }
        }
        for (const QString &extension : extensions) {
            const QString prog = readValue(fileAssociations, extension).string;
            if (deleteValue(openWithProgIdsPath(extension), prog) != ERROR_SUCCESS ||
                deleteTree(registryPath(prog)) != ERROR_SUCCESS) {
                *error = QCoreApplication::translate("OsIntegration", "Could not remove a stale portable image-handler entry.");
                return false;
            }
        }
        const QString name = QString::fromLatin1(ApplicationPrefix) +
            registration.capabilities.mid(QString::fromLatin1(CapabilitiesPrefix).size());
        if (deleteTree(registration.capabilities) != ERROR_SUCCESS ||
            deleteValue(registrationPath, name) != ERROR_SUCCESS) {
            *error = QCoreApplication::translate("OsIntegration", "Could not remove stale portable application capabilities.");
            return false;
        }
    }
    return true;
}

} // namespace

WindowsPortableAssociation::WindowsPortableAssociation(const IntegrationOptions &options)
    : executable_(normalizedExecutable(options.executablePath))
    , id_(executableId(options.executablePath))
    , installed_(options.windowsInstalled)
{
}

QString WindowsPortableAssociation::progId(const QString &extension) const
{
    return QString::fromLatin1(ApplicationPrefix) + id_ + QLatin1Char('.') + extension;
}

bool WindowsPortableAssociation::isOwnedProgId(const QString &path) const
{
    const QString owner = readValue(path, ownerValueName()).string;
    return !owner.isEmpty() && owner.compare(executable_, Qt::CaseInsensitive) == 0 &&
           progIdMatches(path, owner);
}

IntegrationState WindowsPortableAssociation::inspect() const
{
    constexpr IntegrationFeature feature = IntegrationFeature::ImageAndCbzAssociation;
    if (installed_) {
        return {feature, IntegrationStatus::PackageManaged, true, false,
                QCoreApplication::translate("OsIntegration", "Image, CBZ and CBR Open With registration is managed by the installer.")};
    }
    const bool available = QFileInfo(executable_).isExecutable();
    const QString applicationName = QString::fromLatin1(ApplicationPrefix) + id_;
    const bool registered = readValue(registeredApplicationsPath(), applicationName).exists;
    const bool stale = !staleRegistrations(applicationName).isEmpty();
    const IntegrationStatus status = registered ? IntegrationStatus::Enabled
        : stale ? IntegrationStatus::NeedsRepair
        : available ? IntegrationStatus::Available : IntegrationStatus::Unsupported;
    return {feature, status, registered, available,
            stale ? QCoreApplication::translate("OsIntegration", "A moved portable registration was found; enabling this entry will remove only stale records whose executable is missing.")
                  : QCoreApplication::translate("OsIntegration", "Registers an Open With candidate only; the user's default and UserChoice are never written.")};
}

bool WindowsPortableAssociation::apply(bool enabled, QString *error) const
{
    if (installed_) {
        *error = QCoreApplication::translate("OsIntegration", "Image, CBZ and CBR handlers are managed by the KetupaView installer.");
        return false;
    }
    return enabled ? enable(error) : disable(error);
}

bool WindowsPortableAssociation::disable(QString *error) const
{
    const QString applicationName = QString::fromLatin1(ApplicationPrefix) + id_;
    const QString capabilities = QString::fromLatin1(CapabilitiesPrefix) + id_;
    const QString registrationPath = registeredApplicationsPath();
    const QStringList extensions = integrationCatalog().fileHandlerExtensions;
    const RegistryValue appValue = readValue(registrationPath, applicationName);
    if (appValue.exists && appValue.string != capabilities) {
        *error = QCoreApplication::translate("OsIntegration", "The registered application value changed; it was left untouched.");
        return false;
    }
    for (const QString &extension : extensions) {
        const QString progPath = registryPath(progId(extension));
        if (keyExists(progPath) && !isOwnedProgId(progPath)) {
            *error = QCoreApplication::translate("OsIntegration", "A KetupaView ProgID was modified by another owner; it was left untouched.");
            return false;
        }
    }
    for (const QString &extension : extensions) {
        const QString prog = progId(extension);
        if (deleteValue(openWithProgIdsPath(extension), prog) != ERROR_SUCCESS ||
            deleteTree(registryPath(prog)) != ERROR_SUCCESS) {
            *error = QCoreApplication::translate("OsIntegration", "Could not remove an owned Windows image-handler entry.");
            return false;
        }
    }
    deleteTree(capabilities);
    const LSTATUS status = deleteValue(registrationPath, applicationName);
    if (status != ERROR_SUCCESS) {
        *error = registryError(status);
        return false;
    }
    return true;
}

bool WindowsPortableAssociation::enable(QString *error) const
{
    const QString applicationName = QString::fromLatin1(ApplicationPrefix) + id_;
    const QString capabilities = QString::fromLatin1(CapabilitiesPrefix) + id_;
    const QString fileAssociations = capabilities + QStringLiteral("\\FileAssociations");
    const QString registrationPath = registeredApplicationsPath();
    const QStringList extensions = integrationCatalog().fileHandlerExtensions;
    if (!removeStaleRegistrations(applicationName, error)) {
        return false;
    }
    const RegistryValue existing = readValue(registrationPath, applicationName);
    if (existing.exists && existing.string != capabilities) {
        *error = QCoreApplication::translate("OsIntegration", "The registered application name belongs to another registration.");
        return false;
    }
    for (const QString &extension : extensions) {
        const QString progPath = registryPath(progId(extension));
        if (keyExists(progPath) && !isOwnedProgId(progPath)) {
            *error = QCoreApplication::translate("OsIntegration", "A KetupaView ProgID name is already owned by another registration.");
            return false;
        }
    }
    if (setString(capabilities, ownerValueName(), executable_) != ERROR_SUCCESS) {
        *error = QCoreApplication::translate("OsIntegration", "Could not record the portable registration owner.");
        return false;
    }
    const QString icon = QStringLiteral("\"") + executable_ + QStringLiteral("\",0");
    const QString command = QStringLiteral("\"") + executable_ + QStringLiteral("\" -- \"%1\"");
    for (const QString &extension : extensions) {
        const QString prog = progId(extension);
        const QString progPath = registryPath(prog);
        if (setString(progPath, {}, ketupaview::i18n::translateForSystem(
                                        "OsIntegration", ProgIdDescription)) != ERROR_SUCCESS ||
            setString(progPath, ownerValueName(), executable_) != ERROR_SUCCESS ||
            setString(progPath + QStringLiteral("\\DefaultIcon"), {}, icon) != ERROR_SUCCESS ||
            setString(progPath + QStringLiteral("\\shell\\open\\command"), {}, command) !=
                ERROR_SUCCESS ||
            setString(fileAssociations, QStringLiteral(".") + extension, prog) != ERROR_SUCCESS ||
            setEmptyValue(openWithProgIdsPath(extension), prog) != ERROR_SUCCESS) {
            *error = QCoreApplication::translate("OsIntegration", "Could not add an Open With image-handler entry.");
            return false;
        }
    }
    const LSTATUS status = setString(registrationPath, applicationName, capabilities);
    if (status != ERROR_SUCCESS) {
        *error = registryError(status);
        return false;
    }
    return true;
}

} // namespace ketupaview::platform::windows_detail

#endif // Q_OS_WIN
