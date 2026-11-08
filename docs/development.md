# Development and build guide

KetupaView has one CMake project for development and releases. The checked-in
presets use Ninja and stable, reusable IDE build directories. They contain no
machine-specific SDK or dependency paths.

## Recommended native Linux development (Arch)

For a clean Arch + VS Code setup **without vcpkg**, follow the
[Linux system-library quick start](linux-development.md). Use
`linux-system-debug` instead of the older `linux-debug` prefix-based preset.
The existing Windows and AppImage CI instructions below remain supported.

## Linux-hosted Windows VM development

For native MSVC Windows builds and CTest initiated from an Arch Linux terminal,
see [Windows VM development](windows-vm-development.md). This optional
QEMU/KVM + libvirt + SSH workflow synchronizes uncommitted source edits into a
Windows VM while keeping its build cache persistent. It does not modify CI.

## Requirements

| Platform | Required tools and dependencies |
| --- | --- |
| Windows x64 (validated target) | Visual Studio C++ workload/MSVC x64, CMake 3.30+, Ninja, Git, Qt **6.12.x `msvc2022_64`** with **Qt Image Formats**, **Qt LinguistTools/Qt Tools**, and **Qt Translations** (`qtbase` catalogs), and vcpkg. The checked-in vcpkg manifest restores libarchive, libzip, libwebp, LibRaw, OpenJPEG, libheif, libde265 and host pkgconf. Optional: a libmpv development package for video playback (see below). |
| Linux x86_64 native development | GCC/Clang C++20, CMake 3.30+, Ninja, Git, pkg-config, Qt **6.12+** including Qt DBus, Qt Image Formats (TIFF), Qt Tools/LinguistTools and Qt Translations; system libarchive, libzip, WebP, LibRaw, OpenJPEG, libheif >=1.17, libde265 and lcms2 development packages; optionally libmpv for video playback. **No vcpkg required**. Follow [Linux quick start](linux-development.md). |
| Linux controlled prefix / AppImage CI | Existing `linux-debug` / `linux-release` presets with Qt SDK and pinned vcpkg dependency prefix; unchanged for compatibility. |
| macOS | **Experimental/unverified.** CMake has platform-aware TIFF/plugin suffix and loader-path handling, but native configure/build/test/runtime behavior and deployment have not been verified. There is no shared macOS preset or macOS package workflow. |

### Optional video playback (libmpv)

KetupaView uses **dynamic loading**: image browsing never depends on libmpv.
Only the mpv C headers are required to **compile** video support; no
libmpv runtime library is linked into the Linux AppImage.

| CMake option | Default | Effect |
| --- | --- | --- |
| `KETUPAVIEW_ENABLE_MPV` | ON | Compile video when mpv headers are available |
| `KETUPAVIEW_REQUIRE_MPV` | OFF | Require video compilation; fail if development headers are absent |
| `KETUPAVIEW_MPV_HEADER_ROOT` | empty | Optional Linux/macOS include prefix containing `mpv/client.h` |
| `KETUPAVIEW_MPV_ROOT` | empty | Windows prebuilt package with `include/mpv/client.h` and `libmpv-2.dll` |

**Windows:** obtain the pinned prebuilt development archive in
KetupaView-CI. The DLL is copied beside `ketupaview.exe` and preserved
in the portable ZIP and installer, with its imports checked by the packager.

**Linux:** install headers for development (e.g. `libmpv-dev` or the
distribution's equivalent). At runtime install the distribution's **libmpv2**
package, which provides `libmpv.so.2` on supported distros. The executable
looks for the system SONAME if there is no bundled copy; the AppImage does
**not** bundle libmpv. Ubuntu 18.04/22.04 stock packages do not provide
libmpv2, so video may remain unavailable on those systems even though
KetupaView and image browsing work.

The Ubuntu 18.04 AppImage CI obtains **headers only** from a pinned upstream
mpv source revision to build the video code. No mpv or FFmpeg source build
is part of the workflow.

`ketupaview --video-library-check <video-file>` tests a host library and
its decoders. On Windows, `--require-bundled-mpv` ensures the packaged DLL
was loaded. CTest covers compile-time feature states, optional missing
runtime behavior, and Windows DLL packaging.

## SDK environment

### Windows

Use an x64 Visual Studio Developer PowerShell (or Developer Command Prompt) so
`cl.exe` is available. Install/enable Ninja and the C++ CMake tools with Visual
Studio or install Ninja separately. Set local environment variables; do not
commit SDK paths:

```powershell
$env:QT_MSVC_ROOT = '<Qt 6.12.x msvc2022_64 directory>'
$env:VCPKG_ROOT = '<vcpkg checkout>'
```

Install Qt's **Image Formats** component for the exact Qt kit. vcpkg manifest
mode is enabled by the Windows presets and uses the repository's pinned
`vcpkg.json` baseline. Its libheif default encoder features are disabled;
only HEVC decoding through libde265 is included. A local Qt Creator/VS Code kit may set these environment
variables or use an ignored `CMakeUserPresets.json`.

Install the Qt Tools/LinguistTools and Qt Translations components as well. CMake
uses `lupdate`/`lrelease`, and `MERGE_QT_TRANSLATIONS` needs the matching Qt base
catalogs for Hungarian, Japanese, German, and Italian.

### Linux

**Recommended for native Linux development:** Install the system packages and
select `linux-system-debug`; see [linux-development.md](linux-development.md).
The system provider uses pkg-config and standard CMake discovery. Do not set
`QT_ROOT`, `VCPKG_ROOT`, `LIBZIP_DIR` or the dependency-prefix variable unless
you are intentionally selecting a controlled prefix build. For a nonstandard
Qt 6.12 SDK location, use an ignored `CMakeUserPresets.json` to set
`CMAKE_PREFIX_PATH`.

**Legacy/CI prefix mode:** The following variables are still required by
`linux-debug` and `linux-release`, which remain unchanged for Windows/Linux
release compatibility. The packages can be prepared using the pinned vcpkg
workflow described in [`../packaging/README.md`](../packaging/README.md).

```sh
export QT_ROOT='<Qt 6.12.x SDK directory>'
export VCPKG_ROOT='<vcpkg checkout>'
export KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX='<vcpkg x64-linux installed prefix>'
# Optional if libzip is installed outside that vcpkg prefix:
export LIBZIP_DIR='<libzip prefix>/lib/cmake/libzip'
```

Install Qt's **Image Formats** module for that SDK before configuring. For a
vcpkg manifest workflow, use an isolated installed root for this checkout and
point `KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX` at its `x64-linux` triplet
directory. If libzip's CMake package is outside that prefix, set `LIBZIP_DIR` to
its package directory; for explicit AppImage packaging, also set
`LIBZIP_COPYRIGHT_FILE` if its license notice is outside the dependency prefix.
Do not share a mutable package install tree between concurrent agent builds.
The selected Qt kit must also include Qt Tools/LinguistTools and the Qt
Translations catalogs; these are needed to update catalogs and merge Qt's own
standard-widget strings into KetupaView's embedded catalogs.

## Shared IDE presets

List the presets available on the current host and select the matching one:

```sh
cmake --list-presets
cmake --preset linux-system-debug   # recommended Linux development
cmake --build --preset linux-system-debug
ctest --preset linux-system-debug
```

PowerShell uses the same CMake commands:

```powershell
cmake --preset windows-debug
cmake --build --preset windows-debug
ctest --preset windows-debug
```

The configure presets require `KETUPAVIEW_ENABLE_ARCHIVES=ON` and
`KETUPAVIEW_REQUIRE_ARCHIVES=ON`. They create `build/ide/<preset-name>` and are
intended to persist between IDE sessions. Do not switch a build directory
between generators, architectures, compilers, or configurations. Use a separate
build directory for each such combination.

### IDEs

- **Visual Studio:** Open the repository as a CMake project/folder and choose a
  Windows preset. For the shared presets, use the Ninja generator and an x64
  Developer environment. A native Visual Studio generator is also usable with
  a distinct build directory; CMake stages both Qt/KDE Debug and Release plugin
  variants for its multi-configuration runtime.
- **VS Code:** Install CMake Tools, open the repository root and choose the
  configure preset before the build preset. On Linux choose
  **linux-system-debug** (not legacy `linux-debug`) and debug with CodeLLDB.
  The [Linux quick start](linux-development.md#5-vs-code--code---oss-with-cmake-tools)
  has optional `settings.json`/`launch.json` templates. On Windows choose
  `windows-debug` and debug with `cppvsdbg` and
  `${command:cmake.launchTargetPath}`. `.vscode/` is ignored, so keep
  machine-specific files local.
- **Qt Creator:** Open the root `CMakeLists.txt`, select the shared preset (or a
  local kit/preset), and build the `ketupaview` target. The Qt Creator-generated
  `CMakeUserPresets.json` and `.user` files are local and ignored.

Building `ketupaview` also stages Qt/KImageFormats image plugins and the required
Windows runtime DLLs beside the selected executable. This is necessary for an
ordinary IDE launch, not just CTest. To validate actual formats after building:

```sh
ctest --test-dir build/ide/linux-system-debug -R ketupaview_image_format_tests --output-on-failure
```

On Windows, use the selected `build/ide/windows-debug` or Release directory and
add `--build-config Debug` or `Release` to CTest when using a multi-config
generator.

## Isolated Codex/agent builds

Agents must not configure or clean `build/ide/`. Reuse the shared CMake
definitions while overriding the binary directory for each task:

```sh
cmake --preset linux-system-debug -B build/agents/<task-name>/linux-system-debug
cmake --build build/agents/<task-name>/linux-system-debug
ctest --test-dir build/agents/<task-name>/linux-system-debug --output-on-failure
```

Windows follows the same pattern with `windows-debug`. Use different task paths
for candidate/baseline builds and keep benchmark results/fixtures inside their
own ignored task tree. Preserve comparison data and old build trees; cleanup is
explicit and opt-in, never part of a routine agent build.

## OS integration changes

For OS integration changes, follow the safe host mutation rules in
[`os-integration.md`](os-integration.md#developer-notes) and
[`os-integration-test-matrix.md`](os-integration-test-matrix.md). Automated
integration tests must use temporary XDG roots or a test-only filesystem/INI
registry adapter; do not change the developer's default apps, real Windows
registry, or live shell registrations.

## Explicit release builds

Release packaging is not part of ordinary development. Choose a unique ID and
use a dedicated Release build tree and a new package destination. Stop before
building if the package destination already exists. Complete platform-specific
checks, test the exact build tree, and then invoke the packaging script. Full
commands and package acceptance details are in
[`../packaging/README.md`](../packaging/README.md).

Example isolated Windows configure/build/test (PowerShell):

```powershell
$id = 'my_release_20261023'
$build = "build/release/windows-x64_$id"
$package = "release/windows-x64_$id"
if (Test-Path $package) { throw "Release destination exists: $package" }
cmake --preset windows-release -B $build
cmake --build $build
ctest --test-dir $build --output-on-failure
```

Example isolated Linux configure/build/test:

```sh
id='my_release_20261023'
build="build/release/linux-x86_64_$id"
package="release/linux-x86_64_$id"
test ! -e "$package" || { echo "Release destination exists: $package" >&2; exit 1; }
cmake --preset linux-release -B "$build"
cmake --build "$build"
ctest --test-dir "$build" --output-on-failure
```

The Windows packager and Linux AppImage script accept the explicit build tree;
the Linux AppImage must still be assembled in a fresh ext4 staging directory.
The Linux script auto-discovers hash-valid `ketupaview-pinned-*` tools under
`$HOME/tools/appimage`; set `APPIMAGE_TOOLS_DIR` only to override discovery.
Packages are unsigned local test distributions, not installers or public
releases.
