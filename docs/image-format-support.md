# Image format support

KetupaView requires Qt 6.12 or newer. Its full-feature image-format build pins
KImageFormats, KArchive, and Extra CMake Modules to 6.31.0; Qt's Image Formats
module supplies TIFF. See the development and packaging guides for exact
platform dependencies.

KetupaView builds a runtime extension list in
`src/image/image_decoder.cpp::supportedImageExtensions()`. It combines formats
reported by Qt's installed image readers with application aliases. The same list
drives file filters, folder discovery, and archive listings; successful decoding
depends on the plugins and libraries included in the selected build.

## Included decoder paths

- Qt image readers handle the built-in formats. The supported Qt Image Formats
  module supplies TIFF support.
- KDE KImageFormats 6.31 is built and staged as Qt image plugins; KArchive 6.31
  supplies the KRA/ORA plugin dependency. The supported
  extensions include TGA, ANI, camera RAW, FF, XCF, IFF/ILBM/LBM, KRA/ORA, PXR,
  TIM, PFM/PHM, PSD-family formats, HDR, SCT, and Sun Raster.
- HEIC, HEIF and HIF use KDE's HEIF Qt image plugin, libheif (container),
  and libde265 (HEVC decoder). This is **read-only** support; the presence of
  the plugin alone is not enough if no HEVC decoder can run.
- LibRaw provides camera-RAW decoding, and OpenJPEG provides JPEG 2000 (`.jp2`).
  RAW support can vary by camera model and file.
- WebP files and archive entries use the libwebp decoder. GIF, ANI, and animated
  WebP playback are supported.

## Archive containers

ZIP/CBZ listing and indexed reads use libzip, with the existing narrow
libarchive compatibility fallback. 7z, RAR3/RAR5, and CBR use libarchive.
CBR is a RAR-based container; no image codec is selected by the outer extension.
The RAR/CBR compatibility notes document the tested packaged library versions
and known solid/encryption/multipart limits.

The application recognizes `.jpe` and `.jps` as JPEG aliases, `.pnm` as PPM,
`.picon` as XPM, and `.dcs` through the RAW reader. JPS is displayed as a flat
image, not stereoscopically. PICON aliasing does not imply support for every
variant.

HEIC/HEIF/HIF files can be viewed, including inside supported archives.
Other HEIF container codecs are not guaranteed to be supported. KetupaView does
not play video. GIF and WebP decoding and
animation use the existing decoder pipeline for archive members, including
RAR/CBR; archive support does not add image codecs.

## Limits and verification

Archive images have a configurable uncompressed-size limit of 256 MiB per image
by default; **Unlimited** removes that application-level entry limit, not other
decoder or memory limits. Qt's decoded-image allocation ceiling is separately
set to 512 MiB at startup.

`ketupaview_image_format_tests` checks extension discovery and required plugin
keys, and decodes an actual HEVC-compressed HEIC fixture through both filesystem and
memory readers, alongside generated fixtures for aliases and animations.
Availability still depends on the Qt/KImageFormats plugins and dependencies
shipped with the build. After configuring a supported preset, build and run this
focused test, for example:

```powershell
cmake --build --preset windows-debug --target ketupaview_image_format_tests
ctest --preset windows-debug -R ketupaview_image_format_tests
```

```sh
cmake --build --preset linux-debug --target ketupaview_image_format_tests
ctest --preset linux-debug -R ketupaview_image_format_tests
```

See [`development.md`](development.md) and
[`../packaging/README.md`](../packaging/README.md) for build and packaging
requirements.
