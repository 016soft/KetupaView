---
name: ketupaview-windows-vm
description: Use for native Windows MSVC builds, CTest, and interactive app launch of KetupaView initiated from the Linux development host, especially after Windows-specific changes, requested Windows regression checks, or VM build/test failures. Only use when the configured Windows VM is available; do not substitute it for Windows release packaging or full manual GUI acceptance.
---

# KetupaView Windows VM

Run commands from the **repository root on the Linux host**, not inside the VM. For full setup and advanced troubleshooting, read [docs/developer/windows-vm/](../../../docs/developer/windows-vm/README.md).

## Run

1. Check `KV_VM_NAME`, `KV_VM_SSH`, and (if used) `KV_VM_URI`; do not assume this machine has the VM configured. Test `ssh -o BatchMode=yes "$KV_VM_SSH" 'echo READY'` before long jobs.
2. Run `bash scripts/vm/linux/run.sh --sync-only` to mirror tracked and nonignored untracked source (including uncommitted edits).
3. Run `bash scripts/vm/linux/run.sh --build-only` to sync and rebuild incrementally with native Windows MSVC.
4. **During development, run the relevant test rather than the full suite**: `bash scripts/vm/linux/run.sh --test-only --filter ketupaview_preferences_smoke`. Replace the filter with the affected CTest test name. `--test-only` reuses the existing build; `--filter` uses CTest `-R` matching, so verify that only the intended test ran. Run `--test-only` without a filter for broader regression checks before finishing significant changes.
5. To build and **open the app** in the logged-in VM desktop, use `bash scripts/vm/linux/run.sh --run` (or `--run --release`). Close any existing KetupaView instance before rebuilding. `--run` auto-registers a dedicated interactive Scheduled Task, requires the SSH user to be logged into Windows, and does **not** run CTest.
6. Use `bash scripts/vm/linux/run.sh --gui --filter TEST_NAME` **only** when a Windows user is logged into the VM desktop and the interactive Scheduled Task has been registered. This runs existing CTest tests in a desktop session, not automated mouse/Explorer acceptance.

A plain `bash scripts/vm/linux/run.sh` performs sync, build, and test. Report actual commands, failures, and which Windows tests ran. If the VM is inaccessible, report Windows testing as **not run**; do not claim Wine/Linux testing verifies native Windows behavior.

## Guardrails

- VM `build/windows-debug` and `build/windows-release` caches are **shared**, unlike agent-isolated `build/agents/` directories. Never run concurrent VM jobs or baseline/candidate comparisons in the same cache. Check with the user before using a busy VM; do not clean or overwrite VM build caches.
- The sync mirrors deletions into the **dedicated disposable Windows source tree**. It excludes Git-ignored files and `.git`; version-metadata/release checks that need repository history require the regular checkout/CI.
- Do not install SDKs, change guest settings, copy GitHub SSH credentials, publish artifacts, or trigger a release unless explicitly requested. Do not run `--shutdown` without permission; it cannot be combined with `--run`.

## Common failures

- **SSH timeout / auth:** check `KV_VM_SSH`, `KV_VM_NAME`, `virsh -c qemu:///system domstate "$KV_VM_NAME"`, Windows `sshd`, VM IP and authorized public key. Do not disable host-key checking.
- **PowerShell rejects `RunId` ending in `$`:** update the host branch; older `run.sh` had a literal trailing `$` bug.
- **Sync/robocopy fails:** inspect SSH output and the guest's guarded `KetupaViewVM/source` directory; do not remove or manually recreate the ownership marker.
- **Configure/compiler/Qt/dependency failure:** inspect guest CMake output; verify MSVC 2022, `QT_MSVC_ROOT`, `VCPKG_ROOT` and Qt 6.12 components. Use the full guide for bootstrap repairs.
- **App does not appear after `--run`:** confirm the Windows desktop is logged in under the SSH account; inspect `KetupaViewVmRunApp` in Task Scheduler and its last run result. A running EXE locks relinking; close it before rebuilding.
- **CTest/GUI failure:** inspect guest `Testing/Temporary/LastTest.log` or `KetupaViewVM/reports`. SSH testing is noninteractive; GUI tests require the scheduled desktop task and a logged-in user.
