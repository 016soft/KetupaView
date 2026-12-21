# OS integration test matrix

For developers: what is verified for *Open with* and context menus, and the
safe commands and manual procedures to test them. Background is in
[OS integration internals](os-integration.md).

Status labels: **verified** means the exact check ran; **partial** means only
static/unit coverage ran; **blocked** means the platform policy or identity gate
prevents a truthful enabled feature; **unverified** means no target desktop/VM
test was available.

| Area | Required behavior | Automated check | Current result |
|---|---|---|---|
| Catalog | No ZIP/7z/RAR/directory general associations; CBR handler; context group separation; Inno list parity | `python scripts/check-os-integration-metadata.py ... --installer ...` | Verified on Linux/WSL |
| Linux desktop entry | One process receives all selected files after `--` (`Exec=ketupaview -- %F`); images including HEIC/HEIF, CBZ/CBR only; `StartupWMClass=KetupaView` | `desktop-file-validate`; generated metadata CTest | Verified 2026-12-21 on a CachyOS VM: Plasma (Wayland), GNOME, Cinnamon, MATE; AppImage and Flatpak |
| CLI | First path only; `--` protects leading-dash filenames and option look-alikes | `ketupaview_startup_integration_tests` | Verified Windows and Linux (option look-alike case added; Linux only so far) |
| Linux install | Executable, generated desktop file, and hicolor icons install under a temporary prefix | `cmake --install ... --prefix <task-prefix>` | Verified on Linux/WSL |
| Windows associations | Image/HEIC/HEIF/HIF/CBZ/CBR Open With capabilities/ProgIDs only; never write defaults or `UserChoice`; RAR is context-only | INI-backed registry adapter tests; disposable VM | Backend verified in adapter; live registry/VM unverified |
| Upgrade/repair | Re-enable old owned integration data to add CBR Open With and CBR/RAR verbs without losing ownership protection | temporary XDG files; INI-backed registry adapter | Automated upgrade/repair covered; native install/Explorer upgrade unverified |
| Windows Explorer verbs | Three independent opt-in groups; `Player` + `%1` passes first selected path to one app process | INI-backed registry test; Windows ShellExecute probe | Old `%*` registration reproduced launching with no source argument; new `%1` command verified in adapter, needs retest from updated app in Explorer |
| Dolphin/Nautilus | Owned XDG files, atomic writes, executable permissions, quoting, 11 hicolor sizes, modified-icon conflict checks | `ketupaview_os_integration_tests`; shell syntax check where installed | Regression tests expanded to every size, legacy migration and cleanup; Verified 2026-12-21 on a CachyOS VM (Dolphin on Plasma, Nautilus on GNOME), AppImage and Flatpak |
| Nemo/Caja | Per-group `.nemo_action` files and one Caja script, same ownership/handover/repair rules; `-- %F` and quoting read back through GLib (`GLib.KeyFile` + `g_shell_parse_argv`) and `/bin/sh` | `ketupaview_file_manager_actions_tests` (temporary roots; GLib check skipped without PyGObject) | Automated on Linux; Verified 2026-12-21 on a CachyOS VM (Nemo on Cinnamon, Caja on MATE) |
| Thunar/PCManFM-Qt | Not supported: no context-menu files are written; *Open with* comes from the desktop entry | None needed | Checked 2026-12-21 on Xfce (CachyOS VM): no context-menu entry, as expected |
| AppImage opt-in | Per-launcher desktop/11-size icon lifecycle, `StartupWMClass`, full-resolution PNG migration, legacy-entry upgrade, moved-image cleanup | `ketupaview_os_integration_tests`; packaged smoke | Existing WSLg/XCB checks passed previously; new 11-size tests need a CI run |
| Plasma Wayland/XWayland taskbar | Provide a resolvable per-user icon at the common hicolor theme sizes alongside `StartupWMClass=KetupaView` | User-observed 256x256 workaround; 11-size icon payload and migration tests | Old 512-only entry showed a question mark; copying its PNG to 256x256 fixed it on Arch Plasma; multi-size icons verified 2026-12-21 on a cachyos vm (Plasma Wayland), AppImage and Flatpak |
| Flatpak | Host read-only browsing; opt-in host menus through `flatpak run --file-forwarding` and four narrow grants (`xdg-data/kio/servicemenus`, `xdg-data/nautilus/scripts`, `xdg-data/nemo/actions`, `xdg-config/caja/scripts`) | `ketupaview_os_integration_tests`, `ketupaview_file_manager_actions_tests` (temporary roots); `ketupaview_packaging_contract_tests`; Flatpak runtime/host end-to-end | Backend covered by automated tests; Dolphin/Nautilus/Nemo/Caja verified 2026-12-21 on a CachyOS VM, including AppImage/Flatpak handover; uninstall leftovers unverified |
| Snap (planned, no package yet) | Strict confinement; home/removable and host menu capability | Snap build/runtime/store review | Not built yet; snapd client metadata only; no snapcraft command/installed snaps; `personal-files` requires store approval |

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
tests are not evidence of native Explorer, Dolphin, Nautilus, Nemo, Caja, Wayland, portals,
Flatpak host permissions, or Snap behavior.
