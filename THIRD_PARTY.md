# Third-party software, resources, and notices

This page summarises the third-party components in KetupaView's packages and
the licence obligations that are still open. The authoritative list for a
given build is the package itself: the Windows packages carry one generated
`THIRD-PARTY-NOTICES.txt` (see [`packaging/third-party/README.md`](packaging/third-party/README.md)),
and the AppImages carry per-component licence files under
`usr/share/doc/ketupaview/licenses` plus, for the main AppImage,
`BUNDLED-DISTRIBUTION-PACKAGES.txt`.

## Application licensing and Qt route

KetupaView's own code is `GPL-3.0-only` (see `LICENSE`). For Qt, the selected
open-source route is **Qt under GPLv3, with The Qt Company GPL Exception 1.0
where that exception accompanies the selected Qt code**. It is not an LGPL
route. Verify the licence expression in the SBOM of every Qt module and
plugin a release ships. Qt remains separately copyrighted; this choice does
not relicense Qt as KetupaView code.

A release must include Qt's copyright and licence material, the GPLv3 and Qt
exception texts, and the matching Qt source plus build information. **The
matching Qt source is not provided for any package yet, so public binary
releases remain blocked.** A link to Qt's upstream source does not replace
the matching source distribution.

Official references:

- [Qt open-source licensing FAQ](https://www.qt.io/faq/qt-open-source-licensing)
- [Qt GPL/LGPL obligations](https://www.qt.io/development/open-source-lgpl-obligations)
- [Licenses used in Qt](https://doc.qt.io/qt-6/licenses-used-in-qt.html)

## Components by package

| Package | Qt and video | Bundled image and archive libraries |
| --- | --- | --- |
| Windows installer and portable ZIP | Qt 6.12.0 MSVC (Core, Gui, Widgets, Network, Svg, Multimedia; Qt Image Formats TIFF/ICNS/WBMP; the Schannel TLS plugin), Qt's LGPL FFmpeg DLLs | vcpkg: libarchive 3.8.9, libzip 1.11.4, libwebp 1.6.0, LibRaw 0.22.2, OpenJPEG 2.5.4, libheif 1.23.5, libde265 1.1.3, LittleCMS, zlib, bzip2, liblzma, LZ4, Zstandard; KDE KImageFormats and KArchive 6.31.0; the app-local Microsoft Visual C++ runtime |
| Main AppImage (Ubuntu 24.04) | Official Qt 6.12 SDK with its LGPL FFmpeg 9.0.1 | Ubuntu 24.04 packages (libarchive, libzip, libwebp, LibRaw, OpenJPEG, libheif with its libde265 plugin, and their dependencies), listed with versions in `BUNDLED-DISTRIBUTION-PACKAGES.txt`; KImageFormats and KArchive 6.31.0 |
| Legacy AppImage (Ubuntu 18.04) | conda-forge Qt 6.12 and `qt6-multimedia` 6.12.0 with an LGPL `ffmpeg` 9.0.2 | conda-forge libarchive 3.8.9 and OpenJPEG; vcpkg LibRaw, libwebp, libzip, libheif and libde265; KImageFormats and KArchive 6.31.0 |
| Flatpak | Qt 6.11, FFmpeg and the `codecs-extra` extension come from KDE's `org.kde.Platform//6.11` runtime and are not part of the bundle | OpenJPEG 2.5.4, LibRaw 0.22.0, libzip 1.11.4, libde265 1.0.16, libheif 1.21.2 and KImageFormats 6.31.0, built from source by the manifest in KetupaView-CI |

Both AppImages also embed the AppImage type-2 runtime (MIT, with musl,
libfuse LGPL-2.1, squashfuse BSD-2-Clause, zlib and zstd notices; see
`packaging/licenses`).

### Notes per component

- **Qt Multimedia and FFmpeg:** Qt documents that the FFmpeg it ships is an
  LGPL build without GPL or LGPLv3-only parts. Distribution FFmpeg builds (for
  example Arch's) can be GPL and must not be redistributed with KetupaView.
- **libheif and libde265:** LGPL-3.0-only with further notices. No HEVC
  encoder is bundled. **HEVC patent and distribution obligations still need a
  review** for the target territories; GPL compatibility is not a patent
  licence.
- **KImageFormats, KArchive and ECM:** LGPL-2.0-or-later with file-specific
  notices; the packages stage the upstream `LICENSES/` trees. ECM is
  build-time only. KArchive is built without OpenSSL.
- **LibRaw:** LGPL-2.1-only or CDDL-1.0; **OpenJPEG**, **libwebp**,
  **libarchive**, **libzip** and the compression libraries carry BSD-family
  or similar permissive notices. Keep the complete vcpkg, conda or Debian
  copyright records, not a blanket licence label.
- **Microsoft Visual C++ runtime:** Distributable Code under the Visual
  Studio licence terms (see [Microsoft's redistribution guidance](https://learn.microsoft.com/cpp/windows/redistributing-visual-cpp-files)).
  No source requirement. Whether the build's Visual Studio licence covers
  redistribution is still to be confirmed.
- **Build tools** (CMake, Ninja, Visual Studio, vcpkg, linuxdeploy,
  appimagetool) are not shipped, except the AppImage runtime above. The
  AppImage tools are pinned in `packaging/linux/appimage-tools.lock`.

## Source and notice requirements for releases

The GPLv3 Qt route requires machine-readable corresponding source for the
exact Qt build, including modifications and build information. LGPL
relinking is not the compliance method. Other bundled libraries keep their
own licences; their source and build records go into the corresponding-source
bundle where required, and the AppImage runtime's LGPL-2.1 part needs its own
source. A release is not ready merely because upstream source is linked from
a web page.

[`packaging/source-release/README.md`](packaging/source-release/README.md)
describes the corresponding-source bundle: one clean Git commit plus the
pinned third-party sources, published next to the matching binary release and
kept available as long as the binaries are offered.

## Artwork and fixtures

The KetupaView full-art PNG/ICO artwork and six title-bar SVG assets are tracked
project resources. The supplied icon pack says to confirm artwork rights and
choose/document an appropriate license before redistribution. Those rights have
not been independently confirmed, so public distribution of the owl artwork is
blocked until permission and licensing are resolved. No SPDX license is claimed
for the artwork. No third-party fonts are intentionally bundled.

`tests/fixtures/test_read_format_rar.rar` and its `.uu` source are documented in
`tests/fixtures/README.md` as the legacy libarchive RAR text fixture retrieved
from a NetBSD mirror; retain the attribution and verify that fixture's
fixture-specific notice before redistribution. The image-bearing RAR3/RAR5/CBR
fixtures are synthetic stored archives with original generated PNGs. The solid
RAR5 sample derives from libarchive 3.8.9's BSD-licensed
`test_read_format_rar5_solid.rar.uu` fixture and appends original generated PNGs;
its notice is retained in the fixture documentation. `still.webp` and
`animated.webp` are small fixtures generated with libwebp 1.6.0 as documented
there. The animated GIF fixture is generated by the project's test helper.
Generated ZIP/PNG test fixtures are produced by the project's Python standard-
library script; they are not copied implementation code.
