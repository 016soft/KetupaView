#pragma once

#include <QByteArray>
#include <QString>
#include <QtGlobal>

namespace ketupaview::platform::windows_detail {

// Text of REG_SZ/REG_EXPAND_SZ data as returned by RegQueryValueExW: UTF-16LE
// bytes. Platform-neutral so it can be tested everywhere.
[[nodiscard]] QString registryStringFromData(const QByteArray &data);

} // namespace ketupaview::platform::windows_detail

#ifdef Q_OS_WIN

#include <QSettings>
#include <QString>
#include <QStringList>

#include <memory>

#include <windows.h>

namespace ketupaview::platform::windows_detail {

// Per-user registry access for the Windows integration backend. All paths
// are below HKEY_CURRENT_USER. While a RegistryTestScope with a file is
// active, every call reads and writes that INI file instead of the real
// registry, so automated tests never touch the user's associations.

struct RegistryValue final {
    bool exists = false;
    DWORD type = 0;
    QString string;
};

// Redirects registry access on this thread to an INI file for its lifetime
// (an empty path keeps the real registry). Scopes nest.
class RegistryTestScope final {
public:
    explicit RegistryTestScope(const QString &path);
    ~RegistryTestScope();
    RegistryTestScope(const RegistryTestScope &) = delete;
    RegistryTestScope &operator=(const RegistryTestScope &) = delete;

private:
    QString previous_;
    std::unique_ptr<QSettings> previousSettings_;
};

[[nodiscard]] QString registryError(LSTATUS status);
// "Software\\Classes\\" + path.
[[nodiscard]] QString registryPath(const QString &path);
[[nodiscard]] RegistryValue readValue(const QString &path, const QString &name);
LSTATUS setString(const QString &path, const QString &name, const QString &value);
LSTATUS setEmptyValue(const QString &path, const QString &name);
LSTATUS deleteValue(const QString &path, const QString &name);
LSTATUS deleteTree(const QString &path);
[[nodiscard]] bool keyExists(const QString &path);
[[nodiscard]] QStringList registryValueNames(const QString &path);
[[nodiscard]] QStringList registrySubKeyNames(const QString &path);

} // namespace ketupaview::platform::windows_detail

#endif // Q_OS_WIN
