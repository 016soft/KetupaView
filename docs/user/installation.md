# Installing KetupaView

For users: every download, how to install and run it, and how updates and
uninstalling work.

All official downloads are published on
[GitHub Releases](https://github.com/016soft/KetupaView/releases) and linked
from the [download page](https://ketupaview.com/en/download/).

## Windows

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
   [updates](updates.md).

To uninstall, use **Settings → Apps**. The installer asks you to close any
running KetupaView windows first.

**Portable ZIP**

1. Download and extract `KetupaView-<version>-Windows-x64-Portable.zip` to any folder.
2. Run `ketupaview.exe`. Nothing needs to be installed: the Microsoft Visual
   C++ runtime DLLs are included.
3. Optional: turn on *Open with* and Explorer context menus in
   **Preferences → OS Integration**.

**Microsoft Store** — *coming soon.*

## Linux

| Option | Status | Best for |
| --- | --- | --- |
| AppImage (`KetupaView-<version>-Linux-x86_64.AppImage`) | Available | glibc 2.39+; tested on Ubuntu 24.04+, Debian 13, Fedora 44, Rocky Linux 10, openSUSE Leap 16.0 and Arch Linux |
| AppImage, Legacy (`KetupaView-<version>-Linux-x86_64-Legacy.AppImage`) | Available | glibc 2.27+; tested on Ubuntu 18.04+, Debian 10+, Fedora 28+, Rocky Linux 8+ and openSUSE Leap 15.3+ |
| Flatpak (`KetupaView-<version>-Linux-x86_64.flatpak`) | Available | Sandboxed; uses KDE's stable 6.11 runtime from Flathub |
| Build from source | Available | Distro packagers and developers |
| Snap | Planned, not available yet | See the [roadmap](../developer/roadmap.md#distribution-channels) |

**AppImage**

```sh
chmod +x KetupaView-<version>-Linux-x86_64.AppImage
./KetupaView-<version>-Linux-x86_64.AppImage
```

Not sure which AppImage to take? Run `ldd --version`: 2.39 or higher means the
AppImage, anything lower means the Legacy AppImage. The Legacy build also runs
on current distributions.

The AppImage updates itself in place when you allow it (it needs write access
to its file and folder); see [updates](updates.md).

The AppImage needs FUSE. If FUSE is unavailable, run it with
`APPIMAGE_EXTRACT_AND_RUN=1`. It includes Wayland and X11 (XCB) support. To add
a menu entry, *Open with* entries, or Dolphin/Nemo/Nautilus/Caja context actions, turn
them on in **Preferences → OS Integration**. They are added for your user only
and can be removed from the same page.

**Flatpak**

The Flatpak runs on KDE's stable `org.kde.Platform//6.11` runtime from Flathub
and needs Flatpak 1.16 or newer. Download
`KetupaView-<version>-Linux-x86_64.flatpak` and install it with one command in
the folder that contains it. The bundle names Flathub as its runtime source,
so Flatpak adds Flathub and the runtime, including the H.264/HEVC codec
extension, by itself (answer *yes* when it asks):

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

KetupaView tells you when a newer version exists and shows the commands that
install it; see [updates](updates.md#flatpak).
After opening a file from the file manager, next/previous navigation needs
xdg-desktop-portal 1.19 or newer on the host. With an older portal,
**Open file** uses Qt's built-in dialog so that navigation still works; see
[OS integration](os-integration.md#flatpak).

**From source**: see the [build guide](../developer/building.md).
`cmake --install` installs the executable, a desktop entry and icons for
distribution packages. See the
[native package notes](../../packaging/linux/native/README.md).

## macOS

macOS is not supported yet; a `.dmg` is planned.
