# Linux development quick start (system libraries)

This guide builds KetupaView with your distribution's native libraries. It does
**not** use vcpkg or change the controlled Windows/AppImage build paths. The
current tested development target is **Arch Linux x86_64**. Ubuntu package names
may differ, and Ubuntu's stock Qt may be too old for Qt 6.12.

## 1. Install dependencies on Arch

Run this command explicitly if you agree to install system-wide packages:

```sh
sudo pacman -S --needed base-devel cmake ninja git pkgconf gdb \
  qt6-base qt6-tools qt6-imageformats qt6-translations \
  libraw openjpeg2 libwebp libzip libarchive lcms2
```

These packages are installed into Arch's normal system-managed locations and
updated by pacman. Qt must be **6.12 or newer**, including DBus, Qt Tools
(LinguistTools), Qt Translations, and the TIFF image-format plugin. If Arch's
Qt is a different version, select a matching Qt 6.12 SDK; see below.

KDE **KImageFormats**, **KArchive**, and **ECM** are not manually installed:
KetupaView CMake fetches the pinned KDE 6.31 sources at first build and builds
them inside the selected build directory. Internet access is required for this
step. A first build can take substantially longer than subsequent builds.

## 2. Read-only preflight

```sh
bash scripts/check-linux-dev.sh
```

This displays missing compiler/development packages but does not install,
delete, or modify anything. The authoritative dependency/Qt check is CMake
configure itself.

## 3. Configure, build and test

```sh
cmake --list-presets
cmake --preset linux-system-debug
cmake --build --preset linux-system-debug --parallel 4
ctest --preset linux-system-debug --output-on-failure
```

Build directory: `build/ide/linux-system-debug`. Run the app from a Linux
desktop session:

```sh
./build/ide/linux-system-debug/ketupaview
```

No `VCPKG_ROOT`, `LIBZIP_DIR`, or
`KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX` is required. The native build
loads system libraries at runtime and stages KetupaView's KDE image plugins
beside the executable. **It does not create an AppImage**.

## 4. Qt 6.12 SDK outside the distro

If the distro Qt does not satisfy the version requirement, install the
**matching official Qt 6.12 SDK** with Qt Image Formats, Tools/LinguistTools,
Translations and DBus. Keep it under your home directory. Select it with an
ignored project-root `CMakeUserPresets.json`:

```json
{
  "version": 3,
  "configurePresets": [
    {
      "name": "linux-sdk-debug",
      "inherits": "linux-system-debug",
      "cacheVariables": {
        "CMAKE_PREFIX_PATH": "$penv{HOME}/Qt/6.12.0/gcc_64"
      }
    }
  ],
  "buildPresets": [
    {"name": "linux-sdk-debug", "configurePreset": "linux-sdk-debug"}
  ],
  "testPresets": [
    {"name": "linux-sdk-debug", "configurePreset": "linux-sdk-debug",
     "output": {"outputOnFailure": true}}
  ]
}
```

Choose `linux-sdk-debug` in the IDE, or run `cmake --preset linux-sdk-debug`.
CMake writes to `build/ide/linux-system-debug` only if inherited binary
directories were deliberately overridden: in the checked-in presets the
default is derived from `${presetName}`, so `linux-sdk-debug` gets its own
`build/ide/linux-sdk-debug`. Use only one Qt kit per build directory.

If the SDK cannot find native platform plugins at runtime, check that the
selected kit's `bin/qmake -query QT_INSTALL_PLUGINS` contains `libqwayland.so`
and/or `libqxcb.so`. The build itself locates `libqtiff.so` using the
selected kit's qmake. A mismatched Qt kit cannot safely share plugins.

## 5. VS Code with CMake Tools

Install **CMake Tools** (ms-vscode.cmake-tools), **C/C++**
(ms-vscode.cpptools), and GDB (installed above). Open the repository *root*,
not the `build` directory. In **CMake: Select Configure Preset**, choose
`linux-system-debug` (or `linux-sdk-debug`). **First** select the configure
preset, **then** the corresponding **CMake: Select Build Preset** entry.
The build-preset menu is filtered by the active configure preset.

Optional ignored `.vscode/settings.json`:

```json
{
  "cmake.useCMakePresets": "always",
  "cmake.configurePreset": "linux-system-debug",
  "cmake.buildPreset": "linux-system-debug",
  "cmake.buildBeforeRun": true
}
```

Optional ignored `.vscode/launch.json`:

```json
{
  "version": "0.2.0",
  "configurations": [
    {
      "name": "KetupaView (Linux GDB)",
      "type": "cppdbg",
      "request": "launch",
      "program": "${command:cmake.launchTargetPath}",
      "cwd": "${workspaceFolder}",
      "args": [],
      "MIMode": "gdb",
      "miDebuggerPath": "/usr/bin/gdb",
      "stopAtEntry": false
    }
  ]
}
```

Select the `ketupaview` launch target and run **CMake: Debug** or F5.
To force native Wayland, optionally set `QT_QPA_PLATFORM=wayland` in the
debugger's environment; this requires a running Wayland session.

If user presets don't appear in VS Code, first validate them with
`cmake --list-presets=all`, select the **configure** preset before the build
preset, and use **Developer: Reload Window**. Don't replace working CMake
presets with duplicate `cmake.configureSettings`.

## Compatibility and troubleshooting

* `linux-debug` / `linux-release` are unchanged controlled-prefix presets;
  Windows continues to use `windows-debug` / `windows-release` and vcpkg.
* Do **not** switch an existing build tree from PREFIX to SYSTEM or mix two Qt
  SDKs. Use a new build directory. No cleanup is automatic.
* A missing `libqtiff.so` means the selected Qt kit lacks Qt Image Formats.
* Missing `WebP`, `LibRaw`, or `OpenJPEG` means install the matching system
  development package. The native provider **does not** fetch those libraries.
* Image format tests require built KDE plugins; a successful configure alone
  does not prove that RAW/JP2 decoders work.
* CI release compatibility is **not** established by a successful Arch build.
  Ubuntu 18.04 AppImage builds require their separate ABI/runtime tests.
