# Build KetupaView from source

How to build KetupaView yourself and run it. If you only want to use it, the
ready-made packages on [GitHub Releases](https://github.com/016soft/KetupaView/releases)
are easier ([installation](user/installation.md)). To work on the code, read
the [developer guides](developer/README.md) after this page.

The build runs from its build folder; it does not create an installer,
AppImage or Flatpak. The first configure downloads the pinned KDE image-format
sources (KImageFormats, KArchive, ECM), so it needs internet access and takes
longer than later builds.

## Linux

Tested on Arch Linux. Other distributions work if they have **Qt 6.11 or
newer**; many still ship an older Qt (see [Qt is too old](#qt-is-too-old)).

### 1. Install the dependencies

Arch Linux:

```sh
sudo pacman -S --needed base-devel cmake ninja git pkgconf \
  qt6-base qt6-tools qt6-imageformats qt6-translations \
  qt6-multimedia qt6-multimedia-ffmpeg \
  libraw openjpeg2 libwebp libzip libarchive lcms2 libheif libde265
```

On another distribution, install the development packages of:

- a C++20 compiler, CMake 3.30+, Ninja, Git, pkg-config;
- Qt 6.11+: Base (with DBus), Tools, Image Formats, Translations, Multimedia
  and its FFmpeg plugin;
- libarchive, libzip, libwebp, LibRaw, LittleCMS 2, OpenJPEG, libheif 1.17+
  and libde265.

`bash scripts/check-linux-dev.sh` lists anything still missing. It only
checks; it installs nothing.

### 2. Build

```sh
git clone https://github.com/016soft/KetupaView.git
cd KetupaView
cmake --preset linux-system-release
cmake --build --preset linux-system-release
```

### 3. Run

```sh
./build/ide/linux-system-release/ketupaview
```

### Qt is too old

Install Qt 6.12 (Desktop gcc 64-bit) with the
[Qt online installer](https://www.qt.io/download-qt-installer), and tick
**Qt Image Formats** and **Qt Multimedia** under *Additional Libraries*. Then
point the configure step at it:

```sh
cmake --preset linux-system-release -DCMAKE_PREFIX_PATH="$HOME/Qt/6.12.0/gcc_64"
cmake --build --preset linux-system-release
```

The other libraries still come from your distribution.

## Windows

### 1. Install the tools

- **Visual Studio 2022** (or its Build Tools) with the *Desktop development
  with C++* workload. It includes CMake and Ninja.
- **Git**.
- **Qt 6.12**, MSVC 2022 64-bit, from the
  [Qt online installer](https://www.qt.io/download-qt-installer). Tick
  **Qt Image Formats** and **Qt Multimedia** under *Additional Libraries*.
- **vcpkg**: `git clone https://github.com/microsoft/vcpkg.git C:\vcpkg` and
  run `C:\vcpkg\bootstrap-vcpkg.bat`. The build installs the image and archive
  libraries through it.

### 2. Build

Open **x64 Native Tools Command Prompt for VS 2022** from the Start menu and
run, with your own Qt path:

```bat
set QT_MSVC_ROOT=C:\Qt\6.12.0\msvc2022_64
set VCPKG_ROOT=C:\vcpkg
git clone https://github.com/016soft/KetupaView.git
cd KetupaView
cmake --preset windows-release
cmake --build --preset windows-release
```

The first build also compiles the vcpkg libraries, which takes a while.

### 3. Run

```bat
build\ide\windows-release\ketupaview.exe
```

The Qt and library DLLs are copied next to the executable, so it runs from
there.

## Optional: run the tests

```sh
ctest --preset linux-system-release      # Linux
ctest --preset windows-release           # Windows
```
