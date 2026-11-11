KetupaView x64 Release test package
==================================

This is an unsigned, local test build for Windows 10/11 x64. Extract the
distribution directory and run ketupaview.exe. Qt 6.12 runtime DLLs, Qt platform
and image-format plugins, KImageFormats 6.31 plugins, libarchive 3.8.9,
libzip 1.11.4, libwebp 1.6.0, LibRaw 0.22.2, OpenJPEG 2.5.4,
libheif 1.23.5, libde265 1.1.3 (HEIC decoding only), and their vcpkg
runtime dependencies are included. ZIP/CBZ listing and indexed member reads use
libzip; 7z, RAR and CBR listing and reads use libarchive. ZIP compression methods
unavailable in libzip use the validated libarchive compatibility fallback.
Image support includes the Qt/KImageFormats plugin set (including ANI, TGA,
TIFF, JP2, RAW, PSD, XCF, KRA/ORA, HDR, PFM/PHM, IFF, Pixar, TIM, Scitex CT,
and Sun Raster), plus HEIC/HEIF/HIF (HEVC decode) and JPEG/PNM/PICON aliases. Still and animated WebP files and archive entries are supported.
JPS is displayed as a flat JPEG; stereoscopic interpretation is not included.
Representative DNG and 51 MP CR2 samples opened with LibRaw. KetupaView sets a
finite 512 MiB Qt image-allocation limit for high-resolution images; camera-RAW
coverage can vary by camera/model and file. See the image-format audit for
sample-tested coverage.
The uncompressed size limit for each archive image is configurable in Image
Processing preferences (256 MiB by default; Unlimited is available). Unsupported
or oversized entries show a centered warning; the previous image is cleared and
navigation can continue to later entries.
The right-click Zoom submenu includes Reset zoom, which returns to the initial
fit-to-window scale. Zoom in/out actions keep the context menu open for repeated
clicks; other menu items close it normally. The default zoom keys are + and -
(including Shift+3/keypad plus for zoom in).
RAR3/RAR5 and CBR image browsing uses the bundled libarchive 3.8.9. Ordinary
unencrypted single-volume archives are covered by image-bearing fixtures; see
`docs/formats-and-archives.md` for solid-archive and format limitations.
Video files such as MP4, MKV (.mkv) and WebM (.webm) play in the image view
through Qt Multimedia and the FFmpeg libraries shipped with Qt (see
BUILD-INFO.txt). WebP support is for images only.

The View menu's checked "Keep menu bar visible" option keeps the menu bar on
screen. Uncheck it to auto-hide the bar after the pointer moves away; move the
pointer to the top edge to reveal it again. By default, Preferences also hides
the title bar and its controls along with the menu bar, without reopening the
window. This works in windowed and fullscreen modes. Disable "Hide title bar when
menu bar is hidden" in View preferences to keep the title bar visible.

The status bar also hides with the menu bar by default. A compact image counter
(for example, 1/2) appears inside the image area while the status bar is hidden.
You can disable it or choose a different corner in View preferences.

Default mouse actions are Back/X for previous folder/archive, Forward/Y for next
folder/archive, and wheel up/down for previous/next image. Dragging the image
moves the window instead of panning, and tooltips are disabled by default. These
settings can be changed in File > Preferences.

Use View > Show EXIF information (or press I by default) to show a compact
filename, file-size, modification-date, dimensions, and image-format overlay.
Choose its top-left or top-right position in View preferences; the shortcut is
editable on the Keyboard preferences page. The toggle is saved immediately.

The package contains vc_redist.x64.exe. If Windows reports missing MSVC runtime
DLLs, install that Microsoft Visual C++ 2015-2022 x64 Redistributable, then
restart KetupaView. Do not put Qt or vcpkg directories on PATH for this test.
The release workflow uploads this unsigned portable distribution as
KetupaView-Windows-x64-portable.zip; it is not a signed installer.

When run from a portable location, Preferences can register KetupaView per-user
as an available Open With choice for supported image/CBZ/CBR types and can
independently add legacy Explorer verbs for Images, CBZ and CBR; ZIP, 7z and RAR;
and Folders. These are opt-in; the verbs are visible under Show more options on
Windows 11. They never write the default handler or UserChoice. Explorer
multi-selection uses the `Player` verb model and still requires Windows 10/11 VM
acceptance testing before its first-selection behavior is claimed as verified.
Do not enable registration merely by extracting the ZIP.

The optional Inno Setup source is in `packaging/windows/inno/`. It consumes this
deployed directory and advertises image/CBZ/CBR handlers in the chosen installation
scope. The installer has not yet been compiled or tested; this unsigned package
remains a portable test distribution.

Test checklist
--------------
1. Launch ketupaview.exe.
2. Open JPEG aliases, PNM, PICON, TGA, TIFF, JP2, ANI, and WebP files.
3. Open representative KImageFormats files (HEIC/HEIF/HIF, RAW, PSD, XCF,
   KRA/ORA, HDR, PFM, IFF, and TIM), including an iPhone HEIC sample.
4. Open ZIP, CBZ, 7z, RAR3, RAR5 and CBR archives; verify the bundled RAR5 solid
   fixture and WebP/GIF behavior. See the compatibility notes in the docs.
5. Use Left/Right to navigate archive pages in each format.
6. Drag an image, folder, and archive onto both the window and image area.
7. Use Mouse Back/Forward (or Ctrl+Left/Ctrl+Right) to change folder/archive.
8. Open File > Preferences and change keyboard/mouse settings.
9. Restart and confirm settings persist.
10. Test fullscreen, zoom, pan, and page navigation.
11. Resize the window from each edge and corner; use File > Exit to close it.

KetupaView is licensed under the GPL-3.0-only (LICENSE.txt). Every bundled
third-party component, its licence and where to get its source are listed in
THIRD-PARTY-NOTICES.txt. This is an unsigned test artifact,
not a signed installer.
