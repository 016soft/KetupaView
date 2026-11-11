KetupaView x86_64 AppImage test build
====================================

The GitHub Release workflow targets Ubuntu 24.04 x86_64 with GCC 13.3 and Qt
6.12.0; the local packaging baseline has also been tested on WSL Ubuntu 24.04.
The package uses KImageFormats 6.31.0, libarchive 3.7.2, and libzip 1.11.4. ZIP/CBZ
listing and indexed member reads use statically linked libzip; 7z, RAR and CBR
listing and reads use libarchive.
ZIP methods unavailable in libzip use the validated libarchive compatibility
fallback. RAR3/RAR5 and CBR use the bundled libarchive runtime; see
`docs/formats-and-archives.md` for test coverage and compatibility limitations.
The distribution baseline is Ubuntu 24.04 or newer; no compatibility claim is
made for older distributions.
Video playback (MP4, MKV, WebM and similar) uses Qt Multimedia with its FFmpeg
backend. Whether this AppImage includes it is stated in
usr/share/doc/ketupaview/VIDEO-RUNTIME.txt; without it, video files are not
listed. WebP image decoding uses libwebp and is unrelated to WebM video.

Image support includes the Qt/KImageFormats plugin set (including ANI, TGA,
TIFF, JP2, RAW, PSD, XCF, KRA/ORA, HDR, PFM/PHM, IFF, Pixar, TIM, Scitex CT,
and Sun Raster), plus JPEG/PNM/PICON aliases. HEIC/HEIF is intentionally not
enabled. JPS is displayed as a flat JPEG; stereoscopic interpretation is not
included.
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

Make the file executable if needed, then run KetupaView-x86_64.AppImage. The
AppImage bundles KetupaView, Qt libraries/plugins, libarchive, font/text
rendering libraries, and the redistributable runtime dependencies selected by
linuxdeploy. It does not bundle glibc or the host X11/OpenGL graphics stack.
The AppImage packages both native Wayland and Qt XCB platform plugins. Qt
selects the appropriate display backend for the user's desktop session when
QT_QPA_PLATFORM is unset; X11/XWayland remains supported. To force a backend
for diagnostics, use QT_QPA_PLATFORM=wayland or QT_QPA_PLATFORM=xcb.
Normal mounting requires FUSE and /dev/fuse (tested on WSL Ubuntu 24.04). On systems without FUSE, use the
supported APPIMAGE_EXTRACT_AND_RUN=1 mode or extract the AppImage to a directory.
The launcher defaults to Qt's XDG desktop portal platform theme for file and
folder choosers. When a FileChooser portal is available, Qt delegates to the
desktop chooser; when the portal isn't advertised, Qt falls back to its base
platform dialog (the Qt widget dialog on the generic platform theme). An explicit
QT_QPA_PLATFORMTHEME environment setting is respected. If a portal is present
but broken, its backend may reject the request; test on the target desktop.

The base desktop entry lists supported image MIME types and CBZ/CBR as Open With
candidates without changing the user's default; ZIP, 7z, RAR, and directories
are not ordinary associations. For KDE Plasma's task manager the native entry
and the AppImage's opt-in per-user Open With entry use
`StartupWMClass=KetupaView` to match the Qt/XCB window class; native Wayland
uses the desktop application's identity instead. After replacing a
previously registered AppImage, toggle Open With integration off and on under
Preferences > OS Integration to refresh both the entry and icon sizes, then
restart KetupaView. Open With and Dolphin context-menu icons use the existing
pre-rendered 16/22/24/32/48/64/96/128/256/512/1024 pixel PNGs, rather than
placing one full-resolution PNG only under 512x512. Unchanged legacy icon
copies can be upgraded; edited icons are preserved. Native Linux package rules install the generated desktop
entry and hicolor icons under the package prefix. The user-level optional
Dolphin/Nautilus actions are available in Preferences for unconfined native and
AppImage builds; they live under XDG_DATA_HOME, with Nautilus using its Scripts
submenu. Native Dolphin/Nautilus smoke testing has not been performed here.
Flatpak and Snap context-menu integration is capability-gated and not enabled.

Test checklist
--------------
1. Launch the AppImage.
2. Open JPEG aliases, PNM, PICON, TGA, TIFF, JP2, ANI, and WebP files.
3. Open representative KImageFormats files (RAW, PSD, XCF, KRA/ORA, HDR, PFM, IFF, and TIM).
4. Open ZIP, CBZ, 7z, RAR3, RAR5 and CBR archives; verify the bundled RAR5 solid
   fixture and GIF/WebP behavior. See the compatibility notes in the docs.
5. Use Left/Right to navigate archive pages in each format.
6. Drag an image, folder, and archive onto both the window and image area.
7. Use Mouse Back/Forward (or Ctrl+Left/Ctrl+Right) to change folder/archive.
8. Open File > Preferences and change keyboard/mouse settings.
9. Restart and confirm settings persist.
10. Test fullscreen, zoom, pan, and page navigation.
11. Toggle View > Show EXIF information (or press I), verify it persists after
    restarting, and try both top-left and top-right overlay positions.
12. On a portal-enabled Wayland desktop, confirm Open Image/Folder uses the
    desktop chooser; without a portal, confirm the Qt fallback remains usable.

License notices, including the embedded AppImage runtime's MIT, LGPL, and BSD
components, are under usr/share/doc/ketupaview/licenses and its dependency docs.
