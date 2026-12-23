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

<p align="center">
  <img src="docs/screenshots/readme-light-dark.webp" alt="Two KetupaView windows, one in the light and one in the dark appearance, each showing a photo" width="900">
</p>

KetupaView opens an image, a folder or a ZIP/CBZ/7z/RAR/CBR archive and lets
you page through it with one key; another key jumps to the neighbouring folder
or archive. Pages are read straight from archives into memory, without
unpacking the archive first.
Video clips found along the way play in place. It is written in C++20 with
Qt 6 and runs natively on Windows and Linux.

## Demo

https://github.com/user-attachments/assets/525f9824-52f9-4979-9732-3b0163de076d

## Download and install

Download the file for your system from the
[download page](https://ketupaview.com/en/download/) or
[GitHub Releases](https://github.com/016soft/KetupaView/releases).

| System | File | Tested on |
| --- | --- | --- |
| Windows 10/11 x64 | `KetupaView-<version>-Windows-x64-Setup.exe` (installer) or `…-Windows-x64-Portable.zip` | |
| Linux x86_64, glibc 2.39+ | `KetupaView-<version>-Linux-x86_64.AppImage` | Ubuntu 24.04+, Debian 13, Fedora 44, Rocky Linux 10, openSUSE Leap 16.0, Arch Linux |
| Linux x86_64, glibc 2.27+ | `KetupaView-<version>-Linux-x86_64-Legacy.AppImage` | Ubuntu 18.04+, Debian 10+, Fedora 28+, Rocky Linux 8+, openSUSE Leap 15.3+ |
| Linux x86_64, Flatpak 1.16+ | `KetupaView-<version>-Linux-x86_64.flatpak` | |
| macOS | not supported yet | |

Not sure which AppImage? `ldd --version` prints your glibc version.

**Windows installer:** run the `.exe`. It installs for your user without
administrator rights, adds KetupaView to the Start Menu and *Open with*, and
updates itself.

**Windows portable:** extract the ZIP anywhere and run `ketupaview.exe`.

**AppImage:** make it executable and run it. It updates itself.

```sh
chmod +x KetupaView-<version>-Linux-x86_64.AppImage
./KetupaView-<version>-Linux-x86_64.AppImage
```

**Flatpak:** install it, then run it. The first command also adds Flathub and
the KDE runtime.

```sh
flatpak install --user ./KetupaView-<version>-Linux-x86_64.flatpak
flatpak run com.ketupaview.KetupaView
```

Builds are not code-signed yet, so Windows SmartScreen may ask you to confirm
the first launch. The [installation guide](docs/user/installation.md) covers the
details: installer options, FUSE, file-manager integration, updates and
uninstalling.

## Features

- **Browse** images, folders and archives with one key, with natural sorting,
  remembered reading positions, a [thumbnail overview](docs/user/thumbnail-overview.md)
  and a slideshow.
- **View** with fit, zoom, rotate and flip, fullscreen, a frameless window and
  an EXIF overlay; animated GIF, WebP and ANI play.
- **Formats:** JPEG, PNG, GIF, WebP, TIFF, HEIC/HEIF, JPEG 2000, camera RAW,
  PSD, XCF, KRA and more; ZIP and CBZ with passwords, 7z, RAR and CBR.
- **Videos** (MP4, MKV, WebM and more) play in the same view; this can be
  turned off.
- **Make it yours:** [themes](docs/user/themes.md), remappable keys and mouse
  buttons, five interface languages, and opt-in *Open with* and context menus
  that never change your default apps.

See [all features](docs/user/features.md) and
[formats and archives](docs/user/formats-and-archives.md) for the details.

## Documentation

- **Using KetupaView:** the [user guides](docs/user/README.md) cover
  installation, features, themes, *Open with* and updates.
- **Building and developing:** the [developer guides](docs/developer/README.md)
  cover building, testing, the architecture and releasing.

## Build from source

Main dependencies: a C++20 compiler, CMake 3.30+, Ninja, Qt 6.11+ (with Image
Formats, Multimedia, Tools/LinguistTools and Translations), libarchive,
libzip, libwebp, LibRaw, LittleCMS 2, OpenJPEG, libheif and libde265. CMake fetches and
builds the pinned KDE KImageFormats itself. Windows uses MSVC and vcpkg; Linux
can use the distribution's packages.

Step-by-step commands for Linux and Windows are in
[build from source](docs/build-from-source.md).

## Contributing

Read [CONTRIBUTING.md](CONTRIBUTING.md) for the build, test and code rules,
and the [developer guides](docs/developer/README.md) for the details. Report
security problems privately, as described in [SECURITY.md](SECURITY.md).
What changed in each version is in [CHANGELOG.md](CHANGELOG.md).

## License

KetupaView is free and open-source software under the **GNU General Public
License version 3 only** (`GPL-3.0-only`). It is provided **as is, without
warranty**; you use it at your own risk, so keep backups of files that matter
before using features that change files, such as delete. See sections 15–16
of the [GPLv3](LICENSE). Third-party components
and their licences are listed in [NOTICE](NOTICE) and
[THIRD_PARTY.md](THIRD_PARTY.md).

Copyright © 2026 [SzabKel](https://github.com/SzabKel).
