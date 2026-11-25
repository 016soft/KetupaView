#pragma once

// Named Win32 mutexes shared with packaging/windows/inno/ketupaview.iss.
//
// The installer mutex (Inno Setup's AppMutex): setup refuses to install or
// uninstall while a KetupaView process holds it. Each process holds it from
// startup until it exits; it does not prevent several instances.
//
// The self-update mutex: a process that starts the installer to update itself
// holds it until it exits, and the installer waits for it to disappear before
// replacing any file. No-ops on other platforms.

namespace ketupaview::platform {

void acquireInstallerAppMutex();

// Before starting the installer for a self-update: lets go of the installer
// mutex and holds the self-update mutex until this process exits. Returns
// false, changing nothing, while another KetupaView process is running (the
// installer would refuse to run).
[[nodiscard]] bool handOverToInstaller();
// Undoes handOverToInstaller() when the installer could not be started.
void takeBackFromInstaller();

} // namespace ketupaview::platform
