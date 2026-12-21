# Windows VM: guest setup

For developers: step 2 of the Windows VM setup. Install the MSVC, Qt and vcpkg
toolchain and OpenSSH Server inside the Windows VM, preferably with the
bootstrap script. Before this: [Linux host and SSH](host-setup.md). Next:
[build, test and run](usage.md).

## Recommended: standalone automated bootstrap

**No GitHub account or private repository SSH key is required inside Windows.**
From your Arch clone, copy the single file
`scripts/vm/windows/bootstrap-windows-vm.ps1` into the Windows VM using a
USB drive, shared folder, or SPICE clipboard/file transfer after installing
the VirtIO guest tools. No GitHub clone is required in the guest.

On the Windows desktop, run **PowerShell as Administrator**, elevated as the
**same Windows user** that will later run SSH builds. From the folder holding
the copied script:

~~~powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\bootstrap-windows-vm.ps1
~~~

This downloads or verifies **Git, CMake >=3.30, Ninja, Python 3.13, Visual
Studio 2022 Build Tools with the C++ x64 workload, Qt 6.12.0
`msvc2022_64` with Qt Image Formats and its debug TIFF plugin, and vcpkg**
at the `builtin-baseline` commit pinned in `vcpkg.json`. It uses winget
and the open-source aqtinstall tool to download public Windows/Qt packages.
For Qt 6.12 on Windows, aqtinstall **3.3.0 from PyPI is insufficient**:
Qt 6.11+ uses per-architecture repository directories, fixed upstream in
miurahr/aqtinstall PR #1000. The bootstrap pins a verified post-fix upstream
Git commit (076e1659807d0b362a3ed684d54c2e9c775eb9c7), not the
moving default branch. If you previously hit `Failed to locate XML data
for Qt version '6.12.0'`, use the updated bootstrap and rerun without
removing Python or Visual Studio.
It also enables OpenSSH Server and limits its firewall rule to the local
subnet, but installs **no host keys** or GitHub credentials. No private
KetupaView source code is downloaded. Use `-SkipOpenSSH` if you want to
defer SSH provisioning.

### Result and verification

The SDK goes under
`%USERPROFILE%\KetupaViewSDK`, and `QT_MSVC_ROOT` and
`VCPKG_ROOT` are saved as **per-user** environment variables.
No manual VS/Qt/vcpkg download is needed when installation succeeds.
The first install needs Internet access, administrator privileges, disk
space, and a functioning Windows App Installer/winget. If an installer
requires a reboot, reboot and **rerun the same bootstrap script**; it skips
installed dependencies where possible. Then verify from PowerShell:

~~~powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\bootstrap-windows-vm.ps1 -CheckOnly
~~~

If winget is missing, install or update Microsoft's **App Installer** and
rerun. If Qt's debug TIFF plugin or translations cannot be found,
the bootstrap will stop with an explicit error instead of claiming success.

### Account and SSH separation

Run the bootstrap with UAC elevation under the **same Windows developer
account** that will run the later SSH builds, so that its per-user SDK remains
accessible to that account. You may reduce its privileges after provisioning.
Keep guest SSH port 22 limited to the private host/VM network.

The VM does *not* need your GitHub private key. You can
create a dedicated host-to-VM SSH key on Arch and install **only its public
key** in Windows later. This preserves unattended host-driven testing
without giving the Windows VM credentials to access private repositories.

## Manual installation (alternative)

Install Visual Studio 2022 Build Tools / Desktop development with C++ (x64
MSVC and Windows SDK), CMake 3.30+, Ninja, Git for Windows and the official
Qt 6.12.x msvc2022_64 kit. Include Qt Image Formats/TIFF, Qt Tools/
LinguistTools and Qt Translations. Bootstrap vcpkg:

~~~powershell
git clone https://github.com/microsoft/vcpkg.git C:\vcpkg
C:\vcpkg\bootstrap-vcpkg.bat
~~~

See [building](../building.md) for the detailed SDK and dependency requirements.
Use the checked-in vcpkg.json baseline. Provision Windows OpenSSH Server
using the setup script from this repository, with Administrator PowerShell:

~~~powershell
.\scripts\vm\windows\setup-windows-vm.ps1 -QtMsvcRoot 'C:\Qt\6.12.0\msvc2022_64' -VcpkgRoot 'C:\vcpkg' -InstallSshServer
~~~

Adjust paths. The setup validates installed dependencies and saves Qt/vcpkg
paths as Windows user environment variables; it does not silently install
the full SDK. If SSH provisioning uses a different administrator account,
rerun without -InstallSshServer as the regular VM build user.

Then install the VM-only public key: [SSH access](host-setup.md#ssh-access).
