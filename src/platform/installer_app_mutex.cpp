#include "installer_app_mutex.h"

#include <QtGlobal>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace ketupaview::platform {

#ifdef Q_OS_WIN
namespace {

// Both names must match packaging/windows/inno/ketupaview.iss (AppMutex and
// SelfUpdateMutex).
constexpr wchar_t InstallerMutexName[] =
    L"Local\\KetupaView.Running.B454A651-783F-4A39-8AF1-043EA3C08721";
constexpr wchar_t SelfUpdateMutexName[] =
    L"Local\\KetupaView.SelfUpdate.B454A651-783F-4A39-8AF1-043EA3C08721";
HANDLE installerMutex = nullptr;
HANDLE selfUpdateMutex = nullptr;

void closeHandle(HANDLE &handle)
{
    if (handle != nullptr) {
        ::CloseHandle(handle);
        handle = nullptr;
    }
}

bool mutexExists(const wchar_t *name)
{
    HANDLE handle = ::OpenMutexW(SYNCHRONIZE, FALSE, name);
    if (handle == nullptr) {
        return false;
    }
    ::CloseHandle(handle);
    return true;
}

} // namespace

void acquireInstallerAppMutex()
{
    if (installerMutex == nullptr) {
        installerMutex = ::CreateMutexW(nullptr, FALSE, InstallerMutexName);
    }
}

bool handOverToInstaller()
{
    closeHandle(installerMutex);
    if (mutexExists(InstallerMutexName)) {
        acquireInstallerAppMutex();
        return false;
    }
    if (selfUpdateMutex == nullptr) {
        selfUpdateMutex = ::CreateMutexW(nullptr, FALSE, SelfUpdateMutexName);
    }
    return true;
}

void takeBackFromInstaller()
{
    closeHandle(selfUpdateMutex);
    acquireInstallerAppMutex();
}
#else
void acquireInstallerAppMutex() {}
bool handOverToInstaller()
{
    return true;
}
void takeBackFromInstaller() {}
#endif

} // namespace ketupaview::platform
