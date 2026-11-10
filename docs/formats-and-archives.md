# Image formats and archives

This page covers which images and archives KetupaView reads, which libraries
it uses, and the known limits.

## Image formats

`supportedImageExtensions()` in `src/image/image_decoder.cpp` builds the list
of supported extensions at runtime. It combines the formats reported by the
installed Qt image plugins with a few application aliases. File dialogs, folder
discovery and archive listings all use this one list. Whether a file actually
decodes depends on the plugins shipped with the build.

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

## Archives

| Format | Backend | Passwords |
| --- | --- | --- |
| ZIP, CBZ | libzip with indexed member reads, plus a narrow libarchive fallback | Yes: traditional ZipCrypto and AES |
| 7z | libarchive | No |
| RAR3, RAR5, CBR | libarchive, plus a metadata-only RAR5 policy pre-check | No |

CBR is a RAR archive with a comic-book extension, and CBZ is a ZIP. The outer
extension never picks the image codec.

Archive members are read into memory on demand and are never extracted to disk.
Archives are treated as untrusted input:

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

- **Player**: an embedded libmpv instance renders into the image area (OpenGL
  render API in a `QOpenGLWidget`). libmpv is opened only when the first video
  is played, never at startup or while playback is turned off; if it cannot be
  loaded, videos report that playback is unavailable and images are
  unaffected. Builds made without libmpv
  (`KETUPAVIEW_ENABLE_MPV=OFF`, or libmpv not found) treat video files as
  unsupported, and the Video page says so.
- **Extensions**: `mkv mp4 m4v webm mov avi wmv flv mpg mpeg ts m2ts mts ogv
  3gp` (`src/video/video_formats.cpp`). Codec support is whatever the linked
  libmpv/FFmpeg build provides. While playback is off, these files are not
  listed.
- **Archives**: a video member is read into memory (subject to the same
  per-entry size limit as images, 256 MiB by default) and streamed to mpv from
  there. Nothing is extracted to disk.
- **Controls**: the media controls gain a video row with play/pause, a seek bar
  with elapsed time and length, mute and volume. The status bar shows the video
  size; zoom level is not shown. Zoom, fit to window/width, actual size,
  rotate and flip are translated to mpv video properties. Videos are not cached
  or prefetched.
- **Memory**: decoding high-resolution video takes much more memory than
  images, mostly because each decoder thread keeps its own frames (a 4K clip
  measured about 670 MB with mpv's automatic threads on 16 cores and about
  380 MB with 4). **Preferences → Video → Memory use** can set the number of
  decoder threads (Automatic, the default, leaves it to mpv and `mpv.conf`;
  a number overrides `vd-lavc-threads`) and can close the player once no video
  has been shown for a chosen delay (off by default). Moving between videos,
  or back to one within the delay, keeps the player open.
- **Not provided**: playlists, subtitle or audio-track menus, chapters,
  playback speed, screenshots, and OS file associations for video types. Use
  mpv's own key bindings or a full player for those.

### mpv configuration

By default mpv loads its configuration from an `mpv` folder next to the
KetupaView settings file. KetupaView creates it with a barebones `mpv.conf`
(loop the file, keep the last frame) and `input.conf`, and never overwrites
existing files there. You can edit those files, or choose any other folder in
**Preferences → Video** (for example mpv's standard folder via *Use mpv's own
folder*). A folder you choose is used as is; `mpv.conf`, `input.conf`,
`scripts` and `script-opts` are loaded from it.

KetupaView always applies a few settings on top of the configuration:

- mpv renders into KetupaView's window (`vo=libmpv`, `idle=yes`), and its
  background follows KetupaView's canvas colour.
- `input.conf` is copied and filtered at start: bindings for keys that
  KetupaView shortcuts use are commented out, so its shortcuts keep working.
  Mouse inputs bound to KetupaView actions are not passed to mpv either. Keys
  KetupaView does not use go to mpv.
- Changing the folder or the shortcuts restarts the current video with the new
  configuration.

If your configuration enables mpv's on-screen controller (`osc=yes`), turn on
*Hide KetupaView's media controls while a video plays* so the two do not
overlap.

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
```

Invalid values fall back to these defaults. Changes in Preferences apply
immediately. Every line has a millisecond timestamp, level, process and
thread id and category, and is flushed at once, so the last line before a
hang shows the last step that completed. For video the log records which
libmpv files were tried and why each failed (for example a missing
dependency or `GLIBCXX` version), the mpv and FFmpeg versions, the OpenGL
renderer, each player step (create, initialize, render context, load, first
video frame, end of file with its reason, shutdown with its duration), mpv's
own `info`-level messages (`v` at the Debug level, rate-limited), and every
video error shown to the user. File names and paths of viewed files are not
logged, except in mpv's own messages at the Debug level.

Video needs OpenGL 2.1 (or OpenGL ES 2.0). KetupaView checks this before
adding the player to its window; without a usable driver (for example a
virtual machine without 3D acceleration and without Qt's `opengl32sw.dll`
software renderer) videos report the reason and images keep working.

## Tests

| Test | Covers |
| --- | --- |
| `ketupaview_image_format_tests` | Required plugin keys, extension discovery, aliases, ANI playback, real HEVC decoding of a HEIC sample |
| `ketupaview_archive_tests` | ZIP/CBZ/7z listing and reads, natural/Unicode ordering, limits, encrypted ZIP passwords (wrong/right/reuse/opt-out, AES-256 where available) |
| `ketupaview_video_input_tests` | Qt key → mpv key names, reserved-key collection, `input.conf` filtering |
| `ketupaview_video_transport_tests` | Video row of the media controls: visibility, time formatting, seek/volume callbacks |
| `ketupaview_video_library_tests` | libmpv is not loaded at startup, with playback merely enabled, or when playing while playback is off; on-demand loading resolves a compatible API |
| `ketupaview_video_playback_check` | Real libmpv playback of `tests/fixtures/video_clip.mp4` from a file and from a ZIP member in memory: view commands, pause/seek/volume/mute, filtered `input.conf`, background colour, the logged player lifecycle and a damaged file's logged error. Exits with code 77 (skipped) without a GL display |
| `ketupaview_video_diagnostics_tests` | mpv messages in the log (rate limit, no file path), logged libmpv errors, no player widget and an explained, logged error without OpenGL |
| `ketupaview_logging_tests` | `KetupaView.log` format, levels, rotation and retention, restarts, concurrent writers, disabled and unwritable logs, recursion, JPEG cancellation filter |
| `ketupaview_logging_integration_tests` | The built `ketupaview` executable: log beside the INI, appending across runs, `[logging]` disabled/rotation/malformed values, unwritable log, logged video failure |
| `ketupaview_rar_archive_tests` | RAR3/RAR5/CBR routing, encrypted and malformed input, header-count cap, solid scanning, GIF/WebP members, navigation, drag and drop |

Fixture provenance is recorded in `tests/fixtures/README.md`. Run one test,
for example:

```sh
ctest --test-dir <build-dir> -R '^ketupaview_rar_archive_tests$' --output-on-failure
```

## Possible future work

Password support for 7z, RAR and CBR would need a different backend, such as
bit7z with the full 7-Zip engine. See the [roadmap](roadmap.md#archive-passwords-for-7z-and-rar).
