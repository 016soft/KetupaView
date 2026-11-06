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

GIF, ANI and WebP animations play automatically. KetupaView does not play
video, including MKV and WebM.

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

## Tests

| Test | Covers |
| --- | --- |
| `ketupaview_image_format_tests` | Required plugin keys, extension discovery, aliases, ANI playback, real HEVC decoding of a HEIC sample |
| `ketupaview_archive_tests` | ZIP/CBZ/7z listing and reads, natural/Unicode ordering, limits, encrypted ZIP passwords (wrong/right/reuse/opt-out, AES-256 where available) |
| `ketupaview_rar_archive_tests` | RAR3/RAR5/CBR routing, encrypted and malformed input, header-count cap, solid scanning, GIF/WebP members, navigation, drag and drop |

Fixture provenance is recorded in `tests/fixtures/README.md`. Run one test,
for example:

```sh
ctest --test-dir <build-dir> -R '^ketupaview_rar_archive_tests$' --output-on-failure
```

## Possible future work

Password support for 7z, RAR and CBR would need a different backend, such as
bit7z with the full 7-Zip engine. See the [roadmap](roadmap.md#archive-passwords-for-7z-and-rar).
