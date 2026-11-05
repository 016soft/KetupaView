# Windows VM development from Linux

This optional workflow runs native MSVC Windows builds and tests inside a
QEMU/KVM Windows 11 VM, controlled through SSH from an Arch Linux host.
Existing CI, CMake presets and production packaging are unchanged.

## 1. Linux host

Install QEMU, libvirt, virt-manager, OpenSSH, Git, GNU tar and Bash.
On Arch:

~~~sh
sudo pacman -S --needed qemu-full libvirt virt-manager virt-viewer dnsmasq edk2-ovmf openssh git tar
~~~

Configure the relevant libvirt services for your installation. Create a
Windows 11 x64 virtual machine named ketupaview-win in virt-manager, with
OVMF/UEFI, TPM 2.0, virtio drivers, private NAT networking, and an SSD-backed
virtual disk. A suggested starting allocation is 4-8 vCPUs, 8-12 GiB of
RAM (when available), and 120+ GiB disk. Prefer a stable DHCP reservation.

~~~sh
virsh -c qemu:///system list --all
virsh -c qemu:///system start ketupaview-win
virsh -c qemu:///system domifaddr ketupaview-win --source lease
~~~

Ensure your Linux user can operate libvirt without invoking the helper as root.

## 2. Windows VM prerequisites

### Recommended: standalone automated bootstrap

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

**SSH separation:** The VM does *not* need your GitHub private key. You can
create a dedicated host-to-VM SSH key on Arch and install **only its public
key** in Windows later. This preserves unattended host-driven testing
without giving the Windows VM credentials to access private repositories.

### Manual installation (alternative)



Install Visual Studio 2022 Build Tools / Desktop development with C++ (x64
MSVC and Windows SDK), CMake 3.30+, Ninja, Git for Windows and the official
Qt 6.12.x msvc2022_64 kit. Include Qt Image Formats/TIFF, Qt Tools/
LinguistTools and Qt Translations. Bootstrap vcpkg:

~~~powershell
git clone https://github.com/microsoft/vcpkg.git C:\vcpkg
C:\vcpkg\bootstrap-vcpkg.bat
~~~

See docs/development.md for the detailed SDK and dependency requirements.
Use the checked-in vcpkg.json baseline. Provision Windows OpenSSH Server
using the setup script from this repository, with Administrator PowerShell:

~~~powershell
.\scripts\vm\windows\setup-windows-vm.ps1 -QtMsvcRoot 'C:\Qt\6.12.0\msvc2022_64' -VcpkgRoot 'C:\vcpkg' -InstallSshServer
~~~

Adjust paths. The setup validates installed dependencies and saves Qt/vcpkg
paths as Windows user environment variables; it does not silently install
the full SDK. If SSH provisioning uses a different administrator account,
rerun without -InstallSshServer as the regular VM build user.

Run the bootstrap with UAC elevation under the **same Windows developer
account** that will run the later SSH builds, so that its per-user SDK remains
accessible to that account. You may reduce its privileges after provisioning.
Keep guest SSH port 22 limited to the private host/VM network.

For host-triggered builds, create a **VM-only SSH key** on Arch. Never copy
your normal GitHub private key into the guest:

~~~sh
ssh-keygen -t ed25519 -f "$HOME/.ssh/ketupaview_vm" -C ketupaview-vm
~~~

Copy **only the .pub file** into Windows. If the Windows SSH account belongs
to Administrators (common with a fresh Windows 11 installation), Windows
OpenSSH expects keys in `C:\ProgramData\ssh\administrators_authorized_keys`
with ACLs limited to Administrators and SYSTEM. Standard users use
`%USERPROFILE%\.ssh\authorized_keys`. See Microsoft's OpenSSH
key-management guidance for the exact ACL commands. The private VM-only
key remains on Linux.
Example Linux ~/.ssh/config:

~~~sshconfig
Host kv-win
  HostName 192.168.122.100
  User kvdev
  IdentityFile ~/.ssh/ketupaview_vm
  IdentitiesOnly yes
  StrictHostKeyChecking yes
~~~

Replace the example IP and username. Verify the SSH host key before first
use. Check passwordless key authentication:

~~~sh
ssh -o BatchMode=yes kv-win 'echo READY'
~~~

The helper assumes the standard Windows OpenSSH cmd.exe login shell,
with the Windows user's home directory as the initial working directory,
and SCP supporting relative files in that home directory.

## 3. Build, sync and test

From your normal Linux KetupaView checkout:

~~~sh
export KV_VM_SSH=kv-win
bash scripts/vm/linux/run.sh
~~~

The host starts the VM if stopped, waits for SSH, uploads the Linux working
tree and guest scripts, runs the native Windows CMake preset with MSVC and
vcpkg, then executes CTest. Configure/build/test failures propagate to
Linux through SSH.

~~~sh
bash scripts/vm/linux/run.sh --sync-only
bash scripts/vm/linux/run.sh --build-only
bash scripts/vm/linux/run.sh --test-only
bash scripts/vm/linux/run.sh --run  # build and open KetupaView in the VM desktop
bash scripts/vm/linux/run.sh --filter ketupaview_preferences_smoke
bash scripts/vm/linux/run.sh --release --jobs 8
bash scripts/vm/linux/run.sh --shutdown
~~~

KV_VM_NAME defaults to ketupaview-win. KV_VM_URI defaults to qemu:///system.
Filters support simple test names, not arbitrary regular-expression syntax.

The source snapshot contains tracked and nonignored untracked files,
including uncommitted edits. Ignored build outputs, local ignored
configuration and Git metadata are excluded. Do not store sensitive
information in nonignored repository files.

The guest mirrors into a dedicated disposable Windows source directory,
with an ownership-marker guard. Stale source files are deleted only there;
persistent build caches are stored separately:

~~~text
%USERPROFILE%\KetupaViewVM\
  source\                 disposable source mirror
  build\windows-debug\    persistent MSVC/debug/vcpkg/KDE build
  build\windows-release\  persistent release build
  tools\                  guest helpers
  reports\                GUI test logs and JUnit XML
~~~

The source snapshot is transferred in full; only compilation is
incremental. The first Windows build can be slow due to the pinned
vcpkg and KDE dependency builds. The mirror lacks .git history, so
version metadata requiring Git may use a fallback identity. For
release metadata validation use the regular Git checkout or CI.

## 4. Launch KetupaView in the Windows desktop

Open the VM in virt-manager and **log into the same Windows account used
for SSH builds**. From the Arch repository root, run:

~~~sh
bash scripts/vm/linux/run.sh --run
# or to open the Release build:
bash scripts/vm/linux/run.sh --run --release
~~~

`--run` synchronizes the worktree, builds incrementally, then registers
(or updates) a dedicated `KetupaViewVmRunApp` Scheduled Task with the
built `ketupaview.exe` as its action. It launches using the logged-in
user's **interactive desktop session**, rather than the noninteractive SSH
session. The helper waits for the actual application process to appear and
fails if it exits immediately. No separate GUI-test task registration is
needed for `--run`.

Keep the Windows desktop session logged in; a user must have an interactive
logon token. The app **stays open after the Linux command returns**. Close
the app from Windows before another `--run` or rebuild; otherwise Windows
may lock the executable during linking. Running a second instance is refused,
and `--run --shutdown` is intentionally unsupported. `--run` starts the
application but **does not run CTest**; use the regular test commands for
that.

If it does not appear, inspect `KetupaViewVmRunApp` in Windows Task
Scheduler, confirm the task is enabled and set to *Run only when user is
logged on*, and check the last run result. Interactive task registration
may fail due to Windows account permissions; the SSH user and the logged-in
desktop user must be the same account.

## 5. Interactive GUI testing

SSH runs noninteractively, so a normal SSH-driven CTest is not proof of
interactive Explorer, window handling or desktop behavior. Keep the same
Windows user logged in on the VM console. After --sync-only, open
PowerShell in that Windows user's desktop and register the GUI task:

~~~powershell
.\scripts\vm\windows\setup-windows-vm.ps1 -QtMsvcRoot 'C:\Qt\6.12.0\msvc2022_64' -VcpkgRoot 'C:\vcpkg' -RegisterGuiTask
~~~

From Linux:

~~~sh
bash scripts/vm/linux/run.sh --gui --filter ketupaview_preferences_smoke
~~~

The host builds, launches an Interactive Scheduled Task and polls its
completion/exit code. Guest logs and JUnit XML are in the reports directory.
This runs existing CTest cases in a desktop context; it does not yet add
mouse-click UI automation or screenshot assertions. Avoid disconnected
RDP sessions when testing live desktop behavior.

## Security and troubleshooting

Use a disposable/snapshotted VM, verified SSH host keys, restricted private
network access and a dedicated build account. Do not run untrusted code.
Check SSH authorization, sshd firewall, Windows VM network and the current
user's directory if connection fails. Check Visual Studio, matching Qt
6.12 Image Formats, vcpkg manifest and CMake logs if configure fails.
CTest failures are recorded in the guest build tree under
Testing/Temporary/LastTest.log; GUI test reports are in the reports folder.
The build cache is never inside the synced source directory.

These scripts were created from repository configuration and have not
been end-to-end tested on a provisioned Windows VM. Validate setup,
builds, headless tests and interactive tests on your actual guest before
using their results as a release acceptance gate.
