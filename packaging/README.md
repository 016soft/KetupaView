# Release build and package notes

These are unsigned portable test distributions, not signed installers. Local
packages live under the ignored project `release/` directory. The GitHub release
workflow is manually dispatched from `main` with an existing Release tag; it
uploads the Windows portable ZIP and Linux AppImage only after both builds and
test suites pass. Run local commands from the project root. Build trees live under the
ignored project `build/` directory; local packages use these platform folders:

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
checks the resulting AppDir for both Wayland and XCB support. The separate
Ubuntu 18.04 experimental CI packager uses the same checks.

Leave `QT_QPA_PLATFORM` unset for normal automatic platform selection. To
verify explicitly in a Wayland session, run
`QT_QPA_PLATFORM=wayland ./KetupaView-x86_64.AppImage`; set it to `xcb`
to test X11 or XWayland. The portal platform theme is independent of the
QPA display backend. The CI repository tests the complete AppImage using a
headless Weston compositor alongside existing XCB tests.

## Windows x64 Release with image plugins

Verified prerequisites:

- Visual Studio x64 MSVC toolchain and Ninja
- Qt 6.12.x `msvc2022_64` with the Qt Image Formats module; set `QT_MSVC_ROOT`
  to its installation directory
- CMake 3.30 or newer (the verified host has CMake 4.4.4)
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
MSVC redistributable. Run this in PowerShell from the project root. The unique
destination must not exist:

```powershell
& .\packaging\windows\package-release.ps1 `
  -BuildDirectory $build `
  -OutputDirectory $output `
  -QtRoot $env:QT_MSVC_ROOT `
  -VcpkgInstalled (Join-Path $build 'vcpkg_installed/x64-windows') `
  -Configuration Release
```

The CMake target embeds the supplied multi-resolution Windows ICO in
`ketupaview.exe`; the Qt window icon is embedded as a PNG resource.
The app uses KetupaView's Qt settings identity; any settings stored under a
different application identity are left untouched and are not imported.

The Windows packager now prunes unreferenced root-level DLLs using MSVC
`dumpbin /DEPENDENTS`, starting from `ketupaview.exe` **and every shipped
Qt/KDE image, platform, style and icon-engine plugin**. These plugins are
required dynamic roots, even if the EXE itself does not directly import them.
Unrelated Qt plugin directories (`generic`, `networkinformation`, `tls`)
are not copied. This can eliminate unused SDK/vcpkg binaries such as
`opengl32sw.dll`, `d3dcompiler_47.dll` and unrelated compression codecs
without removing supported image formats. It writes `RUNTIME-DLLS.txt`
listing retained runtime DLLs and aborts if `dumpbin` cannot analyze
imports. Run from a Visual Studio developer environment.

The `imageformats/kimg_*.dll` files are **required** KImageFormats readers.
The `licenses/KImageFormats` subtree and Qt SPDX inventories are third-party
legal records, not accidental runtime folders; preserve them for
redistribution review.

The script refuses to overwrite output and checks for `vc_redist.x64.exe`,
`archive.dll`, `zip.dll`, KF6Archive, LibRaw, OpenJPEG, heif.dll, libde265.dll,
Qt's Windows platform plugin, and
required image plugins. The runtime test must use a `PATH` without Qt or vcpkg
directories.

### Inno Setup installer source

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
It stages `vc_redist.x64.exe` temporarily and installs it only if the system
lacks an equal/newer x64 v14 runtime. This shared Microsoft component is
not uninstalled with KetupaView. The portable ZIP retains the redistributable
for explicit manual installation on a clean machine. The separate installer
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

Inno Setup is not part of the application build dependencies. The script has
not been compiled or installed in this environment; treat the installer as
prepared, not verified, until both scopes, upgrades, handler choices, and
uninstall are exercised on disposable Windows VMs.

## Linux x86_64 AppImage

Verified build baseline: WSL Ubuntu 24.04 x86_64, GCC 13.3, Qt 6.12.0, CMake
3.30+, libarchive 3.7.2, and libzip 1.11.4. The Qt Image Formats module must be installed with
the selected Qt SDK for TIFF support. LibRaw 0.22.2, OpenJPEG 2.5.4, and
libwebp 1.6.0 and libzip 1.11.4 are restored with vcpkg; KImageFormats, KArchive, and ECM 6.31.0
are built from their pinned KDE releases. A finite 512 MiB Qt decoded-image
allocation ceiling accommodates the tested 51 MP CR2. The older audited
Ubuntu 24.04 artifact had HEIC/HEIF disabled; this feature branch instead
targets the Ubuntu 18.04 conda-forge AppImage. The older artifact targets
Ubuntu 24.04 or newer; other distributions had not been
tested. ZIP/CBZ listing and indexed member reads use statically linked libzip;
7z/RAR/CBR listing and reads use libarchive. ZIP methods unavailable in the configured libzip build
use the validated compatibility fallback described above.
It bundles KetupaView, Qt/KImageFormats plugins, KArchive and libarchive; libzip
is statically linked into KetupaView. Font/text libraries and selected runtime
dependencies are included, but not glibc or the
host X11/OpenGL graphics stack. It uses Qt's xcb plugin; Wayland sessions need
a functioning XWayland bridge. Normal mounting requires FUSE and `/dev/fuse`;
`APPIMAGE_EXTRACT_AND_RUN=1` is the fallback.
The desktop entry advertises selected supported image types and CBZ/CBR as Open
With candidates, without setting default-app ownership. It does not advertise
ZIP, 7z or RAR; those formats remain available from within KetupaView.
Native Linux installs additionally install package-owned desktop metadata and
hicolor icons via `cmake --install`. Preferences creates optional Dolphin and
Nautilus integrations only below the current user's XDG data directory; it
never writes `/usr` or changes `xdg-mime` defaults. Flatpak/Snap host context
actions are not enabled in this build.
See [`linux/native/README.md`](linux/native/README.md) for the native packaging
contract and the current Arch/AUR follow-up status.
The AppImage launcher defaults `QT_QPA_PLATFORMTHEME` to Qt's XDG desktop
portal theme, so file/folder dialogs use the desktop FileChooser portal when
available. If the portal is not advertised, Qt falls back to its base platform
dialog (the Qt widget dialog on the generic XCB theme). A user-specified
`QT_QPA_PLATFORMTHEME` is preserved. A present but malfunctioning portal may
reject requests; verify on the target desktop.

The x86_64 packaging tools are SHA-256-pinned. linuxdeploy, its Qt plugin,
and the type2 runtime currently use mutable upstream `continuous` releases;
**appimagetool uses the versioned 1.9.1 release** to avoid recurring
checksum failures when its `continuous` asset is replaced. KetupaView does
not download or replace these tools during packaging: it discovers a local
tool directory and verifies each executable against the hashes below.

| Tool | Upstream asset and build provenance | SHA-256 |
| --- | --- | --- |
| linuxdeploy | [linuxdeploy continuous](https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage), build 369, commit `07333c6e942c7d71782b66be924c5d867f9dfdfc`, built 2026-10-01 | `8aea8da0f7f7039d2a2cecb14657d752a222a5e1d3825caeef186c82f751cdd1` |
| linuxdeploy-plugin-qt | [Qt plugin continuous](https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-x86_64.AppImage), commit `9b9fca179e7312ae4a433ad6c3183d73c116180b`, published 2026-08-22 | `cfc1055b2b9dbc08412b579f20990b7b41a17b61beaa5847dc9477c96c9e9617` |
| appimagetool | [appimagetool 1.9.1](https://github.com/AppImage/appimagetool/releases/download/1.9.1/appimagetool-x86_64.AppImage), versioned release (SHA-256 published by upstream GitHub release metadata) | `ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0` |
| runtime-x86_64 | [type2-runtime continuous](https://github.com/AppImage/type2-runtime/releases/download/continuous/runtime-x86_64), commit `fedfad51acc2860b2916a1eef32ba4a500ff31ef`, published 2026-10-19 | `617aa77314d57c8b8e4fae9c3f0b35af7b30d5529cb69e98f64f92510ed98a46` |

If any upstream asset changes, the build intentionally stops until its provenance
and digest are verified. Do not disable checksum checks or silently accept a
replacement. CI retrieves appimagetool 1.9.1 from its versioned release; the
other tool URLs remain `continuous` and can be pinned to versioned releases
in a separate, tested packaging modernization. A previously downloaded
`appimagetool` from the old continuous release will not pass the new hash:
download the 1.9.1 versioned artifact into the selected tools directory.

The builder automatically searches `$HOME/tools/appimage/ketupaview-pinned-*`
for a directory containing the four exact, hash-verified tools above, newest
name first, then checks `$HOME/tools/appimage` itself. Set `APPIMAGE_TOOLS_DIR`
to override discovery; a base directory may contain a `ketupaview-pinned-*`
subdirectory. Unpinned files are rejected. Set `VCPKG_ROOT`, `QT_ROOT`, and
`CMAKE_EXE` to local tool paths. Vcpkg's downloads/build trees and installed
dependency prefix stay under the Linux home directory so symlinks work; the
application CMake build tree remains under the project.

For an interactive build, run `bash scripts/build-linux-appimage.sh` from any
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

## Acceptance checklist

Packaged ordinary builds include opt-in, private navigation tracing. The
recorder is disabled unless `--perf-log <absolute-file-path>` is supplied, uses
only that new output file, and refuses to overwrite it. Users must choose a
local destination; KetupaView does not classify mounts. The stdlib-only analyzer
is `tools/summarize_navigation_trace.py`; the manual CLI, privacy, scenario, and
interpretation instructions are in
[`docs/manual-navigation-benchmark.md`](../docs/manual-navigation-benchmark.md).

Also drag a local image, folder, and archive onto both the window and image area.

1. Launch the packaged application.
2. Open JPEG and PNG files.
3. Open ZIP, CBZ, 7z, RAR3, RAR5 and CBR archives; include an actual bundled RAR5
   solid archive. See `docs/rar-cbr-support.md` for coverage and limitations.
4. Navigate archive pages in both directions.
5. Use Mouse Back/Forward to change collections (`Ctrl+Left`/`Ctrl+Right` is
   the keyboard fallback).
6. Open Preferences and change settings.
7. Restart and confirm settings persist.
8. Switch the interface language in Preferences → General, confirm the menu and
   controls update immediately, and reopen Preferences in the selected language.
9. Test fullscreen, zoom, pan, and ordinary page navigation.

KetupaView is an image viewer and does not play video files such as MKV or WebM.
WebP image support does not include WebM video playback.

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

## HEIC/HEIF (new feature)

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
matching codec libraries. The CTest and the Ubuntu 18.04 **finished
AppImage** Xvfb test perform real HEVC decoding of the KDE sample.

Release acceptance is **pending** Windows and Linux clean-system runs on
real user HEIC samples, orientation/metadata and corrupt-file tests,
dependency security review, and assessment of HEVC patent/redistribution
requirements for intended release territories. GPL/LGPL compatibility
does not by itself settle patent permissions.
