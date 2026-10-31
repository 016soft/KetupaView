# VS Code CMake preset setup

KetupaView uses the checked-in `CMakePresets.json`; no duplicate VS Code
`cmake.configureSettings` or custom build tasks are needed. `.vscode/` is
gitignored so each developer may keep platform-specific local settings.

## Native Linux development (recommended)

Follow [Linux system-library quick start](../linux-development.md) to install
the required Qt **6.12+** and distro codec/archive development packages. Choose
**CMake: Select Configure Preset** → **Linux system libraries Debug**
(`linux-system-debug`), then **CMake: Select Build Preset** →
`linux-system-debug`. Build with **CMake: Build**.

**Do not choose `linux-debug`:** that is the legacy vcpkg-prefix CI preset and
requires additional environment variables. Its dropdown display name starts
with **Legacy/CI** to distinguish it.

Optional ignored `.vscode/settings.json`:

```json
{
  "cmake.useCMakePresets": "always",
  "cmake.configurePreset": "linux-system-debug",
  "cmake.buildPreset": "linux-system-debug",
  "cmake.buildBeforeRun": true
}
```

Optional ignored `.vscode/launch.json` (Microsoft C/C++ extension and GDB):

```json
{
  "version": "0.2.0",
  "configurations": [{
    "name": "KetupaView (Linux GDB)",
    "type": "cppdbg",
    "request": "launch",
    "program": "${command:cmake.launchTargetPath}",
    "cwd": "${workspaceFolder}",
    "args": [],
    "MIMode": "gdb",
    "miDebuggerPath": "/usr/bin/gdb",
    "stopAtEntry": false
  }]
}
```

Select the `ketupaview` launch target before F5. To force native Wayland,
add `{"name":"QT_QPA_PLATFORM","value":"wayland"}` to the launch
configuration's `environment` array.

## Windows / MSVC development (unchanged)

Use an MSVC x64 Developer environment and set `QT_MSVC_ROOT` and
`VCPKG_ROOT` as documented in [development.md](../development.md). Choose
`windows-debug` as the configure and build presets.

Example ignored Windows `.vscode/settings.json`:

```json
{
  "cmake.useCMakePresets": "always",
  "cmake.configurePreset": "windows-debug",
  "cmake.buildPreset": "windows-debug",
  "cmake.buildBeforeRun": true
}
```

Use `cppvsdbg` and `${command:cmake.launchTargetPath}` for Windows debugging.

## Troubleshooting

- Run `cmake --list-presets=all` in the project root. The Linux system
  configure and build presets must be listed.
- Run `cmake --preset linux-system-debug` to test CMake independently from
  the extension. No Qt SDK path is needed if system Qt 6.12+ is installed.
- The Build Preset dropdown is filtered by the selected Configure Preset:
  select the configure preset first.
- If a newly created user preset doesn't appear, save it under the repository
  root (not `.vscode/`) and use **Developer: Reload Window**.
- Confirm the CMake Tools configure output uses
  `build/ide/linux-system-debug` and `KETUPAVIEW_DEPENDENCY_PROVIDER=SYSTEM`.
- Don't reuse an existing CI or legacy build directory for system builds.
