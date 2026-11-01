# KetupaView

Cross-platform Qt 6 Widgets application (C++20, CMake). Linux is the primary target; Windows is built from the same source. macOS is not yet verified or claimed.

## Current first-viewer features

- Open a supported image, folder, or ZIP/CBZ/7z/RAR/CBR archive from the File menu, or pass one or more paths on the command line; when several are supplied, only the first is opened. Folder/archive open selects the first naturally sorted supported image; `Ctrl+Shift+O` opens a folder picker. **File → Exit** closes the application.
- Drop a local image, folder, or supported archive onto the window or image area to open it through the same logic as File → Open. If multiple URLs are dropped, KetupaView opens the first local item.
- Browse pages with Left/Right and mixed neighboring image folders and ZIP/CBZ/7z/RAR/CBR archives with `Ctrl+Left`/`Ctrl+Right`. Qt Back/Forward mouse buttons default to previous/next collection. Folder-image, archive-page, and collection boundaries have separate Stop/Wrap preferences; defaults stop. Collection navigation opens the first image by default; enable **Remember the last image when switching folders or archives** in General preferences to restore the last viewed image when revisiting a collection.
- Fit-to-window and fit-to-width, actual-size, quarter-turn rotation, horizontal/vertical flips, and fullscreen. By default, wheel up/down changes images and dragging the image moves the window instead of panning.
- Decode formats supported by the Qt/KImageFormats plugins shipped with the build. ZIP/CBZ listing and indexed member reads use libzip, including password-protected image members (traditional ZIP and libzip-supported AES encryption). When needed, a password dialog offers session-only remembering, automatic reuse for later archives, and an optional show-password toggle. Passwords are never written to settings or disk. ZIP/CBZ retains a libarchive compatibility fallback for selected unencrypted cases; 7z, RAR and CBR use libarchive and do not currently support password entry. CBR is a RAR-based comic archive, not a separate codec. Archive entries are read on demand without permanent extraction. Collection discovery uses sibling metadata only, and the selected folder/archive is listed asynchronously. The last committed image remains visible while replacement content loads; failures show a warning and page navigation can continue past unsupported or oversized entries. The archive-entry limit defaults to 256 MiB per image and can be set to Unlimited in Image Processing preferences. See the [image format support notes](docs/image-format-support.md), [archive password support](docs/archive-password-support.md), and [RAR/CBR compatibility notes](docs/rar-cbr-support.md).
- With Qt 6.12 and KImageFormats 6.31, normal folder/archive discovery includes `.jpe`, `.jps`, `.pnm`, `.picon`, `.tga`, `.tiff`, `.jp2`, ANI, camera RAW, FF, XCF, IFF, KRA/ORA, PXR, TIM, PFM/PHM, PSD, HDR, SCT, and Sun Raster. HEIC/HEIF/HIF support uses the KDE HEIF plugin with libheif and the libde265 HEVC decoder. JPS is shown as a flat JPEG. Camera-RAW coverage varies by file/camera; see the [image format support notes](docs/image-format-support.md).
- Animated GIFs play automatically using Qt's GIF image plugin, including archive entries; no separate GIF decoder dependency is added.
- Still and animated WebP images are supported from files and archive entries using the vcpkg libwebp decoder on Windows and Linux.
- WebP support is for images only. KetupaView does not play video files, including MKV (`.mkv`) and WebM (`.webm`).
- The supplied KetupaView artwork is used for the application/window icon; Windows embeds the multi-size ICO, while Linux packaging includes the hicolor PNG sizes.
- Settings use the KetupaView application identity. Existing settings from other application identities are left untouched and are not imported.
- Preferences → **OS Integration** shows actual handler state and offers three independent, opt-in context groups: Images, CBZ and CBR; ZIP, 7z and RAR; and Folders. CBR is an available Open With choice; RAR remains context-menu-only. Native package metadata never changes the default app. Portable Windows and AppImage registrations are opt-in. See the [OS integration guide](docs/os-integration.md) for platform limitations.
- `Ctrl+,` opens Preferences. General, View, Slideshow, Keyboard, Mouse, and Image Processing pages persist through QSettings; shortcuts are conflict-checked and mouse bindings share the viewer command dispatcher. Tooltips are off by default. The View page controls whether dragging the image moves the window instead of panning. **View → Show EXIF information** toggles a compact, persistent overlay with the filename, file size, modification date, pixel dimensions, and format; its top-left/top-right position is configurable in View preferences.
- KetupaView's interface is available in English, Magyar, 日本語, Deutsch, and Italiano. Preferences → General → Language follows the system's supported UI language by default, and changes take effect after clicking OK. See the [internationalization guide](docs/internationalization.md) to maintain or add translations.
- **Slideshow** in the menu starts 1–9 second intervals (`Ctrl+1`…`Ctrl+9`); `Ctrl+0` stops it. These shortcuts can be reassigned in Keyboard preferences. Enable longer 10, 15, 20, 25, 30, 60, or 90 second menu intervals in Slideshow preferences; none are enabled by default. Repeat and Random are persistent menu flags and can also be changed in Preferences. Random mode visits a shuffled pass of the current collection, then stops or reshuffles according to Repeat.
- **Help → About KetupaView** shows the app logo, homepage, GPL-3.0-only licensing reference, the no-warranty notice, a version placeholder, and build time. **Check for updates** is present but disabled for now.
- The View menu's checked **Keep menu bar visible** option keeps the menu bar on screen. Uncheck it to auto-hide the bar when the pointer moves away; move the pointer to the top edge to reveal it again. In Preferences, **Hide title bar when menu bar is hidden** is enabled by default and hides the title bar and its controls along with the menu bar without recreating the window. This works in windowed and fullscreen modes.
- The app-drawn title bar provides minimize, maximize, fullscreen, and close controls. Its SVG control icons adapt to light/dark palettes; the frameless window remains resizable from all four edges and corners.
- Right-click anywhere in the main window for core file, collection-navigation, zoom, rotate/flip, containing-folder, and clipboard actions. The optional window border is cyan and 5px by default when enabled. It keeps a constant layout size across focus changes and blends into the window background while unfocused by default; View preferences can instead keep its configured color visible.
- Image scaling can be set to Fast, Smooth, or High quality in Image Processing preferences; High quality uses smooth pre-scaling when reducing an image to fit a smaller window.
- The right-click Zoom submenu includes Reset zoom (returns to the initial fit-to-window scale). Zoom in/out can be clicked repeatedly without dismissing the context menu; selecting other menu actions keeps the usual close behavior.
- Image Processing preferences also configure the maximum uncompressed size for an individual archive image (256 MiB by default; Unlimited is available). Very large entries may use substantial memory.
- **Hide status bar when menu bar is hidden** is also enabled by default. While it is hidden, a compact image counter (for example, `1/2`) is shown by default; its visibility and corner position are configurable in View preferences.

Shortcuts: `Ctrl+O` opens a file/archive, `Ctrl+Shift+O` opens a folder, Left/Right browses pages, `Ctrl+Left`/`Ctrl+Right` browses collections, `Ctrl+,` opens Preferences, `Ctrl+1`…`Ctrl+9` selects a slideshow interval, `Ctrl+0` stops the slideshow, `I` toggles the EXIF information overlay, `F` fits, `W` fits width, `1` shows actual size, `+` (Shift+3 or keypad plus) / `-` zoom, `R`/`Shift+R` rotate, `H`/`V` flip, and `F11` toggles fullscreen (`Esc` follows the configured behavior). The default mouse bindings are Back/Forward for previous/next collection, wheel up/down for previous/next image, and dragging the image to move the window. Other mouse bindings can be configured in Preferences.

Image decoding, archive/folder listing, and prefetch run asynchronously through separate worker pools with bounded/coalesced work. Generation tokens reject stale results; an active third-party read is not forcibly cancellable. Default cache budgets are 256 MiB for decoded images, 64 MiB for scaled images, and 32 MiB for validated collection listings; Image Processing preferences can adjust the cache budget. Prefetch is limited to neighboring pages.

## Quick Start: Development Builds

### Linux / Arch — recommended native dependency workflow

Install the system development packages and Qt 6.12 as described in the
[Linux + VS Code quick start](docs/linux-development.md). No vcpkg checkout,
dependency-prefix environment variables, or `CMakeUserPresets.json` are
needed when the system Qt SDK is suitable.

```sh
bash scripts/check-linux-dev.sh
cmake --preset linux-system-debug
cmake --build --preset linux-system-debug --parallel 4
ctest --preset linux-system-debug --output-on-failure
```

**In VS Code select `linux-system-debug`, NOT `linux-debug`.**
The former is labelled **Linux system libraries Debug**. The latter is a
legacy/CI prefix-based preset and fails without its dependency environment.

### Windows — existing MSVC/vcpkg workflow

Install Windows build requirements and set `QT_MSVC_ROOT` and `VCPKG_ROOT`
as documented in [development.md](docs/development.md).

```powershell
./scripts/check-deps.ps1
cmake --preset windows-debug
cmake --build --preset windows-debug
ctest --preset windows-debug
```

### Existing controlled Linux/CI workflow

The `linux-debug` and `linux-release` presets are intentionally retained
for vcpkg-prefix developer builds and AppImage CI; they still require
`QT_ROOT`, `KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX`, and potentially
`LIBZIP_DIR`. The new system-library presets do not alter those paths.

All presets keep their own build trees under `build/ide/` and require archive
support; Windows and Linux share the same CMake project. For IDE setup,
isolated agent builds, and release packaging, see
[development.md](docs/development.md). Qt Image Formats (including TIFF) is a
Qt SDK add-on; the pinned KDE KImageFormats/KArchive/ECM 6.31 sources are
built by CMake separately.

## Build and Test Notes

The Widgets smoke test constructs the main window without showing it. The viewer smoke test covers image/folder open, natural numeric order, rendering, fit/rotation/flips, Qt Back/Forward event mapping and reassignment, rapid-open latest-result handling, LRU/size limits, corrupt-file preservation, temporary-file settings persistence, and closing with work pending. Archive CTests cover ZIP/CBZ, 7z, RAR3, RAR5, CBR, nested/Unicode paths, natural ordering, bounded reads, encrypted ZIP/CBZ password validation and session reuse, rejection of encrypted RAR, malformed/oversized entries, solid-RAR scanning, page and neighboring-collection navigation, and animated GIF/WebP plus still-WebP decoding from archive members. The legacy upstream RAR v2 text fixture remains covered separately. Preferences tests cover QSettings round trips and the actual dialog's keyboard-conflict/mouse assignment UI. The image-format test verifies required KImageFormats keys, extension discovery, Qt TIFF/KIF TGA, JPEG aliases/PNM/PICON, two-frame ANI QMovie playback, and actual HEVC decoding of a HEIC sample. Core tests cover transform and sequence boundaries. On Linux, CTest uses Qt's offscreen platform plugin.

Archive support is required by default; `-DKETUPAVIEW_REQUIRE_ARCHIVES=OFF` is an explicit feature-reduced configuration that can select the stub backend. ZIP/CBZ retains its libzip indexed fast path; 7z/RAR/CBR use libarchive. The RAR/CBR tests use image-bearing RAR3/RAR5/CBR fixtures and a small upstream solid-compressed RAR5 stream with appended synthetic pages. See [`docs/rar-cbr-support.md`](docs/rar-cbr-support.md) for tested library versions and known compatibility limits. Drag-and-drop tests exercise local files on both the main window and image canvas.

For synthetic navigation/archive benchmarks and manual performance traces, see the [benchmarking guide](docs/benchmarking.md).

## Release artifacts and acceptance testing

Release packaging is a separate, explicit operation; ordinary configure/build/test workflows do not create packages. Use a unique, isolated Release build directory under `build/release/` and a new output directory under `release/`. See [`packaging/README.md`](packaging/README.md) for exact commands, packaging constraints, and the acceptance checklist. The AppImage baseline is Ubuntu 24.04 x86_64 or newer; no broader-distribution claim is made.

Windows and Linux packages are unsigned local test distributions, not installers. Review the applicable Qt, plugin, libarchive, dependency, and Microsoft runtime terms before redistribution; see [`THIRD_PARTY.md`](THIRD_PARTY.md). RAR/CBR compatibility is limited to the libarchive capabilities and test coverage documented in [`docs/rar-cbr-support.md`](docs/rar-cbr-support.md); macOS, native Wayland/X11 sessions, and non-Ubuntu-24.04 Linux compatibility remain unclaimed.




## License

KetupaView is free and open-source software licensed under the GNU General Public License version 3 only (`GPL-3.0-only`). You may use, study, fork, modify, and redistribute KetupaView, including commercially, subject to GPLv3. Distributed derivative versions must comply with GPLv3's copyleft and corresponding-source requirements.

See [LICENSE](LICENSE), [NOTICE](NOTICE), and [THIRD_PARTY.md](THIRD_PARTY.md).

## Copyright and Ownership

Copyright (C) 2026 [SzabKel](https://github.com/SzabKel).
