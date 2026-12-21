# Features

For users: everything KetupaView can do, in short lists. Each area links to
its detailed page.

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
  like the rest of Qt (the Flatpak uses its runtime's FFmpeg).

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
- See [themes](themes.md) for every setting.

**Archives**
- ZIP, CBZ, 7z, RAR (RAR3 and RAR5) and CBR.
- Password-protected ZIP/CBZ (traditional ZipCrypto and AES). Passwords stay in
  memory only and are never saved.
- Pages are read straight from the archive into memory, without unpacking it
  first. Thumbnails of the pages are kept in a disk cache (on by default; see
  [thumbnail overview](thumbnail-overview.md)). A per-image size limit
  (256 MiB by default) guards against archive bombs.

**Customisation**
- Dark and Light appearance, with an optional custom canvas background colour.
- Remappable keyboard shortcuts with conflict checking, and configurable mouse
  buttons, wheel and clicks.
- Window border, chrome opacity, overlay positions, auto-hide delays and
  tooltips.
- Image scaling quality (Fast / Smooth / High quality), automatic EXIF
  orientation, and cache sizes.
- Interface languages: English, Magyar, Deutsch, Italiano, 日本語 (see
  [interface language](#interface-language)).
- Opt-in desktop integration: *Open with* and context-menu actions in Windows
  Explorer, Dolphin, Nemo, Nautilus and Caja. KetupaView never changes your
  default apps.

## Interface language

Open **Preferences → General → Language** and choose **System default**, **English**,
**Magyar**, **日本語**, **Deutsch**, or **Italiano**. System default follows the first supported
language in the operating system's UI-language preference list, including regional variants,
and uses English if none match.

The application switches languages after **OK**, without a restart. **Cancel** discards the
selection. **Restore defaults** selects System default in the dialog and applies it only if the
dialog is accepted.

See [formats and archives](formats-and-archives.md) for exact format
coverage, video playback details and limits.
