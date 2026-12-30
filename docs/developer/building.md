# Building KetupaView

For developers: requirements, SDK setup, CMake presets, IDEs and isolated
agent builds on Windows and Linux. To build once and run it, the short
[build from source](../build-from-source.md) is enough. Running the tests is
in [testing](testing.md).

KetupaView has one CMake project for development and releases. The checked-in
presets use Ninja and stable, reusable IDE build directories. They contain no
machine-specific SDK or dependency paths.

## Pick your path

| You are on | Start with |
| --- | --- |
| Linux, system libraries, VS Code (recommended on Linux) | [Linux development setup](linux-development.md): `linux-system-debug`, no vcpkg |
| Windows with MSVC | [Requirements](#requirements) and [Windows SDK environment](#windows) below |
| Linux, building Windows natively in a VM | [Windows VM](windows-vm/README.md): QEMU/KVM + libvirt + SSH; syncs uncommitted edits into the VM, keeps its build cache, does not modify CI |
| Linux, controlled prefix for a local AppImage | [Prefix mode](#linux) below and [packaging](../../packaging/README.md#local-appimage-from-a-dependency-prefix) |

## Requirements

| Platform | Required tools and dependencies |
| --- | --- |
| Windows x64 (validated target) | Visual Studio C++ workload/MSVC x64, CMake 3.30+, Ninja, Git, Qt **6.12.x `msvc2022_64`** with **Qt Image Formats**, **Qt LinguistTools/Qt Tools**, and **Qt Translations** (`qtbase` catalogs), **Qt Multimedia** (video playback), and vcpkg. The checked-in vcpkg manifest restores libarchive, libzip, libwebp, LibRaw, OpenJPEG, libheif, libde265 and host pkgconf. |
| Linux x86_64 native development | GCC/Clang C++20, CMake 3.30+, Ninja, Git, pkg-config, Qt **6.11+** (Windows and the AppImages are released with 6.12, the Flatpak with 6.11) including Qt DBus, Qt Image Formats (TIFF), Qt Tools/LinguistTools and Qt Translations; system libarchive, libzip, WebP, LibRaw, OpenJPEG, libheif >=1.17, libde265 and lcms2 development packages; Qt Multimedia with its FFmpeg plugin for video playback. **No vcpkg required**. Follow [Linux development setup](linux-development.md). |
| Linux controlled prefix | `linux-debug` / `linux-release` presets with a Qt SDK and a pinned vcpkg dependency prefix, for a local AppImage build; see [packaging](../../packaging/README.md#local-appimage-from-a-dependency-prefix). |
| macOS | **Not supported yet.** CMake has platform-aware TIFF/plugin suffix and loader-path handling, but nothing has been built or tested; there is no macOS preset or package workflow. |

### Video playback (Qt Multimedia)

Video files play through **Qt Multimedia** and its FFmpeg backend; the image
canvas draws the decoded frames. No separate multimedia library is built or
loaded by KetupaView.

| CMake option | Default | Effect |
| --- | --- | --- |
| `KETUPAVIEW_ENABLE_VIDEO` | ON | Link Qt Multimedia and play video files; configure fails if the module is missing. `OFF` builds an image-only viewer |

**Windows:** install the **Qt Multimedia** module for the `msvc2022_64` kit
(the Windows VM bootstrap does this with aqtinstall). Qt ships its LGPL
FFmpeg build (`avcodec-*.dll`, `avformat-*.dll`, ...) with the module, and
`windeployqt` deploys them with the `multimedia` plugins.

**Linux:** install the distribution's Qt Multimedia package including its
FFmpeg plugin (Arch: `qt6-multimedia` and `qt6-multimedia-ffmpeg`; Debian and
Ubuntu: `qt6-multimedia-dev` and the FFmpeg plugin package). Distribution
FFmpeg builds may be GPL; a redistributed package must use an LGPL build like
Qt's own.

`ketupaview_qt_video_player_tests` decodes every video fixture and checks the
transport; see [formats and archives](formats-and-archives.md#tests).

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
select `linux-system-debug`; see [Linux development setup](linux-development.md).
The system provider uses pkg-config and standard CMake discovery. Do not set
`QT_ROOT`, `VCPKG_ROOT`, `LIBZIP_DIR` or the dependency-prefix variable unless
you are intentionally selecting a controlled prefix build. For a nonstandard
Qt 6.12 SDK location, use an ignored `CMakeUserPresets.json` to set
`CMAKE_PREFIX_PATH`.

**Prefix mode:** `linux-debug` and `linux-release` need the following
variables. The dependency prefix is prepared with the pinned vcpkg workflow
described in [`packaging/README.md`](../../packaging/README.md).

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
  [Linux development setup](linux-development.md#vs-code--code---oss)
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

### Tests

Smoke tests, the file-size check and the Python test scripts are described in
[testing](testing.md).

## Isolated agent builds

Agents must not configure or clean `build/ide/`. Reuse the shared CMake
definitions while overriding the binary directory for each task:

```sh
cmake --preset linux-system-debug -B build/agents/<task-name>/linux-system-debug
cmake --build build/agents/<task-name>/linux-system-debug
ctest --test-dir build/agents/<task-name>/linux-system-debug --output-on-failure
```

Windows follows the same pattern with `windows-debug`. Use different task paths
for candidate/baseline builds and keep benchmark results/fixtures inside their
own ignored task tree.

A task's build tree takes several gigabytes, so remove it when the task is
finished:

- Delete only your own `build/agents/<task-name>/` (and its logs), once the
  change is merged or abandoned and nothing runs from it. Remove a temporary
  Git worktree with `git worktree remove`, after checking that its work is
  merged or no longer needed.
- Keep a tree while its benchmark baseline or results are still needed. Copy
  results worth keeping out of `build/agents/` first, then delete the tree.
- Never delete another task's tree, `build/ide/`, `build/release/` or
  `release/` unless the user asks for it.

## OS integration changes

For OS integration changes, follow the safe host mutation rules in
[OS integration internals](os-integration.md#developer-notes) and the
[test matrix](os-integration-test-matrix.md). Automated
integration tests must use temporary XDG roots or a test-only filesystem/INI
registry adapter; do not change the developer's default apps, real Windows
registry, or live shell registrations.

## Explicit release builds

Release packaging is not part of ordinary development. Choose a unique ID and
use a dedicated Release build tree and a new package destination. Stop before
building if the package destination already exists. Complete platform-specific
checks, test the exact build tree, and then invoke the packaging script. Full
commands and package acceptance details are in
[`packaging/README.md`](../../packaging/README.md).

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
Local packages are unsigned test builds; releases come from
KetupaView-CI (see [releasing](releasing.md)).
