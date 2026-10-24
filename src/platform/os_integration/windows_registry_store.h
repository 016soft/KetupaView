#pragma once

#include <QString>
#include <QStringList>

#include <windows.h>

namespace ketupaview::platform::windows_detail {

inline constexpr char RegisteredApplicationsKey[] = "Software\\RegisteredApplications";
inline constexpr wchar_t OwnerValue[] = L"KetupaViewOwner";
inline constexpr wchar_t ContextDigestValue[] = L"KetupaViewEntryHash";

struct RegistryValue final {
    bool exists = false;
    DWORD type = 0;
    QString string;
};

class RegistryTestScope final {
public:
    explicit RegistryTestScope(const QString &path);
    ~RegistryTestScope();

private:
    QString previous_;
};

[[nodiscard]] QString registryError(LSTATUS status);
[[nodiscard]] QString normalizedExecutable(const QString &path);
[[nodiscard]] QString executableId(const QString &path);
[[nodiscard]] QString progId(const QString &extension, const QString &executablePath);
[[nodiscard]] QString registryPath(const QString &path);
[[nodiscard]] RegistryValue readValue(const QString &path, const QString &name);
[[nodiscard]] LSTATUS setString(const QString &path, const QString &name, const QString &value);
[[nodiscard]] LSTATUS setEmptyValue(const QString &path, const QString &name);
[[nodiscard]] LSTATUS deleteValue(const QString &path, const QString &name);
[[nodiscard]] LSTATUS deleteTree(const QString &path);
[[nodiscard]] bool keyExists(const QString &path);
[[nodiscard]] QStringList registryValueNames(const QString &path);
[[nodiscard]] QStringList registrySubKeyNames(const QString &path);

} // namespace ketupaview::platform::windows_detail
