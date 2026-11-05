#include "windows_registry.h"

#include <cstring>

namespace ketupaview::platform::windows_detail {

QString registryStringFromData(const QByteArray &data)
{
    // Registry data need not be NUL-terminated and may even have an odd byte
    // length, so read whole UTF-16 code units by length, then drop the
    // terminator(s) a well-formed value carries.
    QString text(data.size() / 2, Qt::Uninitialized);
    std::memcpy(text.data(), data.constData(), static_cast<std::size_t>(text.size()) * 2);
    qsizetype length = text.size();
    while (length > 0 && text.at(length - 1).isNull()) {
        --length;
    }
    text.truncate(length);
    return text;
}

} // namespace ketupaview::platform::windows_detail

#ifdef Q_OS_WIN

#include <QCoreApplication>
#include <QSettings>

#include <memory>
#include <string>
#include <utility>

namespace ketupaview::platform::windows_detail {
namespace {

thread_local QString registryTestFile;
thread_local std::unique_ptr<QSettings> registryTestSettings;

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

} // namespace

QString registryError(LSTATUS status)
{
    return QCoreApplication::translate("OsIntegration", "Windows registration failed (registry status %1).")
        .arg(static_cast<qulonglong>(status));
}

RegistryTestScope::RegistryTestScope(const QString &path)
    : previous_(registryTestFile)
    , previousSettings_(std::move(registryTestSettings))
{
    registryTestFile = path;
    if (!path.isEmpty()) {
        registryTestSettings = std::make_unique<QSettings>(path, QSettings::IniFormat);
    }
}

RegistryTestScope::~RegistryTestScope()
{
    if (registryTestSettings) {
        registryTestSettings->sync();
    }
    registryTestSettings = std::move(previousSettings_);
    registryTestFile = std::move(previous_);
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
            result.string = registryStringFromData(data.left(static_cast<qsizetype>(bytes)));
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

} // namespace ketupaview::platform::windows_detail

#endif // Q_OS_WIN
