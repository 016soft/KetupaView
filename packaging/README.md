# Release build and package notes

KetupaView ships an unsigned Windows portable ZIP and Inno Setup installer,
two Linux AppImages (main and Legacy) and a Flatpak bundle. Release packages
are built by KetupaView-CI; [`../docs/developer/releasing.md`](../docs/developer/releasing.md)
describes versioning, tags and turning a CI run into a draft release. This
page covers what the packagers do and how to build a package locally.

Everything needed to build the Windows packages, the main AppImage and the
Flatpak is in this repository; CI only adds orchestration, extra tests on
clean systems and publishing:

| Package | Local build |
| --- | --- |
| Windows portable ZIP and installer | [Windows x64 Release](#windows-x64-release-with-image-plugins) |
| Main AppImage (Ubuntu 24.04, glibc 2.39+) | `packaging/linux/ubuntu24.04/build.sh` (Docker), see [below](#main-appimage-distribution-libraries) |
| Flatpak | `packaging/flatpak/build-flatpak.sh`, see [Linux Flatpak](#linux-flatpak) |

The Legacy AppImage (Ubuntu 18.04, conda-forge) is built only by
KetupaView-CI. Local
packages live under the ignored project `release/` directory. Run local
commands from the project root. Build trees live under the ignored project `build/` directory; local
packages use these platform folders:

- Windows x64: `release/windows-x64_<name_and_version>`
- Linux x86_64: `release/linux-x86_64_<name_and_version>`
- Future platforms: `release/<platform-arch>`

Check that the relevant release directory does not already exist before
building. Do not overwrite or delete an existing artifact to make room; the
packaging workflow must stop if its canonical destination is already present.

## Linux display backends

The Linux AppImage includes Qt 6.12 native Wayland and XCB platform plugins.
The packager normalizes the embedded RPATH of Qt SDK plugins which otherwise
search the wrong directory after relocation. This ensures Qt's JPEG and SVG
plugins resolve their required codec/Qt libraries from the bundle instead of
depending on the host distribution's versions. Packaging requires `patchelf`
and `readelf`; the plugins and their declared image dependencies are checked.
`packaging/linux/qt-wayland.sh` checks the Qt SDK for the unified
`platforms/libqwayland.so` and matching `libQt6WaylandClient.so.6`,
requests that the Wayland platform plugin be included by linuxdeploy, and
checks the resulting AppDir for both Wayland and XCB support. The Legacy
AppImage packager in KetupaView-CI uses the same checks.

Leave `QT_QPA_PLATFORM` unset for normal automatic platform selection. To
verify explicitly in a Wayland session, run
`QT_QPA_PLATFORM=wayland ./KetupaView-x86_64.AppImage`; set it to `xcb`
to test X11 or XWayland. The portal platform theme is independent of the
QPA display backend. The CI repository tests the complete AppImage using a
headless Weston compositor alongside existing XCB tests.

## Windows x64 Release with image plugins

Verified prerequisites (the versions release builds use):

- Visual Studio 2022 Build Tools with the x64 MSVC v143 toolchain and a
  Windows 10/11 SDK
- Qt 6.12.0 `win64_msvc2022_64` with the Qt Image Formats and Qt Multimedia
  modules; set `QT_MSVC_ROOT` to its `msvc2022_64` directory. With
  aqtinstall: `aqt install-qt windows desktop 6.12.0 win64_msvc2022_64 -m
  qtimageformats qtmultimedia`
- CMake 3.30 or newer, Ninja and aqtinstall; release builds pin CMake
  3.31.10, Ninja 1.13.2 and aqtinstall in
  [`windows/requirements-tools.txt`](windows/requirements-tools.txt)
  (`py -3 -m pip install -r packaging/windows/requirements-tools.txt`)
- Inno Setup 6.7.4 for the installer
- vcpkg checkout; set `VCPKG_ROOT` to its installation directory
- `vcpkg.json` pins baseline
  `3cd21e48a75f67acfef289da52893ce79144aaa1`; manifest restore provides
  libarchive 3.8.9, libzip 1.11.4, libwebp 1.6.0, LibRaw 0.22.2,
  OpenJPEG 2.5.4, libheif 1.23.5, libde265 1.1.3, and host pkgconf.
- KImageFormats, KArchive, and Extra CMake Modules are built from their pinned
  KDE Frameworks 6.31.0 releases. The HEIC/HEIF/HIF reader is enabled,
  and libheif's default x265 encoder features are explicitly disabled.
- KetupaView sets Qt's decoded-image allocation ceiling to a finite 512 MiB for
  high-resolution RAW files.
- Archive image entries have a configurable uncompressed-size limit (256 MiB by
  default; Unlimited is available in Image Processing preferences). This is
  separate from Qt's decoded-image allocation ceiling.

Run these commands from the project root in an x64 Visual Studio Developer
PowerShell/Command Prompt. Set the environment variables to local installation
paths; do not add machine-specific paths to tracked files. The source checkout
can be moved to a shorter temp path with `KETUPAVIEW_KDE_SOURCE_ROOT` if Windows
long-path support is disabled. Use a unique release ID and a dedicated Release
build tree, never an IDE build directory.

```powershell
$id = 'kimageformats_qt612_20261023'
$build = "build/release/windows-x64_$id"
$output = "release/windows-x64_$id"
if (Test-Path $output) { throw "Release destination already exists: $output" }
cmake --preset windows-release -B $build
cmake --build $build
ctest --test-dir $build --output-on-failure
```

`KETUPAVIEW_REQUIRE_ARCHIVES=ON` makes missing libarchive or libzip a configure
error, not a silent stub selection. ZIP/CBZ listing and indexed member reads
use libzip; 7z/RAR/CBR listing and reads use libarchive. RAR/CBR use the existing
libarchive runtime and add no package dependency. ZIP compression methods not
available in the configured libzip build use a narrow libarchive fallback only
when the normalized member name is unique. Corruption, identity mismatches,
encryption and size-policy failures do not fall back. CMake reports both versions.
`windeployqt --no-translations` stages Qt runtime/plugin files. KetupaView embeds
its own catalogs and the merged Qt `qtbase` catalogs as application resources, so
there are no sidecar `.qm` files and Qt translation deployment is intentionally
disabled. The package script adds the
KImageFormats plugins, Qt's TIFF plugin, the vcpkg/KDE runtime DLLs, and the
app-local Visual C++ runtime. Run this in PowerShell from the project root. The unique
destination must not exist:

```powershell
& .\packaging\windows\package-release.ps1 `
  -BuildDirectory $build `
  -OutputDirectory $output `
  -QtRoot $env:QT_MSVC_ROOT `
  -VcpkgInstalled (Join-Path $build 'vcpkg_installed/x64-windows') `
  -Configuration Release
```

Then create the portable ZIP. `new-portable-zip.ps1` writes every entry below
one top folder named after the package directory (release packages name it
`KetupaView-Windows-x64-Portable`), with `/` separators, and checks the
result; the ZIP must not exist yet:

```powershell
& .\packaging\windows\new-portable-zip.ps1 -PackageDirectory $output -ZipFile "$output.zip"
```

The CMake target embeds the supplied multi-resolution Windows ICO and version
resource in `ketupaview.exe`; the Qt window icon is embedded as a PNG resource.
`CMakeLists.txt` supplies the version for the executable, About dialog, and
generated `ketupaview-version.json`. The packager checks the executable's
ProductVersion against this metadata and copies it to the deployment root.
The app uses KetupaView's Qt settings identity; any settings stored under a
different application identity are left untouched and are not imported.

The Windows packager prunes unreferenced root-level DLLs using MSVC
`dumpbin /DEPENDENTS`, starting from `ketupaview.exe` **and every shipped
Qt/KDE image, platform, style and icon-engine plugin**. These plugins are
required dynamic roots, even if the EXE itself does not directly import them.
Unrelated Qt plugin directories (`generic`, `networkinformation`) are not
copied; of `tls`, only `qschannelbackend.dll` is kept for the update check. This can eliminate unused SDK/vcpkg binaries such as
`opengl32sw.dll`, `d3dcompiler_47.dll` and unrelated compression codecs
without removing supported image formats. It writes the retained runtime
DLLs to `<package>-RUNTIME-DLLS.txt` **next to** the package directory (a
packaging diagnostic, not shipped; `-RuntimeReportFile` overrides the path)
and aborts if `dumpbin` cannot analyze imports. Run from a Visual Studio
developer environment.

The Microsoft Visual C++ runtime is deployed **app-locally**: the DLLs of the
toolset's redistributable folder (`VC\Redist\MSVC\<version>\x64\Microsoft.VC*.CRT`,
found through `VCToolsRedistDir` or `vswhere`) are staged before pruning, so
only the ones a shipped binary imports remain (`vcruntime140*.dll`,
`msvcp140*.dll`). Neither package ships or runs `vc_redist.x64.exe`, so the
portable ZIP runs on a clean PC and a per-user installation needs no
administrator. The universal CRT is part of Windows 10/11. App-local copies are
not serviced by Windows Update; every release ships the current runtime.
Only Qt's FFmpeg multimedia backend is shipped (`windowsmediaplugin.dll` is
removed). KArchive is built without OpenSSL (`CMAKE_DISABLE_FIND_PACKAGE_OpenSSL`),
so no `libcrypto` DLL is shipped.

The `imageformats/kimg_*.dll` files are **required** KImageFormats readers.

Licence notices are `LICENSE.txt`, `NOTICE.txt` and one generated
`THIRD-PARTY-NOTICES.txt` in the package root; there is no `licenses/` folder.
After pruning, `packaging/third-party/generate-notices.py` maps every shipped
DLL to a component in `packaging/third-party/components.json` and fails on an
unattributed DLL or a licence without text. It needs Python 3.9+ (`py -3` or
`python`). See [`third-party/README.md`](third-party/README.md). The installer
removes files of earlier builds that the package no longer ships (the old
`licenses` folder, `libmpv-2.dll`, the Qt OpenGL DLLs, `libcrypto-3-x64.dll`,
`windowsmediaplugin.dll` and `RUNTIME-DLLS.txt`).

The script refuses to overwrite output, refuses a package with diagnostics,
`vc_redist.x64.exe`, `libcrypto-3-x64.dll` or empty folders, and checks for the
Visual C++ runtime DLLs,
`archive.dll`, `zip.dll`, KF6Archive, LibRaw, OpenJPEG, heif.dll, libde265.dll,
Qt's Windows platform plugin, and
required image plugins. The runtime test must use a `PATH` without Qt or vcpkg
directories.

### Inno Setup installer

When running on Windows, KetupaView holds a named mutex until it exits.
The built-in Inno Setup `AppMutex` directive checks this mutex before
**installation and uninstallation**. If KetupaView is open, Inno prompts
the user to close all instances and retry or cancel; it does not forcibly
terminate the processes. The mutex is *not* a single-instance lock, and
does not change the behavior of the portable build.

The existing integration metadata check verifies that the app and installer
use the same mutex name. A **new Windows executable build is required**:
recompiling the installer from a previously built portable ZIP does not
add the mutex to that older executable.

VM test: launch KetupaView, start its uninstaller and confirm it asks to
close the application. Cancel should leave the installation intact. Close
all KetupaView instances, then rerun uninstall and verify the packaged EXE
and DLLs are gone. Also test an installer upgrade with KetupaView open.

The installer offers optional **Start Menu** and **Open with** tasks (checked
by default) and an optional desktop shortcut (unchecked). Open with writes
the installed ProgIDs from the catalog; it never sets Windows defaults or
touches UserChoice. The installation scope remains per-user or all-users.
It installs the package's files as they are, including the app-local Visual
C++ runtime DLLs, so it runs no `vc_redist` step and needs no administrator
for a per-user installation. `ketupaview-version.json` (packaging metadata the
installer build reads) is not installed. The separate installer
CI pins the Inno Setup 6.7.4 compiler, and code signing remains future work.


`packaging/windows/inno/ketupaview.iss` consumes the already deployed directory
from `package-release.ps1`. It supports Inno Setup 6 current-user and
all-users modes, registers only the catalog's image/CBZ/CBR Open With types, and
does not register ZIP/7z/RAR or write default-app values. RAR remains
context-menu-only. Use the wrapper only with
a new output directory:

```powershell
$installerOutput = 'release/windows-x64_ketupaview-installer_<unique-id>'
if (Test-Path $installerOutput) { throw "Refusing existing installer output: $installerOutput" }
./packaging/windows/inno/build-installer.ps1 `
  -PackageDirectory $output `
  -OutputDirectory $installerOutput
```

Inno Setup is not part of the application build dependencies. The CI installer
workflow compiles it from an existing portable package. The builder reads
`ketupaview-version.json` from that package, checks it against the packaged
executable, and passes the version to Inno; there is no independent installer
version to edit. A ZIP built before version metadata was added must be rebuilt
before it can be used with this builder. Both scopes, custom paths, upgrade
behavior, and clean uninstall still need native testing on disposable Windows
VMs as part of release acceptance.

## Linux x86_64 AppImage

There are two AppImages, both built for releases by KetupaView-CI. The main
one can be built from this repository alone (see
[below](#main-appimage-distribution-libraries)):

| Package | Built on | Libraries | Runs on |
| --- | --- | --- | --- |
| `KetupaView-x86_64.AppImage` (main) | Ubuntu 24.04 | Ubuntu's own packages and the official Qt 6.12 SDK with its LGPL FFmpeg, built in [`linux/ubuntu24.04/`](linux/ubuntu24.04/) and packaged by `build-appimage.sh` (see [below](#main-appimage-distribution-libraries)) | glibc 2.39+ |
| `KetupaView-x86_64-Legacy.AppImage` | Ubuntu 18.04 | conda-forge Qt 6.12 and LGPL FFmpeg, vcpkg image libraries, packaged by the CI repository's `docker/ubuntu18.04-conda` scripts | glibc 2.27+ |

Both bundle KetupaView, Qt with its Wayland and XCB platform plugins, Qt
Multimedia, the KImageFormats plugins, KArchive and the archive libraries.
glibc and the host's X11/OpenGL graphics stack are not bundled. Normal
mounting needs FUSE and `/dev/fuse`; `APPIMAGE_EXTRACT_AND_RUN=1` is the
fallback. `packaging/linux/README.txt` is the user README inside both.

The desktop entry advertises selected image types and CBZ/CBR as Open With
candidates without setting default-app ownership; ZIP, 7z and RAR are not
advertised. Preferences creates optional Dolphin, Nemo, Nautilus and Caja
integrations only below the current user's XDG data and config directories; it
never writes `/usr` or
changes `xdg-mime` defaults. See
[`docs/developer/os-integration.md`](../docs/developer/os-integration.md) and, for native
packages, [`linux/native/README.md`](linux/native/README.md).

The AppImage launcher defaults `QT_QPA_PLATFORMTHEME` to Qt's XDG desktop
portal theme, so file and folder dialogs use the desktop FileChooser portal
when available. If the portal is not advertised, Qt falls back to its own
dialog. A user-specified `QT_QPA_PLATFORMTHEME` is preserved.

The x86_64 AppImage packaging tools are pinned in one authoritative file,
[`linux/appimage-tools.lock`](linux/appimage-tools.lock). Each entry contains
the SHA-256 digest, the exact local filename and an upstream **versioned**
release URL. [`linux/download-appimage-tools.sh`](linux/download-appimage-tools.sh)
`<dir>` downloads exactly these URLs, verifies each binary, and keeps a tool
only after its checksum matches; files that already match are reused. Local packaging
uses the same lockfile for verification. No workflow downloads mutable
`continuous` or `latest` packaging-tool releases.

| Tool | Pinned upstream version |
| --- | --- |
| linuxdeploy | `1-alpha-20251107-1` |
| linuxdeploy-plugin-qt | `1-alpha-20250213-1` |
| appimagetool | `1.9.1` |
| AppImage type2 runtime | `20251108` |

The Qt-plugin SHA-256 was measured by downloading the tagged release on the
KetupaView CI runner; the other three digests are published by upstream
GitHub release metadata. This lockfile is deliberately immutable during a
normal build. Updating a tool requires reviewing the upstream release,
changing its URL and digest together, and re-running both AppImages'
distribution tests in CI. Do not disable checksum checks or accept
a replacement binary silently. Older local tool directories will be
rejected if they contain different files; fetch the pinned versions.

The builder automatically searches `$HOME/tools/appimage/ketupaview-pinned-*`
for a directory containing the four exact, hash-verified tools above, newest
name first, then checks `$HOME/tools/appimage` itself. Set `APPIMAGE_TOOLS_DIR`
to override discovery; a base directory may contain a `ketupaview-pinned-*`
subdirectory. Unpinned files are rejected. Set `VCPKG_ROOT`, `QT_ROOT`, and
`CMAKE_EXE` to local tool paths. Vcpkg's downloads/build trees and installed
dependency prefix stay under the Linux home directory so symlinks work; the
application CMake build tree remains under the project.

### Local AppImage from a dependency prefix

For an interactive build, run `bash scripts/build-local-appimage.sh` from any
directory. It reuses environment settings and discovers Qt/dependency paths
from qmake, existing CMake caches, and standard home-directory locations. It
also prefers CMake 3.30+ over older system CMake versions when found in the
local tools directory. It prompts only when a required value cannot be found,
then configures, builds, tests, and packages using a unique release ID. It
refuses existing build/package destinations and requires a fresh ext4 staging
location.
The AppImage script stages libzip's copyright notice from
`${DEPENDENCY_PREFIX}/share/libzip/copyright`, falling back to
`libzip-v1.11.4-LICENSE` in the selected tools directory. Set
`LIBZIP_COPYRIGHT_FILE` to use another notice file. License notices are copied
without checksum validation; the SHA-256 manifest covers only the executable
AppImage tools.

```bash
PROJECT_DIR="$(pwd -P)"
RELEASE_ID='kimageformats_qt612_20261023'
BUILD_DIR="$PROJECT_DIR/build/release/linux-x86_64_${RELEASE_ID}"
RELEASE_DIR="$PROJECT_DIR/release/linux-x86_64_${RELEASE_ID}"
VCPKG_DEPENDENCY_ROOT="$HOME/.local/share/ketupaview-tools/kif-vcpkg-installed"
DEPENDENCY_PREFIX="$VCPKG_DEPENDENCY_ROOT/x64-linux"
test ! -e "$RELEASE_DIR" || { echo "Release destination already exists: $RELEASE_DIR" >&2; exit 1; }
export VCPKG_FORCE_SYSTEM_BINARIES=1
export VCPKG_DOWNLOADS="$HOME/.cache/ketupaview-vcpkg/downloads"
"$VCPKG_ROOT/vcpkg" install libraw openjpeg libwebp libzip --triplet x64-linux --classic \
  --x-install-root="$VCPKG_DEPENDENCY_ROOT" \
  --x-buildtrees-root="$HOME/.cache/ketupaview-vcpkg/buildtrees" \
  --downloads-root="$VCPKG_DOWNLOADS"
export KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX="$DEPENDENCY_PREFIX"
"$CMAKE_EXE" --preset linux-release -B "$BUILD_DIR"
"$CMAKE_EXE" --build "$BUILD_DIR" --parallel
ctest --test-dir "$BUILD_DIR" --output-on-failure

STAGING_DIR="$(mktemp -d "$HOME/ketupaview-appimage.XXXXXX")"
trap 'rm -rf "$STAGING_DIR"' EXIT
bash "$PROJECT_DIR/packaging/linux/build-appimage.sh" \
  "$BUILD_DIR" "$STAGING_DIR"
mkdir -p "$PROJECT_DIR/release"
mkdir "$RELEASE_DIR"
install -m 755 "$STAGING_DIR/KetupaView-x86_64.AppImage" \
  "$RELEASE_DIR/KetupaView-x86_64.AppImage"
```

The output ID is an example; choose a unique destination and check it before
building. AppImage staging is on ext4, then only the final file is copied to
`release/`. `.gitattributes` keeps tracked shell/desktop inputs LF-normalized.
Inspect package dependencies with `readelf`/`ldd`; test
ordinary launch and extract-and-run mode where possible. Do not bundle glibc or
claim compatibility beyond the tested Ubuntu baseline.

### Main AppImage: distribution libraries

`build-appimage.sh` also packages a Release tree configured with
`KETUPAVIEW_DEPENDENCY_PROVIDER=SYSTEM` (the `linux-system-release` preset
with `-DCMAKE_PREFIX_PATH` pointing at an official Qt 6.12 SDK that includes
`qtimageformats` and, for video, `qtmultimedia`). It reads the provider from
the build tree's `CMakeCache.txt`; nothing changes for `PREFIX` builds.

In this mode LibRaw, OpenJPEG, WebP, libheif, libde265, libarchive and libzip
are the build distribution's shared libraries. linuxdeploy bundles what the
application and the KDE image plugins link, and its exclusion list applies
unchanged: glibc, libstdc++, zlib, fontconfig, FreeType and HarfBuzz are taken
from the host. Such an AppImage therefore runs only on distributions at least
as new as the one it was built on. `packaging/linux/system-libraries.sh`

- copies libheif's separately loaded HEVC decoder plugin (Ubuntu:
  `libheif-plugin-libde265`) to `usr/lib/libheif-plugins`; the launcher sets
  `LIBHEIF_PLUGIN_PATH` to that directory so a host's libheif plugins are
  never loaded;
- writes `BUNDLED-DISTRIBUTION-PACKAGES.txt` (bundled library, Debian package,
  version) and ships each such package's `copyright` file. Without `dpkg`
  the libraries are not mapped to packages.

This is how the main AppImage is built, in the Ubuntu 24.04 container defined
in [`linux/ubuntu24.04/`](linux/ubuntu24.04/):

| File | Role |
| --- | --- |
| `Dockerfile` | The build environment: Ubuntu 24.04 apt packages, CMake 3.31.10 from PyPI and the official Qt 6.12.0 SDK with `qtimageformats` and `qtmultimedia` (installed with aqtinstall) |
| `check-qt-sdk.sh` | Checks the SDK and the Ubuntu packages while the image is built |
| `build-appimage-in-container.sh` | Runs in the container: configures `linux-system-release`, builds, runs CTest, calls `build-appimage.sh` and refuses encoders or a GPL FFmpeg |
| `build.sh` | Runs on the host: downloads the pinned tools, builds the image and runs the container |

With Docker on a Linux x86_64 host:

```bash
packaging/linux/ubuntu24.04/build.sh            # or: --output DIR --jobs N
```

It writes `KetupaView-x86_64.AppImage`, `SHA256SUMS`, the bundled library and
package lists and `ketupaview-version.json` to `release/linux-ubuntu24.04_<id>`;
the build tree is `build/release/linux-ubuntu24.04_<id>`. Neither may exist.
The tools are cached in `APPIMAGE_TOOLS_DIR` (default
`~/.cache/ketupaview/appimage-tools`). KetupaView-CI runs the same container
and then tests the AppImage on clean distributions. Qt's SDK FFmpeg decodes AV1 only in hardware;
set `KETUPAVIEW_TEST_AV1_MAY_NEED_HARDWARE=1` for
`ketupaview_qt_video_player_tests` on a machine without an AV1-capable GPU.
The libraries this bundles (for example PulseAudio's client library through
Qt Multimedia) are listed in `BUNDLED-DISTRIBUTION-PACKAGES.txt`; the notice
layout still needs the review listed in [THIRD_PARTY.md](../THIRD_PARTY.md).

## Linux Flatpak

The Flatpak (`com.ketupaview.KetupaView`) is built with `flatpak-builder`
against KDE's stable `org.kde.Platform//6.11` runtime from the manifest
[`flatpak/com.ketupaview.KetupaView.json`](flatpak/com.ketupaview.KetupaView.json).
The runtime provides Qt 6.11 and FFmpeg; the manifest builds the image
libraries (pinned Git commits) and KImageFormats, then KetupaView from this
checkout with `-DKETUPAVIEW_USE_RUNTIME_IMAGEFORMATS=ON`, runs a CTest subset
and installs the desktop entry, icons and AppStream metainfo under the
application ID.

With Flatpak 1.16+ and `flatpak-builder`:

```bash
packaging/flatpak/build-flatpak.sh              # or: --output DIR
flatpak install --user release/flatpak_<id>/KetupaView-x86_64.flatpak
```

The script installs the KDE runtime and SDK for the current user from Flathub
when missing. Two values the manifest cannot know are added to a generated copy
of it: the commit in `KETUPAVIEW_SOURCE_COMMIT` (the build sees no `.git`; only
a clean tree records one) and the runtime's codec extension in
`KETUPAVIEW_FLATPAK_CODEC_EXTENSION` for the in-app hint. The bundle is
exported with Flathub as its runtime repository, so installing it adds Flathub,
the runtime and its codec extension. Builder state stays in
`build/flatpak/<id>`; the bundle goes to `release/flatpak_<id>`.

### AppStream metainfo

[`linux/com.ketupaview.KetupaView.metainfo.xml`](linux/com.ketupaview.KetupaView.metainfo.xml)
is what GNOME Software, KDE Discover and Flathub show: the description,
screenshots, links and release history. CMake installs it to
`share/metainfo/`, the AppImage carries it under the same name, and the
Flatpak changes its launchable to `com.ketupaview.KetupaView.desktop`. Check it
with `appstreamcli validate --no-net` (CTest runs this when `appstreamcli` is
installed); without `--no-net` it also checks that every URL is reachable,
which Flathub requires. Each version needs a `<release>` entry (see
[releasing](../docs/developer/releasing.md#appstream-release-entry)). The screenshots in
[`docs/screenshots/`](../docs/screenshots/) are placeholders.

KetupaView-CI builds from the same manifest and adds its decoding test
programs and fixtures to the package it tests; a bundle built by CI therefore
still carries them.

## Acceptance checklist

Packaged ordinary builds include opt-in, private navigation tracing. The
recorder is disabled unless `--perf-log <absolute-file-path>` is supplied, uses
only that new output file, and refuses to overwrite it. Users must choose a
local destination; KetupaView does not classify mounts. The stdlib-only analyzer
is `tools/summarize_navigation_trace.py`; the manual CLI, privacy, scenario, and
interpretation instructions are in
[`docs/developer/benchmarking/navigation-trace.md`](../docs/developer/benchmarking/navigation-trace.md).

Also drag a local image, folder, and archive onto both the window and image area.

1. Launch the packaged application.
2. Open JPEG and PNG files.
3. Open ZIP, CBZ, 7z, RAR3, RAR5 and CBR archives; include an actual bundled RAR5
   solid archive. See `docs/user/formats-and-archives.md` for coverage and limitations.
4. Navigate archive pages in both directions.
5. Use Mouse Back/Forward to change collections (`Ctrl+Left`/`Ctrl+Right` is
   the keyboard fallback).
6. Open Preferences and change settings.
7. Restart and confirm settings persist.
8. Switch the interface language in Preferences → General, confirm the menu and
   controls update immediately, and reopen Preferences in the selected language.
9. Test fullscreen, zoom, pan, and ordinary page navigation.
10. **Help → Check for updates** answers (with a token while the repository is
    private). The Windows ZIP must contain `tls/qschannelbackend.dll` (and no
    other TLS plugin); each AppImage `usr/plugins/tls/libqopensslbackend.so`
    and `usr/share/ketupaview/self-update.json` naming its own package. Run
    the update checks of [self-update internals](../docs/developer/self-update.md#release-candidate-checks) from an
    older installed version.

Every package plays video through Qt Multimedia (see
[Video playback in release packages](#video-playback-in-release-packages)), so
add the [video acceptance tests](#video-acceptance-tests) to this checklist.

Collection discovery enumerates sibling directory and supported archive names
from directory-entry metadata only. It does not inspect sibling image contents
or open sibling archives; the selected candidate is listed asynchronously when
the user navigates to it. This is deliberately filesystem-neutral: collection
navigation does not rely on classifying UNC paths, mount points, or filesystem
types. A sandboxed document portal may grant access to one selected file while
denying its parent directory, in which case sibling discovery reports that
access limitation rather than bypassing it.

CTest and CLI smoke modes are automated/headless where configured. A separate
VM, native Wayland/X11 sessions, macOS, and non-Ubuntu Linux compatibility are
not implied by WSL/offscreen results.

## Video playback in release packages

KetupaView plays video through **Qt Multimedia** and its FFmpeg backend
(`KETUPAVIEW_ENABLE_VIDEO=ON`, the default). No other multimedia library is
built, downloaded or loaded.

### Windows

Qt Multimedia is linked only by `ketupaview_video.dll`, which the application
loads on the first video. `windeployqt` (run by the build for the executable
and for that module) deploys `Qt6Multimedia.dll`, the
`multimedia` plugins (`ffmpegmediaplugin.dll` and `windowsmediaplugin.dll`;
the packager removes the latter, as only the FFmpeg backend is used) and
the LGPL FFmpeg DLLs that ship with Qt (`avcodec-*`, `avformat-*`,
`avutil-*`, `swresample-*`, `swscale-*`). `package-release.ps1` copies the
`multimedia` plugin folder, keeps it as a root when pruning to the PE import
closure, requires the plugin and checks that every FFmpeg DLL it imports is
in the package. `-RequireVideo` refuses a build without Qt Multimedia; the
Qt Multimedia SBOM is copied with the other Qt license inventories.

Qt's Windows FFmpeg has no software AV1 decoder (no libdav1d): AV1 needs an
AV1-capable GPU. H.264, HEVC and VP9 decode in software. Shipping AV1 for all
Windows users would need an FFmpeg build with libdav1d in place of Qt's.

### Linux AppImage

`build-appimage.sh` reads `KETUPAVIEW_ENABLE_VIDEO` from the build's CMake
cache (`--require-video` refuses `OFF`). It passes the video module
`ketupaview_video.so` to linuxdeploy, which places it in `usr/lib` (where the
application looks for it) and deploys Qt Multimedia and its plugins as its
dependencies. Qt Multimedia needs the host's `libOpenGL.so.0`; without it the
AppImage still starts and a video explains what to install. The script then requires
`plugins/multimedia/libffmpegmediaplugin.so` and fails if any FFmpeg library
it needs resolves outside the AppDir. `VIDEO-RUNTIME.txt` records the
result. The Legacy AppImage's packager in KetupaView-CI makes the same checks
and also requires LGPL licence strings in the bundled FFmpeg libraries. CI
decodes the video fixtures with each finished AppImage.

### Video acceptance tests

- `ketupaview_qt_video_player_tests` (CTest) decodes the H.264, HEVC/AAC,
  VP9/Opus, AV1/Opus and rotated fixtures and a member from memory.
- In the packaged application, in a desktop session: play
  `tests/fixtures/video_clip_*.*` from a folder and from a ZIP; pause by click
  and Space; seek, volume and mute; zoom, rotate and flip; a rotated phone
  video displays upright.
- Run `ketupaview_qt_video_player_tests --measure <4K clip> 8` and check the
  logged frame statistics for dropped frames.

A package can only be considered releasable after reviewing the actual
binaries' licenses, notices, corresponding source and codec obligations.

## HEIC/HEIF

KDE KImageFormats 6.31.0 supplies a Qt plugin `kimg_heif`. It delegates
HEIF container handling to libheif 1.23.5 and HEVC image decoding to
libde265 1.1.3. KetupaView uses this path for **read-only** HEIC, HEIF and
HIF files and image members stored inside archives. Other HEIF container
codecs are not necessarily supported.

The pinned vcpkg `libheif` port **enables x265 encoding by default**.
This application explicitly installs it with `default-features=false`,
which keeps the decoder and avoids bundling the HEVC encoder. For classic
vcpkg prefix builds, install `libheif[core]` rather than unqualified
`libheif`, with the same pinned baseline and triplet. Native Linux
development instead requires distribution-provided libheif >=1.17.0 and
libde265 development packages.

The Windows packager must ship `heif.dll`, `libde265.dll` and
`imageformats/kimg_heif.dll`. The pinned vcpkg `x64-linux` triplet
builds **static** libheif/libde265 libraries, which the KDE HEIF plugin
can incorporate without separate codec `.so` files. The AppImage must
always include `kimg_heif.so` and, **if dynamically linked**, its
matching codec libraries. The CTest and the CI tests of each **finished
package** perform real HEVC decoding of the KDE sample.

Release acceptance is **pending** Windows and Linux clean-system runs on
real user HEIC samples, orientation/metadata and corrupt-file tests,
dependency security review, and assessment of HEVC patent/redistribution
requirements for intended release territories. GPL/LGPL compatibility
does not by itself settle patent permissions.
