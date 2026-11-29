# Image formats and archives

This page covers which images and archives KetupaView reads, which libraries
it uses, and the known limits.

## Image formats

`imageFileExtensions()` in `src/image/image_decoder.cpp` builds the list of
supported image extensions at runtime. It combines the formats reported by the
installed Qt image plugins with a few application aliases. `pageFormatsFor()`
adds the video extensions while video playback is on; the resulting
`PageFormats` value is what file dialogs, folder discovery and archive
listings use, and cached listings are refreshed when it changes. Whether a
file actually decodes depends on the plugins shipped with the build.

| Source | Formats |
| --- | --- |
| Qt built-in readers | JPEG, PNG, GIF, BMP, PPM/PGM/PBM, XPM/XBM, ICO |
| Qt Image Formats add-on | TIFF, plus ICNS, WBMP and MNG |
| libwebp | Still and animated WebP, from files and archive members |
| KDE KImageFormats 6.31 (pinned, built by CMake) | ANI, camera RAW (LibRaw), JPEG 2000 (OpenJPEG), PSD family, XCF, KRA/ORA (needs KArchive), IFF/ILBM/LBM, HDR, PFM/PHM, PXR, TIM, SCT, Sun Raster, FF |
| KImageFormats HEIF plugin + libheif + libde265 | HEIC, HEIF, HIF (read-only, HEVC decoding only; no encoder is shipped) |

Aliases: `.jpe` and `.jps` are read as JPEG (JPS is shown flat, not in
stereo). `.pnm` is read as PPM, `.picon` as XPM, and `.dcs` through the RAW
reader.

GIF, ANI and WebP animations play automatically. Video files are a separate,
optional feature; see [Video playback](#video-playback-optional).

Camera RAW coverage varies by camera and file. Qt's decoded-image allocation
limit is raised to 512 MiB at startup, so very large images (for example a
51 MP CR2) can open.

### Loading large images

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

At startup, a stored overall budget, or a sum of the three individual budgets,
larger than the installed RAM is not used: that machine's default applies
instead. The stored value stays in the INI file (a settings file shared with a
larger PC keeps working there) until you change the budget in Preferences.

A reduced page uses about 1/16 of the memory at a quarter of the size, so the
cache and the prefetch window hold many more pages. How much faster it decodes
depends on the image. JPEG still has to decode all of its compressed data, so
decoding at 1/4 size takes about 50–80% of the full decode time. Zoom, *actual
size* and the size shown in the status bar refer to the full image. Zooming in
past the reduced pixels, a larger window or **Copy image to clipboard** loads a
sharper decode (the full image when it is needed) in the background. Until
then the reduced image is shown enlarged.

The prefetcher follows the reading direction from how the current page moved
and starts on the pages around a page once it is shown. Turning to a page that
is decoded already, or whose prefetch is running (which is taken over), keeps
the window's other decodes; pages that leave the window are cancelled. A page
that has to be read while you wait gets the storage to itself: every prefetch
stops until it is shown. Until a page size is known, only the two neighbours
are prefetched.

## Archives

| Format | Backend | Passwords |
| --- | --- | --- |
| ZIP, CBZ | libzip with indexed member reads, plus a narrow libarchive fallback | Yes: traditional ZipCrypto and AES |
| 7z | libarchive | No |
| RAR3, RAR5, CBR | libarchive, plus a metadata-only RAR5 policy pre-check | No |

CBR is a RAR archive with a comic-book extension, and CBZ is a ZIP. The outer
extension never picks the image codec.

Image members are read into memory on demand; the archive is not unpacked
first. Two things do reach the disk: video members over 256 MiB are extracted
to a temporary file while they play (see [Video playback](#video-playback-optional)),
and the [thumbnail overview](thumbnail-overview.md) saves small thumbnails of
the pages in its disk cache (on by default; it can be cleared on close or by
hand). Archives are treated as untrusted
input:

- Member paths are sanitised. Only safe relative paths to regular files are listed.
- The number of entries is capped. Each image member has an uncompressed-size
  limit of 256 MiB by default, adjustable in **Preferences → Image Processing**.
  *Unlimited* removes only this per-entry limit, not the 2 GiB absolute cap or
  the decoder limits.
- Archive size and modification time are checked around each read, so a file
  that changes while you are reading it is rejected instead of showing stale
  pages.
- No external decompressor process is ever started.

### Password-protected ZIP/CBZ

Encrypted image members stay visible in the page list. When one needs a
password, KetupaView first tries passwords already confirmed in this session
(if you allowed reuse). If none works, it asks with a dialog that offers:

- **Show password** (off by default)
- **Remember password until the application closes** (on by default)
- **Try this password for following archives** (on by default; requires *Remember*)

A password counts as valid only after the member has been read completely and
libzip's integrity check passes. Wrong passwords are never remembered.
Passwords exist only in memory. They are never written to settings, logs, files
or OS credential stores, and they disappear when the process exits.

Not supported: encrypted ZIP central directories, unusual encryption or
compression combinations, and members that only the libarchive fallback can read.

### RAR and CBR limits

- Supported: unencrypted, single-volume RAR3 and RAR5 archives. Multipart
  volumes, encrypted entries, and creating or editing RAR files are not
  supported.
- libarchive 3.7.x does not report RAR5 per-file encryption. A bounded
  header-only pre-check therefore rejects any RAR5 archive that has
  encryption, split-volume markers, malformed metadata or too many headers.
  The pre-check never decompresses data.
- RAR5 reading is streaming. To reach a page, KetupaView reopens the archive
  and scans forward to it, so a late page in a large **solid** archive can be
  slow. The caches and neighbour prefetch soften repeat visits, but random
  access time is not bounded.
- Compression methods other than *stored* depend on what the packaged
  libarchive build supports.

## Video playback (optional)

KetupaView is an image viewer. Video playback exists so that a clip inside a
folder or archive of images can be watched without switching apps; it is not
meant to replace a video player. It is on by default and can be turned off in
**Preferences → Video**.

- **Player**: Qt Multimedia (its FFmpeg backend) decodes the video, and the
  decoded frames are drawn by the image canvas itself, like animation frames.
  There is no separate player window. Qt Multimedia is only linked by the
  video module (`ketupaview_video`), which is loaded when the first video is
  played, never at startup or while playback is turned off.
- **Host OpenGL on Linux**: Qt Multimedia needs the system's OpenGL libraries
  (`libOpenGL.so.0`, `libGLX.so.0`, `libEGL.so.1`). Without them KetupaView
  still starts and shows images; a video then explains which library is
  missing and, on Debian/Ubuntu, the package to install (for example
  `sudo apt install libopengl0` on Ubuntu 18.04). Builds
  made with `KETUPAVIEW_ENABLE_VIDEO=OFF` treat video files as unsupported,
  and the Video page says so; with it on (the default) a missing Qt
  Multimedia module fails the configure.
- **Extensions**: `mkv mp4 m4v webm mov avi wmv flv mpg mpeg ts m2ts mts ogv
  3gp` (`src/video/video_formats.cpp`). Codec support is whatever the FFmpeg
  build that Qt Multimedia uses provides. While playback is off, these files
  are not listed; turning it on or off lists the open folder or archive again.
- **Flatpak (Qt 6.11)**: Qt 6.11's FFmpeg backend can pick a Vulkan device
  that cannot decode video, and AV1 then fails without falling back to
  software. The Flatpak build therefore leaves Vulkan out of Qt's hardware
  decoder list and keeps VA-API, plus CUDA when the NVIDIA driver and decoder
  library are present. An explicit `QT_FFMPEG_DECODING_HW_DEVICE_TYPES`
  takes precedence. Windows, both AppImages and native builds use Qt's normal
  device policy. H.264 and HEVC come from the runtime's `codecs-extra`
  extension; see [OS integration](os-integration.md#flatpak-and-snap).
- **AV1 on Windows**: the FFmpeg that Qt ships for Windows has no software AV1
  decoder (no libdav1d), only D3D11VA/DXVA2/D3D12VA hardware decoding, so AV1
  plays only with an AV1-capable GPU and driver. A video stream that yields
  no frame for 5 seconds is reported as not decodable on this system instead
  of staying blank.
- **Archives**: a video member up to 256 MiB (or the per-entry limit, if
  lower) is read into memory and played from there. A larger one, still within
  the per-entry limit and the 2 GiB cap, is extracted to a temporary file in
  the system's temporary folder (after a free-space check) and played from
  that file; the loading indicator says *Extracting video…* meanwhile, and
  moving to another page cancels the extraction. The file is removed when the
  video stops or another page is shown.
- **View**: zoom, fit to window/width, actual size, rotate, flip and panning
  work exactly as for images, because the canvas draws the frames. A file's
  rotation metadata (for example a portrait phone video) is applied. The
  status bar shows the video size; zoom level is not shown. Videos loop like
  animated images and are not cached or prefetched.
- **Controls**: the media controls gain a video row with play/pause, a seek bar
  with elapsed time and length, mute and volume. A left click on the video
  pauses or resumes when the left button (or the side-click zone) is set to
  *Pan* or *None*; dragging still pans or moves the window. **Space** pauses
  or resumes unless a shortcut uses it.
- **Memory**: decoding high-resolution video takes much more memory than
  images. **Preferences → Video → Memory use** can close the player once no
  video has been shown for a chosen delay (off by default). Moving between
  videos, or back to one within the delay, keeps the player open.
- **Hardware decoding**: Qt Multimedia chooses it automatically. To override
  it, set `QT_FFMPEG_DECODING_HW_DEVICE_TYPES` (for example to `,` to turn it
  off); this is Qt's private, unstable configuration.
- **Not provided**: playlists, subtitle or audio-track menus, chapters,
  playback speed, frame stepping, screenshots, and OS file associations for
  video types. Use a full video player for those.

### Diagnosing video problems

KetupaView writes an application log, `KetupaView.log`, next to its settings
file (`KetupaView.ini`; on Linux usually `~/.config/KetupaView/`, on Windows
`%APPDATA%\KetupaView\`). **Preferences → Diagnostics** shows its exact
location, opens its folder, and sets the level and rotation; the same values
are stored in the `[logging]` group of the INI file:

```ini
[logging]
enabled=true
level=info            ; error, warning, info or debug
maxFileSizeMiB=4      ; 1-64; rotate before the file grows beyond this
backupCount=3         ; 0-20 older files: KetupaView.log.1 (newest) ... .3
performanceDiagnostics=false  ; opt-in performance report, see below
```

Invalid values fall back to these defaults. Changes in Preferences apply
immediately. Every line has a millisecond timestamp, level, process and
thread id and category, and is flushed at once, so the last line before a
hang shows the last step that completed. For video the log records the
container and size of each video started (never its name), the codecs,
resolution and frame rate Qt Multimedia reports, the first frame's pixel
format and whether it arrived in GPU memory, frame statistics every few
seconds (frames received, shown and dropped, conversion time), and every
video error shown to the user. Qt's own `qt.multimedia.ffmpeg` messages are
logged as well; `QT_LOGGING_RULES="qt.multimedia.*=true"` and
`QT_FFMPEG_DEBUG=1` add more detail.

### Performance diagnostics

For slow folders, archives or page turns, turn on **Preferences →
Diagnostics → Performance diagnostics** (off by default). While KetupaView
runs it measures in memory how long each command takes, from the key press
or click to the first paint, and every loading step in between (listing,
archive reads, decoding, scaling, painting) per thread. Nothing is written
while it runs. When KetupaView closes, or when the option is turned off, one
JSON report is written to the `diagnostics` folder beside the settings file
(`performance-<date>-<time>.json`); the newest 20 are kept. A session without
any command writes no report, and a crash loses the measurements.

It also records what the session worked with: the type and size of each
archive (grouped as under 100 MiB, up to 1 GiB, up to 4 GiB, larger) and of
each decoded or displayed image (JPEG, PNG, WebP, ...; width, height, file
size; grouped by megapixels), so slow commands can be tied to large inputs.
Folder and archive changes are grouped by format and by whether the
in-process caches were cold or warm.

The report holds only command and stage names, file type categories, counts,
sizes and timings, never file, member or folder names or paths. Open
`tools/performance_report_viewer.html` from the source tree in a browser, or
the [online copy](https://ketupaview.com/tools/performance-report-viewer.html), and
drop reports on it to see, per command, archive, image type and pipeline
step, the count, sum, average, minimum, maximum and percentiles. The format
is described in
[benchmarking.md](benchmarking.md#performance-diagnostics-report).

## Tests

| Test | Covers |
| --- | --- |
| `ketupaview_image_format_tests` | Required plugin keys, extension discovery, aliases, ANI playback, real HEVC decoding of a HEIC sample |
| `ketupaview_archive_tests` | ZIP/CBZ/7z listing and reads, natural/Unicode ordering, limits, encrypted ZIP passwords (wrong/right/reuse/opt-out, AES-256 where available), video members in memory and extracted to a temporary file (removed afterwards; limits still apply; cancellation) |
| `ketupaview_video_transport_tests` | Video row of the media controls: visibility, time formatting, seek/volume callbacks |
| `ketupaview_qt_video_player_tests` | Real Qt Multimedia decoding of every video fixture (H.264, HEVC/AAC, VP9/Opus, AV1/Opus, a rotated MP4) and of a member in memory: frame size, duration, pause, seek, resume, volume/mute, no frames after stop; the canvas keeping zoom/rotation for frames; click-to-pause and Space. `--measure <video> <seconds>` logs frame statistics instead |
| `ketupaview_logging_tests` | `KetupaView.log` format, levels, rotation and retention, restarts, concurrent writers, disabled and unwritable logs, recursion, JPEG cancellation filter |
| `ketupaview_logging_integration_tests` | The built `ketupaview` executable: log beside the INI, appending across runs, `[logging]` disabled/rotation/malformed values, unwritable log, logged video playback without the file name |
| `ketupaview_rar_archive_tests` | RAR3/RAR5/CBR routing, encrypted and malformed input, header-count cap, solid scanning, GIF/WebP members, navigation, drag and drop |

Fixture provenance is recorded in `tests/fixtures/README.md`. Run one test,
for example:

```sh
ctest --test-dir <build-dir> -R '^ketupaview_rar_archive_tests$' --output-on-failure
```

Password support for 7z, RAR and CBR is not available; see the
[roadmap](roadmap.md#archive-passwords-for-7z-and-rar).
