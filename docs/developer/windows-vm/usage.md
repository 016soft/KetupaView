# Windows VM: build, test and run

For developers: day-to-day use of the Windows VM from the Linux checkout —
sync, build, CTest, launching the app on the VM desktop, and interactive GUI
tests. Set up first: [host](host-setup.md), [guest](guest-setup.md).

## Build, sync and test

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

## Launch KetupaView in the Windows desktop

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

## Interactive GUI testing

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

