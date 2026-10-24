#include "file_manager_reveal.h"

#include <QDir>
#include <QDesktopServices>
#include <QFileInfo>
#include <QProcess>
#include <QStringList>
#include <QUrl>

#if defined(Q_OS_LINUX)
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#endif

#if defined(Q_OS_WIN)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shlobj.h>
#endif

namespace ketupaview::platform {
namespace {

QUrl containingFolderUrl(const QFileInfo &itemInfo)
{
    return QUrl::fromLocalFile(itemInfo.absolutePath());
}

void openContainingFolder(const QFileInfo &itemInfo)
{
    QDesktopServices::openUrl(containingFolderUrl(itemInfo));
}

#if defined(Q_OS_WIN)
bool selectInWindowsExplorer(const QString &path)
{
    const HRESULT comResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool uninitializeCom = SUCCEEDED(comResult);
    if (FAILED(comResult) && comResult != RPC_E_CHANGED_MODE) {
        return false;
    }

    PIDLIST_ABSOLUTE itemPidl = nullptr;
    HRESULT result = SHParseDisplayName(
        reinterpret_cast<PCWSTR>(path.utf16()), nullptr, &itemPidl, 0, nullptr);
    if (SUCCEEDED(result)) {
        // With cidl == 0, the full PIDL identifies the item to select.
        result = SHOpenFolderAndSelectItems(itemPidl, 0, nullptr, 0);
    }
    if (itemPidl != nullptr) {
        ILFree(itemPidl);
    }
    if (uninitializeCom) {
        CoUninitialize();
    }
    return SUCCEEDED(result);
}

bool selectWithExplorerCommand(const QString &path)
{
    // Explorer's special /select syntax isn't compatible with normal argv quoting.
    QProcess explorer;
    QString program = qEnvironmentVariable("WINDIR");
    if (!program.isEmpty()) {
        program = QDir(program).filePath(QStringLiteral("explorer.exe"));
    } else {
        program = QStringLiteral("explorer.exe");
    }
    explorer.setProgram(program);
    explorer.setNativeArguments(
        QStringLiteral("/select,\"%1\"").arg(QDir::toNativeSeparators(path)));
    return explorer.startDetached();
}
#endif

} // namespace

void showInFolder(const QString &path, QObject *completionContext)
{
    if (path.isEmpty()) {
        return;
    }

    const QFileInfo itemInfo(path);
    const QString absolutePath = itemInfo.absoluteFilePath();

#if defined(Q_OS_WIN)
    if (selectInWindowsExplorer(absolutePath) || selectWithExplorerCommand(absolutePath)) {
        return;
    }
    openContainingFolder(itemInfo);
#elif defined(Q_OS_MACOS)
    if (QProcess::startDetached(QStringLiteral("/usr/bin/open"),
                                {QStringLiteral("-R"), absolutePath})) {
        return;
    }
    openContainingFolder(itemInfo);
#elif defined(Q_OS_LINUX)
    const QDBusConnection sessionBus = QDBusConnection::sessionBus();
    if (!sessionBus.isConnected() || completionContext == nullptr) {
        openContainingFolder(itemInfo);
        return;
    }

    QDBusMessage request = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.FileManager1"),
        QStringLiteral("/org/freedesktop/FileManager1"),
        QStringLiteral("org.freedesktop.FileManager1"), QStringLiteral("ShowItems"));
    request << QStringList{QUrl::fromLocalFile(absolutePath).toString()} << QString();
    auto *watcher = new QDBusPendingCallWatcher(sessionBus.asyncCall(request, 5000),
                                                 completionContext);
    QObject::connect(watcher, &QDBusPendingCallWatcher::finished, completionContext,
                     [watcher, itemInfo] {
        const QDBusPendingReply<> reply = *watcher;
        if (reply.isError()) {
            openContainingFolder(itemInfo);
        }
        watcher->deleteLater();
    });
#else
    Q_UNUSED(completionContext)
    openContainingFolder(itemInfo);
#endif
}

} // namespace ketupaview::platform
