# OS integration test matrix

Status labels: **verified** means the exact check ran; **partial** means only
static/unit coverage ran; **blocked** means the platform policy or identity gate
prevents a truthful enabled feature; **unverified** means no target desktop/VM
test was available.

| Area | Required behavior | Automated check | Current result |
|---|---|---|---|
| Catalog | No ZIP/7z/RAR/directory general associations; CBR handler; context group separation; Inno list parity | `python scripts/check-os-integration-metadata.py ... --installer ...` | Verified on Linux/WSL |
| Linux desktop entry | One process receives all selected files; images/CBZ/CBR only; `StartupWMClass=KetupaView` | `desktop-file-validate`; generated metadata CTest | Static regression coverage; live Plasma behavior needs retest |
| CLI | First path only; `--` protects leading-dash filenames | `ketupaview_startup_integration_tests` | Verified Windows and Linux |
| Linux install | Executable, generated desktop file, and hicolor icons install under a temporary prefix | `cmake --install ... --prefix <task-prefix>` | Verified on Linux/WSL |
| Windows associations | Image/CBZ/CBR Open With capabilities/ProgIDs only; never write defaults or `UserChoice`; RAR is context-only | INI-backed registry adapter tests; disposable VM | Backend verified in adapter; live registry/VM unverified |
| Upgrade/repair | Re-enable old owned integration data to add CBR Open With and CBR/RAR verbs without losing ownership protection | temporary XDG files; INI-backed registry adapter | Automated upgrade/repair covered; native install/Explorer upgrade unverified |
| Windows Explorer verbs | Three independent opt-in groups; `Player` + `%1` passes first selected path to one app process | INI-backed registry test; Windows ShellExecute probe | Old `%*` registration reproduced launching with no source argument; new `%1` command verified in adapter, needs retest from updated app in Explorer |
| Dolphin/Nautilus | Owned XDG files, atomic writes, executable permissions, quoting, icon lookup, modified-file conflict checks | `ketupaview_os_integration_tests`; shell syntax check where installed | Service-menu structure and user hicolor icon payload covered; KDE tester reports actions work, icon pending re-test |
| AppImage opt-in | Per-launcher desktop/icon lifecycle, `StartupWMClass` matching, legacy-entry upgrade, and moved-image repair | `ketupaview_os_integration_tests`; packaged smoke | Temporary-root and fresh AppImage Preferences/help smoke previously verified under WSLg/XCB; new checks need a CI run |
| Plasma Wayland/XWayland taskbar | Match `WM_CLASS` class `KetupaView` to the hashed registered desktop entry and installed per-user icon | Desktop metadata and icon payload assertions; re-enable legacy entry test | Old entry showed question-mark icon on Arch Plasma; fixed entry requires live retest |
| Flatpak | Host read-only browsing and narrow host metadata writes | Flatpak runtime/host end-to-end | Blocked: stable application ID unapproved; no manifest |
| Snap | Strict confinement; home/removable and host menu capability | Snap build/runtime/store review | snapd client metadata only; no snapcraft command/installed snaps; `personal-files` requires store approval |

## Phase 1 commands

From the repository root, after a configured Linux build:

```sh
python scripts/check-os-integration-metadata.py \
  packaging/integration/file-types.json build/agents/<task>/linux/generated/ketupaview.desktop \
  --installer packaging/windows/inno/ketupaview.iss
desktop-file-validate build/agents/<task>/linux/generated/ketupaview.desktop
ctest --test-dir build/agents/<task>/linux --output-on-failure
```

The CMake metadata checker, temporary-filesystem integration tests, and desktop
validator are registered with CTest when Python and `desktop-file-validate` are available. Use a fresh temporary prefix
for install checks, for example `cmake --install <build> --prefix
<build>/install-check`; it must remain inside the task build tree.

## Safe manual tests (later phases)

Use disposable Windows VMs and temporary `XDG_CONFIG_HOME` / `XDG_DATA_HOME`
directories. Record existing defaults before/after and confirm no `UserChoice`,
`xdg-mime default`, `/usr`, unrelated service menu, or user script is changed.
Remove only generated files carrying KetupaView's ownership marker. WSL/offscreen
tests are not evidence of native Explorer, Dolphin, Nautilus, Wayland, portals,
Flatpak host permissions, or Snap behavior.
