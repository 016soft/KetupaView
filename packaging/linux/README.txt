KetupaView for Linux x86_64 (AppImage)
======================================

KetupaView is a fast image and comic viewer for single pictures, whole
folders and archives (ZIP, CBZ, 7z, RAR, CBR). It can also play the videos
you come across along the way. Website: https://ketupaview.com

There are two AppImages:

- KetupaView-<version>-Linux-x86_64.AppImage needs glibc 2.39 or newer
  (Ubuntu 24.04, Debian 13, Fedora 44 and newer).
- KetupaView-<version>-Linux-x86_64-Legacy.AppImage needs glibc 2.27 or
  newer (Ubuntu 18.04, Debian 10 and newer).

"ldd --version" prints your glibc version.

Running KetupaView
------------------

Make the file executable and run it:

    chmod +x KetupaView-<version>-Linux-x86_64.AppImage
    ./KetupaView-<version>-Linux-x86_64.AppImage

The AppImage needs FUSE. Without it, start it with APPIMAGE_EXTRACT_AND_RUN=1
in front of the command. It supports both Wayland and X11. Videos need the
system's OpenGL libraries; if they are missing, KetupaView still shows images
and tells you which package to install when you open a video.

Updates
-------

KetupaView checks for a new version once a day (or Help > Check for updates)
and asks before it replaces the AppImage file. This needs write access to the
file and its folder.

Desktop integration
-------------------

KetupaView never changes your default apps. A menu entry, "Open with" entries
and Dolphin/Nautilus context-menu actions are added only when you turn them
on in File > Preferences > OS Integration, for your user only, and are
removed from the same page. After moving or replacing the AppImage, turn them
off and on again.

Settings
--------

Settings are stored in ~/.config/KetupaView/KetupaView.ini, together with the
application log. File > Preferences > Diagnostics shows the exact location.

Licence
-------

KetupaView is free software under the GNU General Public License version 3
only (LICENSE). It comes with no warranty. The bundled third-party components
and their licences are in the licenses folder next to this file.

Source code, bug reports and documentation:
https://github.com/016soft/KetupaView
