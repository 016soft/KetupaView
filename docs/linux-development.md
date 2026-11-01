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
  libraw openjpeg2 libwebp libzip libarchive lcms2 libheif libde265
```

These packages are installed into Arch's normal system-managed locations and
updated by pacman. Qt must be **6.12 or newer**, including DBus, Qt Tools
(LinguistTools), Qt Translations, and the TIFF image-format plugin. If Arch's
Qt is a different version, select a matching Qt 6.12 SDK; see below.

KDE **KImageFormats**, **KArchive**, and **ECM** are not manually installed:
KetupaView CMake fetches the pinned KDE 6.31 sources at first build and builds
them inside the selected build directory. System libheif >=1.17.0 and
libde265 are required for HEIC decoding. Internet access is required for this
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

## 5. VS Code / Code - OSS with CMake Tools

On Arch, the packaged editor is typically **Code - OSS** (Open VSX).
Install these extensions from the Extensions panel:

- **CMake Tools** (`ms-vscode.cmake-tools`) for CMake presets/build targets.
- **CodeLLDB** (`vadimcn.vscode-lldb`) for C++ debugging. It uses `lldb`,
  not Microsoft's `cppdbg`, and works with GCC-built Debug executables.
- Optional: **clangd** (`llvm-vs-code-extensions.vscode-clangd`) for C++
  language services; this is separate from debugging.

Microsoft's C/C++ debug adapter (`cppdbg`) may not activate in Code - OSS,
which is not the Microsoft-branded VS Code distribution. If you see
"Couldn't find a debug adapter descriptor for debug type 'cppdbg'", install
CodeLLDB and switch `launch.json` to `"type": "lldb"` as shown below. Do not
change CMake presets or install vcpkg to solve a missing debug adapter.

Open the **repository root**, not the build directory. In **CMake: Select
Configure Preset**, choose `linux-system-debug` (or `linux-sdk-debug` if
using an external Qt SDK). Select the corresponding **Build Preset** afterwards;
the build-preset menu is filtered by the active configure preset.

Optional ignored `.vscode/settings.json`:

```json
{
  "cmake.useCMakePresets": "always",
  "cmake.configurePreset": "linux-system-debug",
  "cmake.buildPreset": "linux-system-debug",
  "cmake.buildBeforeRun": true,
  "cmake.debugConfig": {
    "type": "lldb",
    "request": "launch",
    "stopOnEntry": false
  }
}
```

The `cmake.debugConfig` setting ensures **CMake: Debug** also uses CodeLLDB;
otherwise CMake Tools may default to the unavailable `cppdbg` adapter.

Optional ignored `.vscode/launch.json` for **F5**:

```json
{
  "version": "0.2.0",
  "configurations": [
    {
      "name": "KetupaView (Linux CodeLLDB)",
      "type": "lldb",
      "request": "launch",
      "program": "${command:cmake.launchTargetPath}",
      "cwd": "${workspaceFolder}",
      "args": [],
      "stopOnEntry": false
    }
  ]
}
```

Select the `ketupaview` launch target, build, and press **F5**. For an
explicit native Wayland session, add `"env": {"QT_QPA_PLATFORM": "wayland"}`
to this CodeLLDB configuration. CodeLLDB uses an `env` object rather than the
Microsoft debugger's `environment` array. Omit this option to let Qt choose
the session's default platform.

The separate Windows instructions still use `cppvsdbg` with the MSVC debugger
and are not affected by these Code - OSS recommendations.

If user presets don't appear, first validate them with
`cmake --list-presets=all`, select the **configure** preset before the build
preset, and use **Developer: Reload Window**. Don't replace working CMake
presets with duplicate `cmake.configureSettings`.

## Qt platform theme and font diagnostics

Native Arch builds intentionally use the system Qt platform theme and font
configuration, while the AppImage launcher defaults to the Qt
`xdgdesktopportal` platform theme. This can select different widget fonts,
point sizes, and tab widths even on the same desktop. The application does not
override the desktop's font selection; the Preferences layout is expected to
accommodate native Qt font metrics.

To compare the native debug build with AppImage behavior, first run the native
executable normally from a terminal, outside the debugger:

```sh
./build/ide/linux-system-debug/ketupaview
```

Then try explicitly selecting the AppImage's platform theme for the native
binary (this is a **diagnostic**, not a required developer environment setting):

```sh
QT_QPA_PLATFORMTHEME=xdgdesktopportal ./build/ide/linux-system-debug/ketupaview
```

The Qt SDK must actually provide that platform theme plugin for the comparison
to be useful. To inspect the platform theme and font configuration of the running
Qt application, the following may also be helpful:

```sh
echo "QT_QPA_PLATFORMTHEME=${QT_QPA_PLATFORMTHEME-}"
echo "QT_SCALE_FACTOR=${QT_SCALE_FACTOR-}"
echo "QT_FONT_DPI=${QT_FONT_DPI-}"
fc-match sans-serif
QT_DEBUG_PLUGINS=1 ./build/ide/linux-system-debug/ketupaview
```

Qt's debug plugin output can be verbose. Check the effective platform theme and
font family/size in a debugger if the two configurations still look different.
Compare the same Wayland/X11 backend, DPI and desktop font settings. Do not
force a hard-coded font or global DPI scale just to mask a Preferences layout
bug; larger user-selected desktop fonts must remain usable.

If a narrow Preferences window still produces truncated tabs, Qt's tab bar may
use its normal scroll buttons. If a status message wraps, its row must grow
vertically rather than hiding the rest of the message. Report the affected tab,
window size, Qt version, platform theme and screenshots if either fails.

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
