#include "windows_integration.h"

#ifdef Q_OS_WIN

#include <QCryptographicHash>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>

#include <windows.h>

#include <memory>
#include <utility>

namespace ketupaview::platform {
namespace {

constexpr auto registeredApplicationsKey = "Software\\RegisteredApplications";
constexpr auto ownerValue = L"KetupaViewOwner";
constexpr auto contextDigestValue = L"KetupaViewEntryHash";

thread_local QString registryTestFile;
thread_local std::unique_ptr<QSettings> registryTestSettings;

class RegistryTestScope final {
public:
    explicit RegistryTestScope(const QString &path)
        : previous_(registryTestFile)
        , previousSettings_(std::move(registryTestSettings))
    {
        registryTestFile = path;
        if (!path.isEmpty()) {
            registryTestSettings = std::make_unique<QSettings>(path, QSettings::IniFormat);
        }
    }
    ~RegistryTestScope()
    {
        if (registryTestSettings) {
            registryTestSettings->sync();
        }
        registryTestSettings = std::move(previousSettings_);
        registryTestFile = std::move(previous_);
    }
private:
    QString previous_;
    std::unique_ptr<QSettings> previousSettings_;
};

QSettings &registryTestStore()
{
    return *registryTestSettings;
}

QString testKeyPath(const QString &path, const QString &name)
{
    QString normalized = path;
    normalized.replace(QLatin1Char('\\'), QLatin1Char('/'));
    return normalized + QLatin1Char('/') +
           (name.isEmpty() ? QStringLiteral("__default_value__") : name);
}

struct RegistryValue final {
    bool exists = false;
    DWORD type = 0;
    QString string;
};

QString registryError(LSTATUS status)
{
    return QCoreApplication::translate("OsIntegration", "Windows registration failed (registry status %1).")
        .arg(static_cast<qulonglong>(status));
}

QString normalizedExecutable(const IntegrationOptions &options)
{
    const QFileInfo info(options.executablePath);
    return QDir::toNativeSeparators(info.canonicalFilePath().isEmpty()
                                        ? info.absoluteFilePath()
                                        : info.canonicalFilePath());
}

QString executableId(const IntegrationOptions &options)
{
    return QString::fromLatin1(QCryptographicHash::hash(normalizedExecutable(options).toCaseFolded().toUtf8(),
                                                        QCryptographicHash::Sha256).toHex().left(16));
}

QString progId(const QString &extension, const IntegrationOptions &options)
{
    return QStringLiteral("KetupaView.Portable.") + executableId(options) +
           QLatin1Char('.') + extension;
}

QString registryPath(const QString &path)
{
    return QStringLiteral("Software\\Classes\\") + path;
}

RegistryValue readValue(const QString &path, const QString &name)
{
    RegistryValue result;
    if (!registryTestFile.isEmpty()) {
        QSettings &store = registryTestStore();
        const QString key = testKeyPath(path, name);
        result.exists = store.contains(key);
        if (result.exists) {
            const QVariant value = store.value(key);
            result.string = value.toString();
            result.type = result.string == QStringLiteral("__KETUPAVIEW_REG_NONE__")
                              ? REG_NONE : REG_SZ;
        }
        return result;
    }
    HKEY key = nullptr;
    const std::wstring widePath = path.toStdWString();
    if (RegOpenKeyExW(HKEY_CURRENT_USER, widePath.c_str(), 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) {
        return result;
    }
    const std::wstring wideName = name.toStdWString();
    DWORD bytes = 0;
    LSTATUS status = RegQueryValueExW(key, wideName.empty() ? nullptr : wideName.c_str(), nullptr,
                                     &result.type, nullptr, &bytes);
    if (status == ERROR_SUCCESS) {
        result.exists = true;
        QByteArray data(static_cast<qsizetype>(bytes), Qt::Uninitialized);
        status = RegQueryValueExW(key, wideName.empty() ? nullptr : wideName.c_str(), nullptr,
                                  &result.type, reinterpret_cast<BYTE *>(data.data()), &bytes);
        if (status == ERROR_SUCCESS && (result.type == REG_SZ || result.type == REG_EXPAND_SZ)) {
            result.string = QString::fromWCharArray(reinterpret_cast<const wchar_t *>(data.constData()));
        }
    }
    RegCloseKey(key);
    return result;
}

LSTATUS setString(const QString &path, const QString &name, const QString &value)
{
    if (!registryTestFile.isEmpty()) {
        QSettings &store = registryTestStore();
        store.setValue(testKeyPath(path, name), value);
        return store.status() == QSettings::NoError ? ERROR_SUCCESS : ERROR_ACCESS_DENIED;
    }
    HKEY key = nullptr;
    DWORD disposition = 0;
    const std::wstring widePath = path.toStdWString();
    LSTATUS status = RegCreateKeyExW(HKEY_CURRENT_USER, widePath.c_str(), 0, nullptr,
        REG_OPTION_NON_VOLATILE, KEY_SET_VALUE | KEY_QUERY_VALUE, nullptr, &key, &disposition);
    if (status != ERROR_SUCCESS) {
        return status;
    }
    const std::wstring wideName = name.toStdWString();
    const std::wstring wideValue = value.toStdWString();
    status = RegSetValueExW(key, wideName.empty() ? nullptr : wideName.c_str(), 0, REG_SZ,
        reinterpret_cast<const BYTE *>(wideValue.c_str()),
        static_cast<DWORD>((wideValue.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(key);
    return status;
}

LSTATUS setEmptyValue(const QString &path, const QString &name)
{
    if (!registryTestFile.isEmpty()) {
        QSettings &store = registryTestStore();
        store.setValue(testKeyPath(path, name), QStringLiteral("__KETUPAVIEW_REG_NONE__"));
        return store.status() == QSettings::NoError ? ERROR_SUCCESS : ERROR_ACCESS_DENIED;
    }
    HKEY key = nullptr;
    DWORD disposition = 0;
    const std::wstring widePath = path.toStdWString();
    LSTATUS status = RegCreateKeyExW(HKEY_CURRENT_USER, widePath.c_str(), 0, nullptr,
        REG_OPTION_NON_VOLATILE, KEY_SET_VALUE | KEY_QUERY_VALUE, nullptr, &key, &disposition);
    if (status != ERROR_SUCCESS) {
        return status;
    }
    const std::wstring wideName = name.toStdWString();
    status = RegSetValueExW(key, wideName.c_str(), 0, REG_NONE, nullptr, 0);
    RegCloseKey(key);
    return status;
}

LSTATUS deleteValue(const QString &path, const QString &name)
{
    if (!registryTestFile.isEmpty()) {
        QSettings &store = registryTestStore();
        store.remove(testKeyPath(path, name));
        return store.status() == QSettings::NoError ? ERROR_SUCCESS : ERROR_ACCESS_DENIED;
    }
    HKEY key = nullptr;
    const std::wstring widePath = path.toStdWString();
    LSTATUS status = RegOpenKeyExW(HKEY_CURRENT_USER, widePath.c_str(), 0, KEY_SET_VALUE, &key);
    if (status == ERROR_FILE_NOT_FOUND) {
        return ERROR_SUCCESS;
    }
    if (status != ERROR_SUCCESS) {
        return status;
    }
    const std::wstring wideName = name.toStdWString();
    status = RegDeleteValueW(key, wideName.c_str());
    RegCloseKey(key);
    return status == ERROR_FILE_NOT_FOUND ? ERROR_SUCCESS : status;
}

LSTATUS deleteTree(const QString &path)
{
    if (!registryTestFile.isEmpty()) {
        QSettings &store = registryTestStore();
        QString normalized = path;
        normalized.replace(QLatin1Char('\\'), QLatin1Char('/'));
        store.remove(normalized);
        return store.status() == QSettings::NoError ? ERROR_SUCCESS : ERROR_ACCESS_DENIED;
    }
    const std::wstring widePath = path.toStdWString();
    const LSTATUS status = RegDeleteTreeW(HKEY_CURRENT_USER, widePath.c_str());
    return status == ERROR_FILE_NOT_FOUND ? ERROR_SUCCESS : status;
}

bool keyExists(const QString &path)
{
    if (!registryTestFile.isEmpty()) {
        QSettings &store = registryTestStore();
        QString normalized = path;
        normalized.replace(QLatin1Char('\\'), QLatin1Char('/'));
        const QString prefix = normalized + QLatin1Char('/');
        for (const QString &key : store.allKeys()) {
            if (key.startsWith(prefix)) return true;
        }
        return false;
    }
    HKEY key = nullptr;
    const std::wstring widePath = path.toStdWString();
    const LSTATUS status = RegOpenKeyExW(HKEY_CURRENT_USER, widePath.c_str(), 0, KEY_READ, &key);
    if (status == ERROR_SUCCESS) {
        RegCloseKey(key);
        return true;
    }
    return false;
}

QStringList registryValueNames(const QString &path)
{
    QStringList names;
    if (!registryTestFile.isEmpty()) {
        QSettings &store = registryTestStore();
        QString normalized = path;
        normalized.replace(QLatin1Char('\\'), QLatin1Char('/'));
        store.beginGroup(normalized);
        names = store.childKeys();
        names.removeAll(QStringLiteral("__default_value__"));
        store.endGroup();
        return names;
    }
    HKEY key = nullptr;
    const std::wstring widePath = path.toStdWString();
    if (RegOpenKeyExW(HKEY_CURRENT_USER, widePath.c_str(), 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) {
        return names;
    }
    for (DWORD index = 0; ; ++index) {
        std::wstring name(32768, L'\0');
        DWORD length = static_cast<DWORD>(name.size());
        const LSTATUS status = RegEnumValueW(key, index, name.data(), &length, nullptr, nullptr,
                                             nullptr, nullptr);
        if (status != ERROR_SUCCESS) {
            break;
        }
        names.append(QString::fromWCharArray(name.data(), static_cast<qsizetype>(length)));
    }
    RegCloseKey(key);
    return names;
}

QStringList registrySubKeyNames(const QString &path)
{
    QStringList names;
    if (!registryTestFile.isEmpty()) {
        QSettings &store = registryTestStore();
        QString normalized = path;
        normalized.replace(QLatin1Char('\\'), QLatin1Char('/'));
        const QString prefix = normalized + QLatin1Char('/');
        for (const QString &key : store.allKeys()) {
            if (!key.startsWith(prefix)) {
                continue;
            }
            const QString remaining = key.mid(prefix.size());
            const qsizetype slash = remaining.indexOf(QLatin1Char('/'));
            if (slash > 0) {
                const QString name = remaining.left(slash);
                if (!names.contains(name)) {
                    names.append(name);
                }
            }
        }
        return names;
    }
    HKEY key = nullptr;
    const std::wstring widePath = path.toStdWString();
    if (RegOpenKeyExW(HKEY_CURRENT_USER, widePath.c_str(), 0, KEY_ENUMERATE_SUB_KEYS, &key) != ERROR_SUCCESS) {
        return names;
    }
    for (DWORD index = 0; ; ++index) {
        std::wstring name(32768, L'\0');
        DWORD length = static_cast<DWORD>(name.size());
        const LSTATUS status = RegEnumKeyExW(key, index, name.data(), &length, nullptr, nullptr,
                                             nullptr, nullptr);
        if (status != ERROR_SUCCESS) {
            break;
        }
        names.append(QString::fromWCharArray(name.data(), static_cast<qsizetype>(length)));
    }
    RegCloseKey(key);
    return names;
}

QStringList readCatalogExtensions(const QString &group)
{
    QFile file(QStringLiteral(":/integration/file-types.json"));
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
    if (group == QStringLiteral("handler")) {
        QStringList values;
        for (const QJsonValue &item : root.value(QStringLiteral("fileHandlerExtensions")).toArray()) {
            values.append(item.toString());
        }
        return values;
    }
    const QJsonObject groups = root.value(QStringLiteral("contextGroups")).toObject();
    const QString key = group == QStringLiteral("images-cbz") ? QStringLiteral("imagesAndCbz")
                      : group == QStringLiteral("zip-7z") ? QStringLiteral("zipAnd7z")
                                                         : QStringLiteral("folders");
    QStringList values;
    for (const QJsonValue &item : groups.value(key).toObject().value(QStringLiteral("extensions")).toArray()) {
        values.append(item.toString());
    }
    return values;
}

QString contextKey(IntegrationFeature feature, const QString &extension,
                   const IntegrationOptions &options)
{
    const QString id = QStringLiteral("KetupaView.ViewWithKetupaView.") + executableId(options);
    if (feature == IntegrationFeature::FolderContextMenu) {
        return registryPath(QStringLiteral("Directory\\shell\\") + id);
    }
    return registryPath(QStringLiteral("SystemFileAssociations\\.") + extension +
                         QStringLiteral("\\shell\\") + id);
}

bool isOwned(const QString &path, const IntegrationOptions &options)
{
    const RegistryValue value = readValue(path, QString::fromWCharArray(ownerValue));
    return value.exists && value.string.compare(normalizedExecutable(options), Qt::CaseInsensitive) == 0;
}

QString contextEntryDigest(const QString &path)
{
    const QString owner = readValue(path, QString::fromWCharArray(ownerValue)).string;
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

bool contextDigestMatchesOwner(const QString &path, const QString &owner)
{
    const QString actualOwner = readValue(path, QString::fromWCharArray(ownerValue)).string;
    if (actualOwner.compare(owner, Qt::CaseInsensitive) != 0) {
        return false;
    }
    const QString expected = contextEntryDigest(path);
    const QString stored = readValue(path, QString::fromWCharArray(contextDigestValue)).string;
    return !expected.isEmpty() && stored == expected;
}

bool isOwnedContextEntry(const QString &path, const IntegrationOptions &options)
{
    return contextDigestMatchesOwner(path, normalizedExecutable(options));
}

bool portableProgIdMatches(const QString &path, const QString &owner)
{
    const QString description = readValue(path, {}).string;
    const QString icon = readValue(path + QStringLiteral("\\DefaultIcon"), {}).string;
    const QString command = readValue(path + QStringLiteral("\\shell\\open\\command"), {}).string;
    return description == QStringLiteral("KetupaView image viewer") &&
           icon == QStringLiteral("\"") + owner + QStringLiteral("\",0") &&
           command == QStringLiteral("\"") + owner + QStringLiteral("\" -- \"%1\"");
}

bool isOwnedPortableProgId(const QString &path, const IntegrationOptions &options)
{
    const QString owner = readValue(path, QString::fromWCharArray(ownerValue)).string;
    return !owner.isEmpty() &&
           owner.compare(normalizedExecutable(options), Qt::CaseInsensitive) == 0 &&
           portableProgIdMatches(path, owner);
}

bool applyContextVerb(const QString &path, const QString &extension, bool enabled,
                      const IntegrationOptions &options, QString *error)
{
    if (!enabled) {
        if (!keyExists(path)) {
            return true;
        }
        if (!isOwnedContextEntry(path, options)) {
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
    if (keyExists(path) && !isOwnedContextEntry(path, options)) {
        *error = QCoreApplication::translate("OsIntegration", "A Windows context-menu entry already exists and was left unchanged.");
        return false;
    }
    const QString label = QCoreApplication::translate("OsIntegration", "View with KetupaView");
    const QString icon = normalizedExecutable(options) + QStringLiteral(",0");
    // Player makes Explorer invoke one process. %1 passes the first selected
    // item only, matching KetupaView's command-line selection policy.
    const QString command = QStringLiteral("\"") + normalizedExecutable(options) +
                            QStringLiteral("\" -- \"%1\"");
    const QList<QPair<QString, QString>> values{
        {QString::fromWCharArray(ownerValue), normalizedExecutable(options)},
        {QStringLiteral("MUIVerb"), label},
        {QStringLiteral("Icon"), icon},
        {QStringLiteral("MultiSelectModel"), QStringLiteral("Player")},
        {QStringLiteral("command\\"), command}};
    for (const auto &entry : values) {
        const QString key = entry.first == QStringLiteral("command\\")
                                ? path + QStringLiteral("\\command") : path;
        const QString name = entry.first == QStringLiteral("command\\") ? QString() : entry.first;
        const LSTATUS status = setString(key, name, entry.second);
        if (status != ERROR_SUCCESS) {
            *error = registryError(status);
            return false;
        }
    }
    const QString digest = contextEntryDigest(path);
    if (digest.isEmpty() ||
        setString(path, QString::fromWCharArray(contextDigestValue), digest) != ERROR_SUCCESS) {
        *error = QCoreApplication::translate("OsIntegration", "Could not verify ownership of the Windows context-menu entry.");
        return false;
    }
    Q_UNUSED(extension);
    return true;
}

bool removeStalePortableAssociations(const IntegrationOptions &options, QString *error)
{
    const QString registrationPath = QString::fromLatin1(registeredApplicationsKey);
    const QString currentName = QStringLiteral("KetupaView.Portable.") + executableId(options);
    for (const QString &name : registryValueNames(registrationPath)) {
        if (!name.startsWith(QStringLiteral("KetupaView.Portable.")) || name == currentName) {
            continue;
        }
        const RegistryValue registered = readValue(registrationPath, name);
        const QString suffix = name.mid(QStringLiteral("KetupaView.Portable.").size());
        const QString expectedCapabilities = QStringLiteral("Software\\KetupaView\\Capabilities\\") + suffix;
        if (!registered.exists || registered.string != expectedCapabilities) {
            continue;
        }
        const QString owner = readValue(registered.string,
                                        QString::fromWCharArray(ownerValue)).string;
        if (owner.isEmpty() || QFileInfo::exists(owner)) {
            continue;
        }
        const QString fileAssociations = registered.string + QStringLiteral("\\FileAssociations");
        const QStringList extensions = registryValueNames(fileAssociations);
        for (const QString &extension : extensions) {
            const QString prog = readValue(fileAssociations, extension).string;
            const QString progPath = registryPath(prog);
            const RegistryValue progOwner = readValue(progPath, QString::fromWCharArray(ownerValue));
            if (!progOwner.exists || progOwner.string.compare(owner, Qt::CaseInsensitive) != 0 ||
                !portableProgIdMatches(progPath, owner)) {
                *error = QCoreApplication::translate("OsIntegration", "A stale portable registration contains a modified ProgID; it was left untouched.");
                return false;
            }
        }
        for (const QString &extension : extensions) {
            const QString prog = readValue(fileAssociations, extension).string;
            const QString openWith = registryPath(QStringLiteral(".") + extension +
                                                   QStringLiteral("\\OpenWithProgids"));
            if (deleteValue(openWith, prog) != ERROR_SUCCESS ||
                deleteTree(registryPath(prog)) != ERROR_SUCCESS) {
                *error = QCoreApplication::translate("OsIntegration", "Could not remove a stale portable image-handler entry.");
                return false;
            }
        }
        if (deleteTree(registered.string) != ERROR_SUCCESS ||
            deleteValue(registrationPath, name) != ERROR_SUCCESS) {
            *error = QCoreApplication::translate("OsIntegration", "Could not remove stale portable application capabilities.");
            return false;
        }
    }
    return true;
}

bool stalePortableAssociationExists(const IntegrationOptions &options)
{
    const QString registrationPath = QString::fromLatin1(registeredApplicationsKey);
    const QString currentName = QStringLiteral("KetupaView.Portable.") + executableId(options);
    for (const QString &name : registryValueNames(registrationPath)) {
        if (!name.startsWith(QStringLiteral("KetupaView.Portable.")) || name == currentName) {
            continue;
        }
        const RegistryValue registered = readValue(registrationPath, name);
        const QString suffix = name.mid(QStringLiteral("KetupaView.Portable.").size());
        if (registered.string != QStringLiteral("Software\\KetupaView\\Capabilities\\") + suffix) {
            continue;
        }
        const QString owner = readValue(registered.string,
                                       QString::fromWCharArray(ownerValue)).string;
        if (!owner.isEmpty() && !QFileInfo::exists(owner)) {
            return true;
        }
    }
    return false;
}

QString contextShellRoot(IntegrationFeature feature, const QString &extension)
{
    if (feature == IntegrationFeature::FolderContextMenu) {
        return registryPath(QStringLiteral("Directory\\shell"));
    }
    return registryPath(QStringLiteral("SystemFileAssociations\\.") + extension +
                         QStringLiteral("\\shell"));
}

bool staleContextVerbExists(IntegrationFeature feature, const QString &extension,
                            const IntegrationOptions &options)
{
    const QString currentSuffix = QStringLiteral("KetupaView.ViewWithKetupaView.") + executableId(options);
    for (const QString &name : registrySubKeyNames(contextShellRoot(feature, extension))) {
        if (!name.startsWith(QStringLiteral("KetupaView.ViewWithKetupaView.")) || name == currentSuffix) {
            continue;
        }
        const QString path = contextShellRoot(feature, extension) + QLatin1Char('\\') + name;
        const QString owner = readValue(path, QString::fromWCharArray(ownerValue)).string;
        if (!owner.isEmpty() && !QFileInfo::exists(owner)) {
            return true;
        }
    }
    return false;
}

bool removeStaleContextVerbs(IntegrationFeature feature, const QString &extension,
                             const IntegrationOptions &options, QString *error)
{
    const QString currentSuffix = QStringLiteral("KetupaView.ViewWithKetupaView.") + executableId(options);
    const QString root = contextShellRoot(feature, extension);
    for (const QString &name : registrySubKeyNames(root)) {
        if (!name.startsWith(QStringLiteral("KetupaView.ViewWithKetupaView.")) || name == currentSuffix) {
            continue;
        }
        const QString path = root + QLatin1Char('\\') + name;
        const QString owner = readValue(path, QString::fromWCharArray(ownerValue)).string;
        if (owner.isEmpty() || QFileInfo::exists(owner)) {
            continue;
        }
        const QString command = readValue(path + QStringLiteral("\\command"), {}).string;
        const QString expectedLegacy = QStringLiteral("\"") + owner + QStringLiteral("\" -- %*");
        const QString expectedFirstItem = QStringLiteral("\"") + owner +
                                           QStringLiteral("\" -- \"%1\"");
        if (command != expectedLegacy && command != expectedFirstItem) {
            *error = QCoreApplication::translate("OsIntegration", "A stale Explorer verb was modified; it was left untouched.");
            return false;
        }
        if (!contextDigestMatchesOwner(path, owner)) {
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

bool applyAssociation(bool enabled, const IntegrationOptions &options, QString *error)
{
    if (options.windowsInstalled) {
        *error = QCoreApplication::translate("OsIntegration", "Image, CBZ and CBR handlers are managed by the KetupaView installer.");
        return false;
    }
    const QString id = executableId(options);
    const QString applicationName = QStringLiteral("KetupaView.Portable.") + id;
    const QString capabilities = QStringLiteral("Software\\KetupaView\\Capabilities\\") + id;
    const QString applicationPath = QStringLiteral("Software\\KetupaView\\Capabilities\\") + id +
                                    QStringLiteral("\\FileAssociations");
    const QString registrationPath = QString::fromLatin1(registeredApplicationsKey);
    const QString capabilitiesReference = QStringLiteral("Software\\KetupaView\\Capabilities\\") + id;
    const QStringList extensions = readCatalogExtensions(QStringLiteral("handler"));
    if (!enabled) {
        const RegistryValue appValue = readValue(registrationPath, applicationName);
        if (appValue.exists && appValue.string != capabilitiesReference) {
            *error = QCoreApplication::translate("OsIntegration", "The registered application value changed; it was left untouched.");
            return false;
        }
        for (const QString &extension : extensions) {
            const QString prog = progId(extension, options);
            const QString progPath = registryPath(prog);
            if (keyExists(progPath) && !isOwnedPortableProgId(progPath, options)) {
                *error = QCoreApplication::translate("OsIntegration", "A KetupaView ProgID was modified by another owner; it was left untouched.");
                return false;
            }
        }
        for (const QString &extension : extensions) {
            const QString prog = progId(extension, options);
            const QString openWith = registryPath(QStringLiteral(".") + extension +
                                                   QStringLiteral("\\OpenWithProgids"));
            if (deleteValue(openWith, prog) != ERROR_SUCCESS ||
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

    if (!removeStalePortableAssociations(options, error)) {
        return false;
    }
    const RegistryValue existing = readValue(registrationPath, applicationName);
    if (existing.exists && existing.string != capabilitiesReference) {
        *error = QCoreApplication::translate("OsIntegration", "The registered application name belongs to another registration.");
        return false;
    }
    for (const QString &extension : extensions) {
        const QString prog = progId(extension, options);
        const QString progPath = registryPath(prog);
        if (keyExists(progPath) && !isOwnedPortableProgId(progPath, options)) {
            *error = QCoreApplication::translate("OsIntegration", "A KetupaView ProgID name is already owned by another registration.");
            return false;
        }
    }
    const QString exe = normalizedExecutable(options);
    if (setString(capabilities, QString::fromWCharArray(ownerValue), exe) != ERROR_SUCCESS) {
        *error = QCoreApplication::translate("OsIntegration", "Could not record the portable registration owner.");
        return false;
    }
    for (const QString &extension : extensions) {
        const QString prog = progId(extension, options);
        const QString progPath = registryPath(prog);
        const QStringList values{
            progPath, progPath + QStringLiteral("\\DefaultIcon"),
            progPath + QStringLiteral("\\shell\\open\\command")};
        const QString icon = QStringLiteral("\"") + exe + QStringLiteral("\",0");
        const QString command = QStringLiteral("\"") + exe + QStringLiteral("\" -- \"%1\"");
        if (setString(progPath, {}, QStringLiteral("KetupaView image viewer")) != ERROR_SUCCESS ||
            setString(progPath, QString::fromWCharArray(ownerValue), exe) != ERROR_SUCCESS ||
            setString(values.at(1), {}, icon) != ERROR_SUCCESS ||
            setString(values.at(2), {}, command.arg(QStringLiteral("%1"))) != ERROR_SUCCESS ||
            setString(applicationPath, QStringLiteral(".") + extension, prog) != ERROR_SUCCESS ||
            setEmptyValue(registryPath(QStringLiteral(".") + extension +
                                       QStringLiteral("\\OpenWithProgids")), prog) != ERROR_SUCCESS) {
            *error = QCoreApplication::translate("OsIntegration", "Could not add an Open With image-handler entry.");
            return false;
        }
    }
    const LSTATUS status = setString(registrationPath, applicationName, capabilitiesReference);
    if (status != ERROR_SUCCESS) {
        *error = registryError(status);
        return false;
    }
    return true;
}

QStringList extensionsFor(IntegrationFeature feature)
{
    if (feature == IntegrationFeature::ImageAndCbzContextMenu) {
        return readCatalogExtensions(QStringLiteral("images-cbz"));
    }
    if (feature == IntegrationFeature::ZipAnd7zContextMenu) {
        return readCatalogExtensions(QStringLiteral("zip-7z"));
    }
    return {};
}

} // namespace

bool isWindowsInstalledRegistration(const QString &executablePath)
{
    const QString executable = QDir::toNativeSeparators(QFileInfo(executablePath).absoluteFilePath());
    const std::wstring keyPath = L"Software\\KetupaView\\Installations\\Installed";
    const std::wstring valueName = L"InstallPath";
    for (HKEY hive : {HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE}) {
        HKEY key = nullptr;
        if (RegOpenKeyExW(hive, keyPath.c_str(), 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) {
            continue;
        }
        DWORD type = 0;
        DWORD bytes = 0;
        LSTATUS status = RegQueryValueExW(key, valueName.c_str(), nullptr, &type, nullptr, &bytes);
        if (status == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ) && bytes > 0) {
            std::wstring value(static_cast<std::size_t>(bytes / sizeof(wchar_t)), L'\0');
            status = RegQueryValueExW(key, valueName.c_str(), nullptr, &type,
                reinterpret_cast<BYTE *>(value.data()), &bytes);
            RegCloseKey(key);
            if (status == ERROR_SUCCESS) {
                while (!value.empty() && value.back() == L'\0') value.pop_back();
                const QString installPath = QDir::toNativeSeparators(
                    QString::fromWCharArray(value.data(), static_cast<qsizetype>(value.size())));
                const QString installExecutable = QDir::toNativeSeparators(
                    QDir(installPath).filePath(QStringLiteral("ketupaview.exe")));
                if (installExecutable.compare(executable, Qt::CaseInsensitive) == 0) {
                    return true;
                }
            }
            continue;
        }
        RegCloseKey(key);
    }
    return false;
}

QVector<IntegrationState> inspectWindowsIntegrations(const IntegrationOptions &options)
{
    const RegistryTestScope registryScope(options.registryTestFile);
    QVector<IntegrationState> states;
    const QString launcher = normalizedExecutable(options);
    const bool available = QFileInfo(launcher).isExecutable();
    const QString appName = QStringLiteral("KetupaView.Portable.") + executableId(options);
    const bool association = readValue(QString::fromLatin1(registeredApplicationsKey), appName).exists;
    if (options.windowsInstalled) {
        states.append({IntegrationFeature::ImageAndCbzAssociation,
                       IntegrationStatus::PackageManaged, true, false,
                        QCoreApplication::translate("OsIntegration", "Image, CBZ and CBR Open With registration is managed by the installer.")});
    } else {
        const bool stale = stalePortableAssociationExists(options);
        states.append({IntegrationFeature::ImageAndCbzAssociation,
            association ? IntegrationStatus::Enabled : stale ? IntegrationStatus::NeedsRepair
                                                              : available ? IntegrationStatus::Available
                                                                          : IntegrationStatus::Unsupported,
            association, available,
            stale ? QCoreApplication::translate("OsIntegration", "A moved portable registration was found; enabling this entry will remove only stale records whose executable is missing.")
                  : QCoreApplication::translate("OsIntegration", "Registers an Open With candidate only; the user's default and UserChoice are never written.")});
    }
    for (IntegrationFeature feature : {IntegrationFeature::ImageAndCbzContextMenu,
                                       IntegrationFeature::ZipAnd7zContextMenu,
                                       IntegrationFeature::FolderContextMenu}) {
        const QStringList extensions = extensionsFor(feature);
        QStringList keys;
        if (feature == IntegrationFeature::FolderContextMenu) {
            keys.append(contextKey(feature, {}, options));
        } else {
            for (const QString &extension : extensions) {
                keys.append(contextKey(feature, extension, options));
            }
        }
        int present = 0;
        bool conflict = false;
        bool stale = false;
        for (const QString &key : keys) {
            if (keyExists(key)) {
                ++present;
                conflict = conflict || !isOwnedContextEntry(key, options);
            }
        }
        for (const QString &extension : extensions) {
            stale = stale || staleContextVerbExists(feature, extension, options);
        }
        if (feature == IntegrationFeature::FolderContextMenu) {
            stale = stale || staleContextVerbExists(feature, {}, options);
        }
        const bool enabled = present == keys.size() && !keys.isEmpty() && !conflict;
        const IntegrationStatus status = conflict ? IntegrationStatus::Conflict
            : enabled ? IntegrationStatus::Enabled
            : stale ? IntegrationStatus::NeedsRepair
            : present > 0 ? IntegrationStatus::NeedsRepair
            : available ? IntegrationStatus::Available : IntegrationStatus::Unsupported;
        states.append({feature, status, enabled, available && !conflict,
                       stale ? QCoreApplication::translate("OsIntegration", "A moved portable Explorer verb was found; enabling this group will remove only stale entries whose executable is missing.")
                             : QCoreApplication::translate("OsIntegration", "Uses a per-user legacy Explorer verb. Windows 11 shows it under Show more options; multi-selection behavior still needs VM verification.")});
    }
    return states;
}

QVector<IntegrationResult> applyWindowsIntegrations(const IntegrationOptions &options,
                                                     const QVector<IntegrationRequest> &requests)
{
    const RegistryTestScope registryScope(options.registryTestFile);
    QVector<IntegrationResult> results;
    const QString executable = normalizedExecutable(options);
    for (const IntegrationRequest &request : requests) {
        QString error;
        bool success = false;
        if (request.feature == IntegrationFeature::ImageAndCbzAssociation) {
            success = applyAssociation(request.enabled, options, &error);
        } else {
            QStringList extensions = extensionsFor(request.feature);
            if (request.feature == IntegrationFeature::FolderContextMenu) {
                extensions = {QString()};
            }
            success = !extensions.isEmpty();
            for (const QString &extension : extensions) {
                if (request.enabled &&
                    !removeStaleContextVerbs(request.feature, extension, options, &error)) {
                    success = false;
                    break;
                }
                const QString path = contextKey(request.feature, extension, options);
                if (!applyContextVerb(path, extension, request.enabled, options, &error)) {
                    success = false;
                    break;
                }
            }
        }
        results.append({request.feature, success, error});
    }
    Q_UNUSED(executable);
    return results;
}

} // namespace ketupaview::platform

#endif // Q_OS_WIN
