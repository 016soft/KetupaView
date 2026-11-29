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
or archive. Pages are read straight from archives into memory, without
unpacking the archive first.
Video clips found along the way play in place. It is written in C++20 with
Qt 6 and runs natively on Windows and Linux.

> Builds are not code-signed yet, so Windows SmartScreen may ask you to confirm
> the first launch.

## Download and install

Get the files from the [download page](https://ketupaview.com/en/download/) or
[GitHub Releases](https://github.com/016soft/KetupaView/releases).

| System | Download | Install |
| --- | --- | --- |
| Windows 10/11 x64 | `…-Windows-x64-Setup.exe` | Run it. Updates itself. |
| | `…-Windows-x64-Portable.zip` | Extract anywhere and run `ketupaview.exe`. |
| Linux x86_64, glibc 2.39+ (Ubuntu 24.04, Debian 13, Fedora 44 and newer) | `…-Linux-x86_64.AppImage` | `chmod +x` it and run it. Updates itself. |
| Linux x86_64, older (glibc 2.27+) | `…-Linux-x86_64-Legacy.AppImage` | The same. |
| Linux x86_64, any distribution | `…-Linux-x86_64.flatpak` | `flatpak install --user ./KetupaView-<version>-Linux-x86_64.flatpak`, then `flatpak run com.ketupaview.KetupaView` |
| macOS | — | Not supported yet. |

Not sure which AppImage? `ldd --version` prints your glibc version. The
[installation guide](docs/installation.md) covers installer options, FUSE,
file-manager integration, updates and uninstalling.

## Features

- **Browse** images, folders and archives with one key, with natural sorting,
  remembered reading positions, a [thumbnail overview](docs/thumbnail-overview.md)
  and a slideshow.
- **View** with fit, zoom, rotate and flip, fullscreen, a frameless window and
  an EXIF overlay; animated GIF, WebP and ANI play.
- **Formats:** JPEG, PNG, GIF, WebP, TIFF, HEIC/HEIF, JPEG 2000, camera RAW,
  PSD, XCF, KRA and more; ZIP and CBZ with passwords, 7z, RAR and CBR.
- **Videos** (MP4, MKV, WebM and more) play in the same view; this can be
  turned off.
- **Make it yours:** [themes](docs/themes.md), remappable keys and mouse
  buttons, five interface languages, and opt-in *Open with* and context menus
  that never change your default apps.

See [all features](docs/features.md) and
[formats and archives](docs/formats-and-archives.md) for the details.

## Contributing

Build instructions, the architecture and the release process are in the
[documentation index](docs/README.md); start with the
[development guide](docs/development.md). Contributors and coding agents also
follow [AGENTS.md](AGENTS.md).

## License

KetupaView is free and open-source software under the **GNU General Public
License version 3 only** (`GPL-3.0-only`). It is provided **as is, without
warranty**; you use it at your own risk, so keep backups of files that matter
before using features that change files, such as delete. See sections 15–16
of the [GPLv3](LICENSE). Third-party components
and their licences are listed in [NOTICE](NOTICE) and
[THIRD_PARTY.md](THIRD_PARTY.md).

Copyright © 2026 [SzabKel](https://github.com/SzabKel).
