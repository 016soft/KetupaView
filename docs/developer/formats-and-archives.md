# Formats, archives and video: internals

For developers: how the supported-format list is built, which libraries read
images, archives and videos, the archive safety rules, and the related tests.
What users see is in the [user page](../user/formats-and-archives.md).

## Image formats

- `imageFileExtensions()` in `src/image/image_decoder.cpp` builds the list of
  supported image extensions at runtime. It combines the formats reported by
  the installed Qt image plugins with a few application aliases.
- `pageFormatsFor()` adds the video extensions while video playback is on.
  The resulting `PageFormats` value is what file dialogs, folder discovery
  and archive listings use; cached listings are refreshed when it changes.
- Whether a file actually decodes depends on the plugins shipped with the
  build.
- Qt's decoded-image allocation limit is raised to 512 MiB at startup.

| Source | Formats | Notes |
| --- | --- | --- |
| Qt built-in readers | JPEG, PNG, GIF, BMP, PPM/PGM/PBM, XPM/XBM, ICO | |
| Qt Image Formats add-on | TIFF, plus ICNS, WBMP and MNG | |
| libwebp | Still and animated WebP, from files and archive members | |
| KDE KImageFormats 6.31 | ANI, camera RAW (LibRaw), JPEG 2000 (OpenJPEG), PSD family, XCF, KRA/ORA, IFF/ILBM/LBM, HDR, PFM/PHM, PXR, TIM, SCT, Sun Raster, FF | Pinned, built by CMake; KRA/ORA needs KArchive |
| KImageFormats HEIF plugin + libheif + libde265 | HEIC, HEIF, HIF | Read-only, HEVC decoding only; no encoder is shipped |

### Prefetching

The user-facing loading options are listed in the
[user page](../user/formats-and-archives.md#loading-large-images).

- The prefetcher follows the reading direction from how the current page
  moved and starts on the pages around a page once it is shown.
- Turning to a page that is decoded already, or whose prefetch is running
  (which is taken over), keeps the window's other decodes; pages that leave
  the window are cancelled.
- A page that has to be read while the user waits gets the storage to
  itself: every prefetch stops until it is shown.
- Until a page size is known, only the two neighbours are prefetched.

## Archives

| Format | Backend | Passwords |
| --- | --- | --- |
| ZIP, CBZ | libzip with indexed member reads, plus a narrow libarchive fallback | Yes: traditional ZipCrypto and AES |
| 7z | libarchive | No |
| RAR3, RAR5, CBR | libarchive, plus a metadata-only RAR5 policy pre-check | No |

The outer extension never picks the image codec.

**Untrusted input rules:**

- Member paths are sanitised. Only safe relative paths to regular files are
  listed.
- The number of entries is capped; image members have a per-entry
  uncompressed-size limit (256 MiB by default, user-adjustable) under a 2 GiB
  absolute cap.
- Archive size and modification time are checked around each read, so a file
  that changes during reading is rejected instead of showing stale pages.
- No external decompressor process is ever started.

**ZIP passwords:** a password counts as valid only after the member has been
read completely and libzip's integrity check passes. Members that only the
libarchive fallback can read cannot be decrypted.

**RAR specifics:**

- libarchive 3.7.x does not report RAR5 per-file encryption. A bounded
  header-only pre-check therefore rejects any RAR5 archive that has
  encryption, split-volume markers, malformed metadata or too many headers.
  The pre-check never decompresses data.
- RAR5 reading is streaming. To reach a page, KetupaView reopens the archive
  and scans forward to it, so a late page in a large solid archive can be
  slow. The caches and neighbour prefetch soften repeat visits, but random
  access time is not bounded.

## Video playback

- **Player:** Qt Multimedia (its FFmpeg backend) decodes the video, and the
  decoded frames are drawn by the image canvas itself, like animation frames.
  There is no separate player window.
- **Module loading:** Qt Multimedia is only linked by the video module
  (`ketupaview_video`), which is loaded when the first video is played, never
  at startup or while playback is turned off. The player is created only
  then, and moving between videos, or back to one within the idle delay,
  keeps it open.
- **Build option:** builds made with `KETUPAVIEW_ENABLE_VIDEO=OFF` treat video
  files as unsupported, and the Video page says so; with it on (the default)
  a missing Qt Multimedia module fails the configure. See
  [building](building.md#video-playback-qt-multimedia).
- **Extensions:** defined in `src/video/video_formats.cpp`. Turning playback
  on or off lists the open folder or archive again.
- **Flatpak (Qt 6.11):** Qt 6.11's FFmpeg backend can pick a Vulkan device
  that cannot decode video, and AV1 then fails without falling back to
  software. The Flatpak build therefore leaves Vulkan out of Qt's hardware
  decoder list and keeps VA-API, plus CUDA when the NVIDIA driver and decoder
  library are present. An explicit `QT_FFMPEG_DECODING_HW_DEVICE_TYPES` takes
  precedence. Windows, both AppImages and native builds use Qt's normal device
  policy. The missing-codec hint is in `src/video/flatpak_codec_hint.cpp`.
- **AV1 on Windows:** the FFmpeg that Qt ships for Windows has no software AV1
  decoder (no libdav1d), only D3D11VA/DXVA2/D3D12VA hardware decoding.
- **Archives:** members over 256 MiB are extracted to a temporary file in the
  system's temporary folder (after a free-space check).
- **Caching:** videos are not cached or prefetched.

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
