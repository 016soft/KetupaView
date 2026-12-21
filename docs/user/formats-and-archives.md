# Image formats, archives and videos

For users: which images, archives and videos KetupaView opens, the loading
options for large images, and the known limits. Libraries, code and tests are
in the [developer page](../developer/formats-and-archives.md).

## Image formats

| Source | Formats |
| --- | --- |
| Qt built-in readers | JPEG, PNG, GIF, BMP, PPM/PGM/PBM, XPM/XBM, ICO |
| Qt Image Formats add-on | TIFF, plus ICNS, WBMP and MNG |
| libwebp | Still and animated WebP, from files and archive members |
| KDE KImageFormats | ANI, camera RAW (LibRaw), JPEG 2000 (OpenJPEG), PSD family, XCF, KRA/ORA, IFF/ILBM/LBM, HDR, PFM/PHM, PXR, TIM, SCT, Sun Raster, FF |
| KImageFormats HEIF plugin + libheif + libde265 | HEIC, HEIF, HIF (read-only) |

- **Aliases:** `.jpe` and `.jps` are read as JPEG (JPS is shown flat, not in
  stereo). `.pnm` is read as PPM, `.picon` as XPM, and `.dcs` through the RAW
  reader.
- **Animations:** GIF, ANI and WebP animations play automatically.
- **Camera RAW:** coverage varies by camera and file.
- **Very large images** (for example a 51 MP CR2) can open: up to 512 MiB of
  decoded image is allowed.
- Whether a file actually decodes depends on the plugins shipped with your
  package.

## Loading large images

**Preferences → Image Processing** has these loading options (`[image]` group
of the INI file):

| Option | INI key | Default | Effect |
| --- | --- | --- | --- |
| Decode at window size | `reducedDecoding` (0 off, 1 fast formats, 2 all formats) | All formats | A still image at least about 1.4× larger than the window in both directions is decoded at the size it is shown (enough for fit to window and fit to width). JPEG uses libjpeg's 1/2, 1/4 or 1/8 decoding and WebP libwebp's scaling. Other Qt plugins that support scaled reading do it themselves. With *All formats* the rest are decoded fully and reduced on the worker. Animations are never reduced. |
| Pages to load in advance | `prefetchPagesAhead` (0–32, 0 off) | 4 | Pages decoded ahead in the reading direction, plus one behind. |
| Advance loading threads | `prefetchThreads` (1–8) | 2 | Prefetch decodes running at once. |
| Advance loading memory | `prefetchMemoryPercent` (10–90) | 50 | The share of the decoded-image cache prefetched pages may fill; fewer pages are prefetched when they would not fit. |
| Keep only nearby pages in memory | `keepOnlyNearbyPages` (true/false) | On | Only the current page, the pages to load in advance (at least one) ahead and two behind stay decoded; the rest are released at each page turn. Off, every page you view stays decoded until the decoded-image cache is full: going back far is instant, but memory use grows to the cache budget even for a small folder (a 1200×1200 JPEG of 160 KB takes 5.5 MiB decoded). |
| Free memory while minimized | `releaseMemoryWhenMinimized` (true/false) | On | Minimizing the window releases the decoded and scaled image caches except the page on screen and returns the freed heap to the system; restoring loads the nearby pages again. Wayland does not tell applications that a window was minimized, so there it has no effect. |
| Skip pages while turning quickly | `pageTurnSettleMs` (0–1000, 0 off) | 150 | While page steps come less than 250 ms apart (a spinning wheel, a held key), the pages in between are not loaded: the counter moves at once, and only the page you stop on is loaded once the steps pause this long. Pages already decoded still show at once; a page still being prefetched waits like the others (its read is stopped, not taken over). Entering fast page turning stops the load of the page left behind and the prefetches. |
| Overall cache budget | `overallCacheBudgetMiB` (0–65536, 0 off) | 352 MiB, less on small machines | Decoded images, scaled images and folder/archive listings share it 8:2:1. With less than 5.5 GiB of RAM the default is 1/16 of the RAM (at least 32 MiB). With advanced controls, `decodedImageCacheMiB`, `scaledImageCacheMiB` and `collectionListingCacheMiB` set each cache instead; their defaults are the same split. |

**Budget larger than the RAM.** At startup, a stored overall budget, or a sum
of the three individual budgets, larger than the installed RAM is not used:
that machine's default applies instead. The stored value stays in the INI file
(a settings file shared with a larger PC keeps working there) until you change
the budget in Preferences.

**What decoding at window size means for you:**

- A reduced page uses about 1/16 of the memory at a quarter of the size, so
  the cache and the prefetch window hold many more pages.
- How much faster it decodes depends on the image. JPEG still has to decode
  all of its compressed data, so decoding at 1/4 size takes about 50–80% of
  the full decode time.
- Zoom, *actual size* and the size shown in the status bar refer to the full
  image.
- Zooming in past the reduced pixels, a larger window or **Copy image to
  clipboard** loads a sharper decode (the full image when it is needed) in the
  background. Until then the reduced image is shown enlarged.

## Archives

| Format | Passwords |
| --- | --- |
| ZIP, CBZ | Yes: traditional ZipCrypto and AES |
| 7z | No |
| RAR3, RAR5, CBR | No |

CBR is a RAR archive with a comic-book extension, and CBZ is a ZIP.

**What reaches the disk.** Image pages are read into memory on demand; the
archive is not unpacked first. Only two things are written:

- video members over 256 MiB are extracted to a temporary file while they
  play (see [videos](#videos-optional));
- the [thumbnail overview](thumbnail-overview.md) saves small thumbnails of
  the pages in its disk cache (on by default; it can be cleared on close or
  by hand).

**Safety.** Archives are treated as untrusted input:

- Only safe relative paths to regular files are listed.
- The number of entries is capped.
- Each image member has an uncompressed-size limit of 256 MiB by default,
  adjustable in **Preferences → Image Processing**. *Unlimited* removes only
  this per-entry limit, not the 2 GiB absolute cap or the decoder limits.
- An archive that changes while you are reading it is rejected instead of
  showing stale pages.
- No external decompressor program is ever started.

### Password-protected ZIP/CBZ

Encrypted pages stay visible in the page list. When one needs a password,
KetupaView first tries passwords already confirmed in this session (if you
allowed reuse). If none works, it asks with a dialog that offers:

- **Show password** (off by default)
- **Remember password until the application closes** (on by default)
- **Try this password for following archives** (on by default; requires *Remember*)

- A password counts as valid only after the page has been read completely
  and its integrity check passes. Wrong passwords are never remembered.
- Passwords exist only in memory. They are never written to settings, logs,
  files or OS credential stores, and they disappear when KetupaView exits.
- Not supported: encrypted ZIP central directories, unusual encryption or
  compression combinations.
- Passwords for 7z, RAR and CBR are not supported; see the
  [roadmap](../developer/roadmap.md#archive-passwords-for-7z-and-rar).

### RAR and CBR limits

- Supported: unencrypted, single-volume RAR3 and RAR5 archives.
- Not supported: multipart volumes, encrypted entries, and creating or
  editing RAR files. A RAR5 archive with encryption or split-volume markers is
  rejected.
- A late page in a large **solid** archive can be slow to reach: KetupaView
  reads forward through the archive to get there. The caches and prefetch
  soften repeat visits.
- Compression methods other than *stored* depend on what your package's
  libarchive supports.

## Videos (optional)

KetupaView is an image viewer. Video playback exists so that a clip inside a
folder or archive of images can be watched without switching apps; it is not
meant to replace a video player. It is on by default and can be turned off in
**Preferences → Video**.

| Topic | What to expect |
| --- | --- |
| Extensions | `mkv mp4 m4v webm mov avi wmv flv mpg mpeg ts m2ts mts ogv 3gp`. Codec support depends on the FFmpeg build Qt Multimedia uses. While playback is off, these files are not listed. |
| View | Zoom, fit to window/width, actual size, rotate, flip and panning work exactly as for images. Rotation metadata (for example a portrait phone video) is applied. The status bar shows the video size; zoom level is not shown. Videos loop like animated images. |
| Controls | A video row with play/pause, a seek bar with elapsed time and length, mute and volume. A left click on the video pauses or resumes when the left button (or the side-click zone) is set to *Pan* or *None*; dragging still pans or moves the window. **Space** pauses or resumes unless a shortcut uses it. |
| Archives | A video member up to 256 MiB (or the per-entry limit, if lower) plays from memory. A larger one, within the per-entry limit and the 2 GiB cap, is extracted to a temporary file (after a free-space check) while *Extracting video…* shows; moving to another page cancels it. The file is removed when the video stops or another page is shown. |
| Memory | Decoding high-resolution video takes much more memory than images. **Preferences → Video → Memory use** can close the player once no video has been shown for a chosen delay (off by default). |
| Not provided | Playlists, subtitle or audio-track menus, chapters, playback speed, frame stepping, screenshots, and OS file associations for video types. Use a full video player for those. |

**Platform notes:**

- **Linux, missing OpenGL libraries:** video needs the system's OpenGL
  libraries (`libOpenGL.so.0`, `libGLX.so.0`, `libEGL.so.1`). Without them
  KetupaView still shows images; a video explains which library is missing
  and, on Debian/Ubuntu, the package to install (for example
  `sudo apt install libopengl0` on Ubuntu 18.04).
- **Flatpak:** H.264 and HEVC come from the runtime's `codecs-extra`
  extension; see [OS integration](os-integration.md#flatpak).
- **Windows, AV1:** the FFmpeg that Qt ships for Windows has no software AV1
  decoder, so AV1 plays only with an AV1-capable GPU and driver. A video that
  yields no frame for 5 seconds is reported as not decodable on this system
  instead of staying blank.
- **Hardware decoding** is chosen automatically. To override it, set
  `QT_FFMPEG_DECODING_HW_DEVICE_TYPES` (for example to `,` to turn it off);
  this is Qt's private, unstable configuration.

When a video or a folder misbehaves, the [log and performance
report](diagnostics.md) help find out why.
