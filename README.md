<p align="center">
  <img src="packaging/linux/hicolor/256x256/apps/ketupaview.png" alt="KetupaView logo" width="128" height="128">
</p>

<h1 align="center">KetupaView</h1>

<p align="center">
  A fast, free and open-source image and comic viewer for single pictures,
  whole folders and archives, that can also play the videos you come across
  along the way.
</p>

<p align="center">
  <a href="https://ketupaview.com">Website</a> ·
  <a href="https://ketupaview.com/en/download/">Download</a> ·
  <a href="https://github.com/016soft/KetupaView/releases">Releases</a> ·
  <a href="https://github.com/016soft/KetupaView/issues">Report a bug</a>
</p>

KetupaView opens an image, a folder or a ZIP/CBZ/7z/RAR/CBR archive and lets
you page through it with one key; another key jumps to the neighbouring folder
or archive. Pages are read straight from archives on demand and are never
extracted to disk. When a folder or archive also holds video clips, KetupaView
can play them in place with an optional built-in [mpv](https://mpv.io) player
that uses your own mpv configuration if you like, so you never have to leave
the viewer. It stays an image viewer first: video playback can be turned off,
and the player is only loaded when you open a video (it is not yet part of the
official downloads). Themes restyle everything drawn over the image. The app
is written in C++20 with Qt 6 Widgets and runs natively on Windows and Linux
from a single codebase.

| Platform | Status |
| --- | --- |
| Windows 10/11 x64 | Available: installer and portable ZIP |
| Linux x86_64 | Available: AppImage; build from source for native packages |
| macOS | Planned; not built or tested yet |

> Official builds are not code-signed yet. Windows SmartScreen may ask you to
> confirm before the first launch.

## Installation

All official downloads are published on
[GitHub Releases](https://github.com/016soft/KetupaView/releases) and linked
from the [download page](https://ketupaview.com/en/download/).

### Windows

| Option | Status | Best for |
| --- | --- | --- |
| Installer (`KetupaView-<version>-Windows-x64-Setup.exe`) | Available | Most users |
| Portable ZIP (`KetupaView-<version>-Windows-x64-Portable.zip`) | Available | USB drives, no installation |
| Microsoft Store | Coming soon | Automatic updates through the Store |

**Installer**

1. Download `KetupaView-<version>-Windows-x64-Setup.exe` and run it.
2. Choose **current user** (the default, no admin rights) or **all users**.
3. Keep **Start Menu** and **Open with** checked if you want them. KetupaView is
   added to *Open with* for images, CBZ and CBR, but it never becomes your
   default app unless you choose it.

To uninstall, use **Settings → Apps**. The installer asks you to close any
running KetupaView windows first.

**Portable ZIP**

1. Download and extract `KetupaView-<version>-Windows-x64-Portable.zip` to any folder.
2. Run `ketupaview.exe`. On a clean machine you may also need to install the
   bundled `vc_redist.x64.exe` (Microsoft Visual C++ runtime) once.
3. Optional: turn on *Open with* and Explorer context menus in
   **Preferences → OS Integration**.

**Microsoft Store** — *coming soon.*

### Linux

| Option | Status | Best for |
| --- | --- | --- |
| AppImage (`KetupaView-<version>-Linux-x86_64.AppImage`) | Available | Any x86_64 desktop |
| Flatpak | Coming soon | Sandboxed with automatic updates |
| Build from source | Available | Distro packagers and developers |

**AppImage**

```sh
chmod +x KetupaView-<version>-Linux-x86_64.AppImage
./KetupaView-<version>-Linux-x86_64.AppImage
```

The AppImage needs FUSE. If FUSE is unavailable, run it with
`APPIMAGE_EXTRACT_AND_RUN=1`. It includes Wayland and X11 (XCB) support. To add
a menu entry, *Open with* entries, or Dolphin/Nautilus context actions, turn
them on in **Preferences → OS Integration**. They are added for your user only
and can be removed from the same page.

**Flatpak** — *coming soon.*

**From source** — see [Developing KetupaView](#developing-ketupaview) below.
`cmake --install` installs the executable, a desktop entry and icons for
distribution packages. See the
[native package notes](packaging/linux/native/README.md).

### macOS

| Option | Status |
| --- | --- |
| Disk image (`.dmg`) | Planned for the future |

macOS is not supported yet.

## Features

**Browsing**
- Open files, folders and archives from the menu, by drag and drop, from the
  command line, or with *Open with* from your file manager.
- **Left/Right** pages through the current folder or archive.
  **Ctrl+Left/Right** (or the mouse Back/Forward buttons) jumps to the
  neighbouring folder or archive.
- Files are sorted in natural order (`2.jpg` before `10.jpg`). You choose
  whether each boundary stops or wraps around.
- Optionally reopens each folder or archive at the page you last viewed.
- Slideshow with 1–9 s intervals (`Ctrl+1`…`Ctrl+9`). Longer intervals,
  repeat and random order are optional.

**Viewing**
- Fit to window, fit to width, actual size, zoom and pan, rotate and flip.
  Fullscreen.
- Animated GIF, ANI and WebP playback.
- EXIF and file information overlay, a compact page counter, and on-canvas
  navigation controls.
- Frameless window: the menu, title and status bars can hide automatically
  for a distraction-free view.
- Copy to clipboard, show in folder, and delete (with confirmation).

**Supported image formats**
- Common formats: JPEG, PNG, GIF, BMP, WebP (still and animated), TIFF, ICO.
- HEIC / HEIF / HIF (read-only), JPEG 2000, camera RAW (via LibRaw), PSD, XCF,
  KRA/ORA, TGA, HDR, PFM/PHM, IFF/ILBM, ANI, Sun Raster, and more through
  KDE KImageFormats.

**Videos (optional)**
- KetupaView is an image viewer, not a video player. When a folder or archive
  also holds the odd clip (MP4, MKV, WebM and other common formats), it can
  play it in place with a built-in [mpv](https://mpv.io) player, so you do not
  have to leave the viewer. Videos inside archives play straight from memory
  and are never extracted to disk.
- Basic controls only: play/pause, a full-width seek bar with elapsed time and
  length, volume and mute. Zoom, fit, rotate and flip apply to the video too,
  and paging with **Left/Right** works as for images.
- Uses your own mpv configuration if you want it: point **Preferences → Video**
  at a folder with `mpv.conf`, `input.conf` and scripts, or edit the minimal
  configuration KetupaView creates for itself. KetupaView's shortcuts keep
  working while a video plays.
- The player is only loaded when you open a video, and never while video
  playback is turned off. To keep memory use down, you can limit the decoder
  threads and let the player close a while after you leave videos.
- Can be turned off in **Preferences → Video**. KetupaView does not register
  itself for video files with your OS.
- On Windows, video-enabled downloads ship a verified prebuilt libmpv DLL;
  on Linux, video support needs a compatible system `libmpv.so.2`. Without it,
  image viewing continues normally. See the [roadmap](docs/roadmap.md#video-playback-in-packages).

**Themes**
- Restyle everything KetupaView draws over the image: the media controls,
  notifications and the loading indicator, the EXIF information box and the
  compact page counter. A theme only changes the look; every theme has the
  same buttons and shortcuts.
- Five built-in themes: Compact (the default), Plain black (the original look),
  Light, Glass and Ocean. Pick one in **Preferences → View → Theme**.
- Make your own in `theme.ini` next to the settings file: position, colours,
  sizes, corner radius, borders, padding and slider style for each part, either
  as a new theme or as changes to a built-in one. **Edit theme file** creates it
  with every option documented, and saved changes apply right away. Mistakes
  are listed in Preferences and never break the window.
- See [themes](docs/themes.md) for every setting.

**Archives**
- ZIP, CBZ, 7z, RAR (RAR3 and RAR5) and CBR.
- Password-protected ZIP/CBZ (traditional ZipCrypto and AES). Passwords stay in
  memory only and are never saved.
- Pages are read straight from the archive and never extracted to disk. A
  per-image size limit (256 MiB by default) guards against archive bombs.

**Customisation**
- Dark and Light appearance, with an optional custom canvas background colour.
- Remappable keyboard shortcuts with conflict checking, and configurable mouse
  buttons, wheel and clicks.
- Window border, chrome opacity, overlay positions, auto-hide delays and
  tooltips.
- Image scaling quality (Fast / Smooth / High quality), automatic EXIF
  orientation, and cache sizes.
- Interface languages: English, Magyar, Deutsch, Italiano, 日本語.
- Opt-in desktop integration: *Open with* and context-menu actions in Windows
  Explorer, Dolphin and Nautilus. KetupaView never changes your default apps.

See [formats and archives](docs/formats-and-archives.md) for exact format
coverage, video playback details and limits.

## Developing KetupaView

You need CMake 3.30+, Ninja, a C++20 compiler and Qt 6.12+. On first configure,
CMake downloads and builds the pinned KDE image plugins, so you also need
network access the first time.

**Linux (recommended dev setup, Arch Linux tested)**: uses system libraries, no
vcpkg. See the [Linux quick start](docs/linux-development.md) for the package
list and VS Code setup.

```sh
bash scripts/check-linux-dev.sh            # read-only dependency check
cmake --preset linux-system-debug
cmake --build --preset linux-system-debug --parallel
ctest --preset linux-system-debug --output-on-failure
./build/ide/linux-system-debug/ketupaview
```

**Windows (MSVC + vcpkg)**: from an x64 Developer PowerShell, with
`QT_MSVC_ROOT` and `VCPKG_ROOT` set:

```powershell
./scripts/check-deps.ps1
cmake --preset windows-debug
cmake --build --preset windows-debug
ctest --preset windows-debug
```

**Windows from Linux**: to build and run native Windows tests in a local
Windows VM from a Linux terminal, run `bash scripts/vm/linux/run.sh`. See
[Windows VM development](docs/windows-vm-development.md).

More documentation:

- [Documentation index](docs/README.md): all guides in one place
- [Development guide](docs/development.md): presets, IDEs, isolated builds
- [Architecture](docs/architecture.md): how the code is organised
- [Packaging](packaging/README.md) and [releasing](docs/releasing.md)
- [Contributor and agent rules](AGENTS.md)

## Terms of Service and License

**Terms of Service**: KetupaView is provided **"as is", without warranty of
any kind**, express or implied, including fitness for a particular purpose.
You use it at your own risk. The authors are not liable for any damage or data
loss that results from using it. Keep backups of files that matter to you,
especially before using features that change files, such as delete. See
sections 15–16 of the [GPLv3](LICENSE) for the full disclaimer.

**License**: KetupaView is free and open-source software, licensed under the
**GNU General Public License version 3 only** (`GPL-3.0-only`). You may use,
study, share and modify it, including commercially. Distributed modified
versions must follow the GPLv3 copyleft and source-code requirements.

See [LICENSE](LICENSE), [NOTICE](NOTICE) and [THIRD_PARTY.md](THIRD_PARTY.md)
for third-party components and their licenses.

Copyright © 2026 [SzabKel](https://github.com/SzabKel).
