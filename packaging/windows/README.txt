KetupaView for Windows x64
==========================

KetupaView is a fast image and comic viewer for single pictures, whole
folders and archives (ZIP, CBZ, 7z, RAR, CBR). It can also play the videos
you come across along the way. Website: https://ketupaview.com

Requirements: Windows 10 or Windows 11, 64-bit.

Running KetupaView
------------------

Portable ZIP: extract the whole folder anywhere, for example to a USB drive,
and run ketupaview.exe. Nothing needs to be installed: the Microsoft Visual
C++ runtime DLLs are included next to the program.

Installer: KetupaView is in the Start Menu after installation. Uninstall it
from Settings > Apps.

The builds are not code-signed yet, so Windows SmartScreen may ask you to
confirm the first launch.

Settings
--------

Settings are stored in %APPDATA%\KetupaView\KetupaView.ini, together with
the application log. File > Preferences > Diagnostics shows the exact
location.

Opening files from Explorer
---------------------------

KetupaView never changes your default apps. The installer can add it to
"Open with" for images, CBZ and CBR. The portable version adds "Open with"
entries and Explorer context-menu actions only when you turn them on in
File > Preferences > OS Integration, and removes them from the same page.
On Windows 11 the context-menu actions are under "Show more options".

Licence
-------

KetupaView is free software under the GNU General Public License version 3
only (LICENSE.txt). It comes with no warranty. The bundled third-party
components, their licences and where to get their source code are listed in
THIRD-PARTY-NOTICES.txt. BUILD-INFO.txt identifies the exact source code
revision of this build.

Source code, bug reports and documentation:
https://github.com/016soft/KetupaView
