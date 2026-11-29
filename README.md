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
can play them in place with Qt Multimedia, so you never have to leave the
viewer. It stays an image viewer first: video playback can be turned off, and
the player is only created when you open a video (it is not yet part of the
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
4. Later versions install themselves: KetupaView checks once a day (or
   **Help → Check for updates**) and asks before updating. See
   [automatic updates](docs/auto-update.md).

To uninstall, use **Settings → Apps**. The installer asks you to close any
running KetupaView windows first.

**Portable ZIP**

1. Download and extract `KetupaView-<version>-Windows-x64-Portable.zip` to any folder.
2. Run `ketupaview.exe`. Nothing needs to be installed: the Microsoft Visual
   C++ runtime DLLs are included.
3. Optional: turn on *Open with* and Explorer context menus in
   **Preferences → OS Integration**.

**Microsoft Store** — *coming soon.*

### Linux

| Option | Status | Best for |
| --- | --- | --- |
| AppImage (`KetupaView-<version>-Linux-x86_64.AppImage`) | Available | Current distributions: glibc 2.39+ (Ubuntu 24.04, Debian 13, Fedora 44 and newer) |
| AppImage, Legacy (`KetupaView-<version>-Linux-x86_64-Legacy.AppImage`) | Available | Older distributions: glibc 2.27+ (Ubuntu 18.04, Debian 10 and newer) |
| Flatpak (`KetupaView-<version>-Linux-x86_64.flatpak`) | Test bundle, not yet released | Sandboxed; uses the stable KDE 6.11 runtime from Flathub |
| Build from source | Available | Distro packagers and developers |

**AppImage**

```sh
chmod +x KetupaView-<version>-Linux-x86_64.AppImage
./KetupaView-<version>-Linux-x86_64.AppImage
```

Not sure which AppImage to take? Run `ldd --version`: 2.39 or higher means the
AppImage, anything lower means the Legacy AppImage. The Legacy build also runs
on current distributions.

The AppImage updates itself in place when you allow it (it needs write access
to its file and folder); see [automatic updates](docs/auto-update.md).

The AppImage needs FUSE. If FUSE is unavailable, run it with
`APPIMAGE_EXTRACT_AND_RUN=1`. It includes Wayland and X11 (XCB) support. To add
a menu entry, *Open with* entries, or Dolphin/Nautilus context actions, turn
them on in **Preferences → OS Integration**. They are added for your user only
and can be removed from the same page.

**Flatpak (test bundle)**

The Flatpak runs on KDE's stable `org.kde.Platform//6.11` runtime from Flathub
(Qt 6.11); Flathub Beta is not needed. It is a test bundle and not part of a
public release yet. It needs Flatpak 1.16 or newer. Download the `.flatpak`
file (`KetupaView-x86_64.flatpak` in CI builds,
`KetupaView-<version>-Linux-x86_64.flatpak` in a release) and install it with
one command in the folder that contains it. The bundle names Flathub as its
runtime source, so Flatpak adds Flathub and the runtime, including the
H.264/HEVC codec extension, by itself (answer *yes* when it asks):

```sh
flatpak install --user ./KetupaView-<version>-Linux-x86_64.flatpak
```

Run it:

```sh
flatpak run com.ketupaview.KetupaView
```

If H.264 or HEVC videos say they cannot be decoded, the codec extension was
removed later (for example by `flatpak uninstall --unused`); KetupaView shows
the command that installs it again:
`flatpak install --user flathub org.freedesktop.Platform.codecs-extra//25.08-extra`.

The bundle does not update itself. After opening a file from the file
manager, next/previous navigation needs xdg-desktop-portal 1.19 or newer on
the host. With an older
portal, **Open file** uses Qt's built-in dialog so that navigation still
works; see [OS integration](docs/os-integration.md#flatpak-and-snap).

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
- Optionally reopens each folder or archive at the page you last viewed. These
  reading positions are kept without limit unless you set one, can be
  forgotten from **Preferences → General**, and are stored without the names
  or paths of what you opened.
- **Thumbnails** (**T**, or **Navigate → Thumbnails…**) shows a grid of the
  current folder's or archive's pages; click one to jump to it. Thumbnails are
  kept in a disk cache, so even large 7z and RAR archives open quickly the
  next time.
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
  play it in place, so you do not have to leave the viewer. Videos inside
  archives play straight from memory; only one larger than 256 MiB is
  extracted to a temporary file while it plays, and removed afterwards.
- Videos are drawn by the image view itself: zoom, fit, rotate, flip and
  panning work exactly as for images, and paging with **Left/Right** works too.
- Basic controls only: play/pause, a full-width seek bar with elapsed time and
  length, volume and mute. Click the video or press **Space** to pause.
- The player is only created when you open a video, and never while video
  playback is turned off. To keep memory use down, you can let the player
  close a while after you leave videos.
- Can be turned off in **Preferences → Video**. KetupaView does not register
  itself for video files with your OS.
- Decoding uses Qt Multimedia's FFmpeg backend, shipped with the application
  like the rest of Qt. See the [roadmap](docs/roadmap.md#video-playback-in-packages).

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

You need CMake 3.30+, Ninja, a C++20 compiler and Qt 6.11+.
Qt 6.11 compatibility is experimental; Windows and both AppImage release
builds still use Qt 6.12. On first configure,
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
