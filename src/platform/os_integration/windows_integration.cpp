#include "windows_integration.h"

#ifdef Q_OS_WIN

#include <QDir>
#include <QFileInfo>

#include "windows_context_menu.h"
#include "windows_portable_association.h"
#include "windows_registry.h"

#include <windows.h>

#include <string>

namespace ketupaview::platform {

using namespace windows_detail;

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
    const WindowsContextMenu contextMenu(options);
    return {WindowsPortableAssociation(options).inspect(),
            contextMenu.inspect(IntegrationFeature::ImageAndCbzContextMenu),
            contextMenu.inspect(IntegrationFeature::ZipAnd7zContextMenu),
            contextMenu.inspect(IntegrationFeature::FolderContextMenu)};
}

QVector<IntegrationResult> applyWindowsIntegrations(const IntegrationOptions &options,
                                                     const QVector<IntegrationRequest> &requests)
{
    const RegistryTestScope registryScope(options.registryTestFile);
    const WindowsPortableAssociation association(options);
    const WindowsContextMenu contextMenu(options);
    QVector<IntegrationResult> results;
    for (const IntegrationRequest &request : requests) {
        QString error;
        const bool success = request.feature == IntegrationFeature::ImageAndCbzAssociation
            ? association.apply(request.enabled, &error)
            : contextMenu.apply(request.feature, request.enabled, &error);
        results.append({request.feature, success, error});
    }
    return results;
}

} // namespace ketupaview::platform

#endif // Q_OS_WIN
