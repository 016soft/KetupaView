# Windows VM development from Linux

For developers on Linux: run native MSVC Windows builds and CTest inside a
local QEMU/KVM Windows 11 VM, driven over SSH from your Linux checkout. It is
optional; CI, CMake presets and production packaging are unchanged.

## Pages

| Step | Page |
| --- | --- |
| 1 | [Linux host and SSH](host-setup.md): packages, the `ketupaview-win` VM, a VM-only SSH key |
| 2 | [Guest setup](guest-setup.md): bootstrap script for Git, CMake, Ninja, Python, VS Build Tools, Qt 6.12 and vcpkg |
| 3 | [Build, test and run](usage.md): `scripts/vm/linux/run.sh`, launching the app, GUI tests |
| — | [Security and troubleshooting](troubleshooting.md) |

Agents use the shorter [Windows VM skill](../../../.agents/skills/ketupaview-windows-vm/SKILL.md).

## Quick reference

Once set up, from the Linux repository root:

~~~sh
export KV_VM_SSH=kv-win
bash scripts/vm/linux/run.sh                 # sync, build, test
bash scripts/vm/linux/run.sh --test-only --filter ketupaview_preferences_smoke
bash scripts/vm/linux/run.sh --run           # build and open KetupaView in the VM desktop
~~~

## Things to know

- **Shared caches:** the guest keeps persistent build caches in
  `%USERPROFILE%\KetupaViewVM\build\`. Serialize VM jobs; never reuse one
  cache for baseline/candidate comparisons.
- **Source mirror:** tracked and nonignored untracked files, including
  uncommitted edits, are copied into a disposable guest directory guarded by
  an ownership marker. `.git` is not copied, so version metadata may use a
  fallback identity.
- **Not proof of desktop behavior:** SSH runs noninteractively; use the
  [interactive GUI tests](usage.md#interactive-gui-testing) for desktop
  context.
- **Partly verified:** builds and CTest runs are; new-guest setup and the
  interactive tests are not yet, see
  [validation status](troubleshooting.md#validation-status).
