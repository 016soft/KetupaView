# Third-party software, resources, and notices

This inventory records the configurations and package contents inspected for
KetupaView. The inventories below are snapshots, not a claim that every future
build has the same dependency closure. Release scripts must record the actual
deployed files and copy notices for the exact build.

## Application licensing and Qt route

KetupaView's own code is `GPL-3.0-only` (see `LICENSE`). For the Qt components in
the inspected Windows and Linux builds, the selected open-source licensing
route is **Qt under GPLv3, with The Qt Company GPL Exception 1.0 where that
exception accompanies the selected Qt code**. It is not an LGPL route. Qt's
module SBOM expressions for the inspected Qt 6.8.3 Core, Gui, Widgets,
Concurrent, Network, and SVG components list GPL-3.0-only as an available
choice (along with other choices); this distribution selects that GPLv3
choice. Verify the exact expression in the SBOM and license files for every
Qt module/plugin in each release. Qt remains separately copyrighted software;
this selection does not relicense Qt as KetupaView code.

The release must include Qt copyright/license material, the applicable GPLv3
text and Qt exception text, the Qt SBOMs, and matching Qt source plus required
build information. The Windows Qt prefix inspected here has SBOMs but no
`Licenses` directory or Qt source tree. The existing Linux AppDir has Debian
copyright files but no Qt corresponding-source bundle. **Qt source obligations
are therefore not satisfied for either inspected binary. Both binary release
tracks remain blocked.** An external URL to Qt source is not treated as a
replacement for the matching source distribution.

Official references:

- [Qt open-source licensing FAQ](https://www.qt.io/faq/qt-open-source-licensing)
- [Qt GPL/LGPL obligations](https://www.qt.io/development/open-source-lgpl-obligations)
- [Qt 6.8 licensing](https://doc.qt.io/qt-6.8/licensing.html)
- [Qt 6.8 third-party code and SBOM guidance](https://doc.qt.io/qt-6.8/licenses-used-in-qt.html)

## Components used or observed in the inspected builds

| Component / version | Upstream and purpose | Files observed in distributions | License / source / conditions |
|---|---|---|---|
| Qt Base 6.8.3, MSVC x64 | [Qt Project](https://code.qt.io/cgit/qt/qtbase.git/); Core, Gui, Widgets, Concurrent, Network and platform/image plugins | `Qt6Core.dll`, `Qt6Gui.dll`, `Qt6Widgets.dll`, `Qt6Network.dll`; `platforms/qwindows.dll`, `imageformats/qgif.dll`, `qico.dll`, `qjpeg.dll`, `qsvg.dll`, `iconengines/qsvgicon.dll`, `styles/qmodernwindowsstyle.dll`, `generic/qtuiotouchplugin.dll`, `networkinformation/qnetworklistmanager.dll`, and TLS backends. The executable has no `Qt6Concurrent.dll` in the inspected ZIP. | Qt module SBOM offers GPL-3.0-only among its license choices. This project selects Qt GPLv3 plus the Qt GPL Exception 1.0 where applicable. Include Qt license texts/notices, `qtbase` SBOMs and exact corresponding Qt sources/build information. The installed prefix inspected had SBOM files but lacked `Licenses/` and source; source distribution is unresolved. Third-party material bundled inside Qt is separately licensed and must retain its notices from the SBOM/Qt license package. |
| Qt SVG 6.8.3, MSVC x64 | [Qt SVG](https://code.qt.io/cgit/qt/qtsvg.git/); SVG image/icon plugins | `Qt6Svg.dll`, `imageformats/qsvg.dll`, `iconengines/qsvgicon.dll` | Qt SVG SBOM offers GPL-3.0-only; package `qtsvg` SBOM and source with the exact Qt release. The SBOM identifies the xsvg attribution under HPND; preserve its notice/license from Qt's complete license materials. |
| Qt Base / image-format and QPA plugins 6.4.2, Ubuntu 24.04 x86_64 | Ubuntu Qt 6 packages and Qt Project | Existing AppDir contains Qt Core, Gui, Widgets, DBus, Xcb QPA libraries and image-format plugins `qgif`, `qicns`, `qico`, `qjpeg`, `qmng`, `qtga`, `qtiff`, `qwbmp`, and `qwebp`; platform/input-context/XCB-GL plugins are listed in the AppDir inventory. | Debian copyright records were present for some Qt packages. Selected Qt route is GPLv3, not LGPL. Exact Ubuntu source packages/patches and complete source/build information were not included; blocked. The runtime script must inventory actual Qt plugins after linuxdeploy. |
| Qt Base 6.12.0, MSVC x64 and Linux x86_64 | [Qt Project](https://code.qt.io/cgit/qt/qtbase.git); application runtime and Linux portal file chooser | Qt Core/Gui/Widgets; Linux AppImage also includes Qt DBus and `libqxdgdesktopportal.so` from the selected 6.12.0 SDK | Follow the selected GPLv3 + Qt GPL Exception route and include exact Qt 6.12 SBOMs, notices, corresponding sources, and build information. The portal backend itself is provided by the host desktop and is not bundled. |
| Qt Image Formats 6.12.0, MSVC x64 and Linux x86_64 | [Qt Image Formats](https://code.qt.io/cgit/qt/qtimageformats.git); TIFF reader/writer | `imageformats/qtiff.dll` or `plugins/imageformats/libqtiff.so`; the Qt TGA plugin is intentionally excluded | The module SBOM is staged with the Windows package. Include matching Qt source and notices under the same GPLv3 + Qt exception route. The TGA plugin comes from KImageFormats to avoid duplicate handlers. |
| Qt Translations 6.12.0, MSVC x64 and Linux x86_64 | Qt's `qttranslations` catalogs for standard Qt UI text | `qtbase` locale messages are merged into KetupaView's embedded language catalogs; there are no application translation sidecar files | The Windows packager includes the `qttranslations` SBOM alongside the other deployed Qt modules. Preserve its license/copyright materials and exact source/build information for redistribution. |
| KDE KImageFormats 6.31.0 | [KImageFormats](https://invent.kde.org/frameworks/kimageformats); additional read/write image plugins | KIF plugins include ANI, RAW, FF, IFF, JP2, PFM, PSD, PXR, Sun Raster, SCT, TIM, TGA, and XCF; HEIC/HEIF/HIF via libheif; KRA/ORA plugin uses KArchive | LGPL-2.0-or-later with file-specific notices. The package stages the upstream `LICENSES/` tree; include the exact tagged source and build configuration in the corresponding-source materials. HEIC/HEIF plugin enabled in this feature branch; requires a working HEVC decoder. |
| libheif 1.23.5 and libde265 1.1.3 (pinned vcpkg) | [libheif](https://github.com/strukturag/libheif) reads HEIF containers; [libde265](https://github.com/strukturag/libde265) decodes HEVC still images | Windows: `heif.dll`, `libde265.dll` and `imageformats/kimg_heif.dll`; Linux: KDE HEIF plugin, with libheif/libde265 statically linked in the pinned x64-linux vcpkg build (shared libraries required if the build uses dynamic linkage) | LGPL-3.0-only with other notices listed in vcpkg metadata; preserve complete vcpkg copyright records, corresponding tagged source and build details. No x265 encoder is bundled. **HEVC patent/distribution obligations remain to be reviewed** for public release; GPL compatibility is not a patent license. |
| KDE KArchive 6.31.0 and Extra CMake Modules 6.31.0 | [KArchive](https://invent.kde.org/frameworks/karchive) and [ECM](https://invent.kde.org/frameworks/extra-cmake-modules); KRA/ORA plugin support and build tooling | `KF6Archive.dll` or `libKF6Archive.so`; ECM is build-time only | KArchive is LGPL-2.0-or-later; ECM contains multiple BSD/CC0/MIT/GPL-licensed build modules. The package stages their upstream `LICENSES/` trees and ECM's `COPYING-CMAKE-SCRIPTS`; include the pinned source/build information. |
| LibRaw 0.22.2 and OpenJPEG 2.5.4, vcpkg | [LibRaw](https://github.com/LibRaw/LibRaw) camera RAW reader and [OpenJPEG](https://github.com/uclouvain/openjpeg) JPEG 2000 codec | Windows `raw.dll`/`openjp2.dll`; Linux libraries linked into the KImageFormats plugins according to the selected triplet | Preserve complete vcpkg `share/libraw/copyright` and `share/openjpeg/copyright` records and all transitive notices. LibRaw offers LGPL-2.1-only or CDDL-1.0 plus BSD-3-Clause; OpenJPEG notices are BSD-family. Matching source/build records are required for redistribution. |
| libwebp 1.6.0, vcpkg, Windows and Linux | [WebP](https://chromium.googlesource.com/webm/libwebp/); still/animated WebP decoding | Windows runtime DLL closure; Linux uses the vcpkg decoder linked into KetupaView | Preserve the full vcpkg `share/libwebp/copyright` notice and matching source/build information. |
| libarchive 3.8.9, Windows x64 | [libarchive](https://github.com/libarchive/libarchive); 7z/RAR/CBR listing and reads, other supported archive reads, and the narrow ZIP compatibility fallback | `archive.dll` | BSD-style upstream license with file-specific exceptions/notices. vcpkg provides `share/libarchive/copyright`; retain its full text. The exact source archive/build configuration is required in the corresponding-source bundle for this linked runtime. |
| libzip 1.11.4, Windows x64 and Linux x86_64 | [libzip](https://github.com/nih-at/libzip); ZIP/CBZ central-directory listing and indexed member extraction | `zip.dll` on Windows; static or shared library from the selected Linux triplet | BSD-3-Clause according to vcpkg's `share/libzip/copyright`; retain the complete notice and matching source/build configuration. ZIP entry reads use `ZIP_RDONLY`, stream through EOF for integrity checks, and do not modify or extract archive files. |
| libarchive 3.7.2-2ubuntu0.9, Ubuntu 24.04 | [libarchive](https://github.com/libarchive/libarchive); 7z/RAR/CBR listing and reads | `usr/lib/libarchive.so.13` in the inspected AppDir | Debian copyright file is in the existing AppDir. Preserve file-level notices; bundle matching source and Ubuntu patches/build configuration in the corresponding-source distribution. |
| libwebp 1.6.0, Windows x64 | [WebP](https://chromium.googlesource.com/webm/libwebp/); still/animated WebP decoding | `libwebp.dll`, `libwebpdemux.dll`, `libsharpyuv.dll` | BSD-3-Clause and patent/copyright notices as stated by the installed vcpkg `share/libwebp/copyright`; include the complete notice. Source/build information must match the binary. |
| libwebp 1.3.2-0.4build3, Ubuntu 24.04 | [WebP](https://chromium.googlesource.com/webm/libwebp/); Qt `qwebp` plugin | `libwebp.so.7`, `libwebpdemux.so.2`, `libwebpmux.so.3`, `libsharpyuv.so.0`, `usr/plugins/imageformats/libqwebp.so` | BSD-3-Clause notice in Ubuntu copyright files. Preserve notices and the exact source package. |
| zlib 1.3.2 (Windows vcpkg); 1:1.3.dfsg-3.1ubuntu2.2 (Ubuntu) | [zlib](https://zlib.net/); compression dependency | Windows `z.dll`; Linux `libz.so.1` | Zlib license; preserve full upstream/Debian copyright text. Include source/build information for the linked copy. |
| bzip2 1.0.8 (Windows vcpkg); 1.0.8-5.1ubuntu0.1 (Ubuntu) | [bzip2](https://sourceware.org/bzip2/); archive compression dependency | Windows `bz2.dll`; Linux `libbz2.so.1.0` | bzip2's permissive license and copyright notice; preserve the full package notice and source/build information. |
| XZ Utils / liblzma 5.8.4 (Windows vcpkg); 5.6.1+really5.4.5-1ubuntu0.3 (Ubuntu) | [XZ Utils](https://tukaani.org/xz/); archive compression dependency | Windows `liblzma.dll`; Linux `liblzma.so.5` | Mixed upstream notices, including public-domain/0BSD material; use full vcpkg/Debian notices, not a blanket license label. Include the matching source/build information. |
| LZ4 1.10.0 (Windows vcpkg); 1.9.4-1build1.1 (Ubuntu) | [LZ4](https://github.com/lz4/lz4); archive compression dependency | Windows `lz4.dll`; Linux `liblz4.so.1` | BSD-2-Clause notices; preserve full package notices and include matching source/build information. |
| Zstandard 1.5.7 (Windows vcpkg); 1.5.5+dfsg2-2build1.1 (Ubuntu) | [Zstandard](https://github.com/facebook/zstd); archive compression and AppImage runtime | Windows `zstd.dll`; Linux `libzstd.so.1`; embedded AppImage runtime component | BSD-3-Clause notices (and any component-specific notices). Preserve package/runtime copyright files and source/build information. |
| Other libraries in existing Ubuntu AppDir | Ubuntu 24.04 package set; Qt/image/archive runtime dependencies | Observed files include `libacl`, `libb2`, Brotli, `libbsd`, `libcap`, DBus, libdeflate, double-conversion, Expat, fontconfig, FreeType, libgcrypt, GLib, libgomp, libgpg-error, Graphite2, HarfBuzz, ICU 74, JBIG, libjpeg, LittleCMS, Lerc, md/md4c, MNG, Nettle, PCRE2, PNG, systemd, TIFF, XCB/Xau/Xdmcp, xkbcommon, and libxml2 shared objects. Exact file names and SHA-256 values must come from the generated post-deployment `BUNDLED-ELF.txt`. | Licenses vary (MIT, BSD variants, HPND, IJG, ICU, LGPL and others). The corrected Linux packager resolves each bundled ELF to its owning Ubuntu package and copies that package's copyright file; any unresolved owner/notice is a packaging error. This inspected AppDir's old hard-coded notice list was incomplete. Matching source/build material is required where applicable to the combined distribution. |
| AppImage type-2 runtime, commit `8f39b89` (runtime SHA-256 is pinned in the packaging script) | [AppImage type2-runtime](https://github.com/AppImage/type2-runtime); launcher/mount runtime | The AppImage's embedded static runtime | Runtime MIT; embedded musl MIT plus per-file notices; libfuse LGPL-2.1; squashfuse BSD-2-Clause; zlib and zstd notices. Existing `packaging/licenses` contains runtime/musl/squashfuse notices; `libfuse-LGPL-2.1.txt` is included in this repository. The exact runtime and component sources/build recipe must be present in corresponding sources; currently not. |
| Mesa software OpenGL, Windows | `opengl32sw.dll` in the existing Windows ZIP; Qt deployment/software GL path | `opengl32sw.dll` | Qt documentation describes Mesa/llvmpipe and MIT/Boost-licensed components, but the exact DLL version/build provenance and matching notices were not established from the inspected artifact. **Unresolved; Windows binary packaging must not ship this DLL until its origin, exact notices, source and redistribution terms are verified.** |
| Microsoft DirectX components | Microsoft-signed files in the existing Windows ZIP | `d3dcompiler_47.dll` (10.0.26100.8249), `dxcompiler.dll` (1.8.2502.11), `dxil.dll` (101.7.2308.24) | Signatures/versions were inspected. Microsoft signer and a matching DirectX Shader Compiler upstream license do not by themselves prove the redistributability of these exact binaries. Verify source, license/REDIST terms and notices for each exact file. **Unresolved; Windows binary release blocked until verified.** Do not assume the files may be redistributed because they are present in the Qt/SDK environment. |
| Microsoft Visual C++ Redistributable | Microsoft Visual Studio 2026 / MSVC x64 build | The local test package contains `vc_redist.x64.exe` from the detected VS 2026 installation. | Microsoft states redistribution is limited to licensed Visual Studio users and is subject to the applicable Visual Studio license terms. No redistribution authorization was established here. See [Microsoft's redistribution guidance](https://learn.microsoft.com/cpp/windows/redistributing-visual-cpp-files) and [Visual Studio 2026 REDIST list](https://learn.microsoft.com/visualstudio/releases/2026/redistribution). No third-party source-code requirement was identified; binary redistribution permission remains conditional. |
| libmpv and FFmpeg (optional video playback) — **not in any current package** | [mpv](https://mpv.io) client library, opened at run time; [FFmpeg](https://ffmpeg.org) demuxers/decoders and the codec libraries the selected build contains | Planned: Windows `libmpv-2.dll` beside `ketupaview.exe`; Linux `usr/lib/libmpv.so.2` and its bundled closure in the AppImage. The pinned inputs are `unresolved` in `packaging/video-runtime.lock`; release inputs will be custom decoder-only builds (`docs/libmpv-runtime-builds.md`). Evaluated and rejected: conda-forge `mpv-0.41.0-he3185a0_2` (requires VapourSynth/Python 3.14, libplacebo with the Vulkan loader and shaderc, GPL FFmpeg 9.0.2), and the Windows candidate shinchiro `mpv-dev-x86_64` 2026-11-04 (mpv `v0.41.0-1434-g46787be25`, FFmpeg `N-128391-g200a98d5b`), a single GPL DLL that also contains the x264, x265, SVT-AV1 and aom encoders and imports the driver-provided `vulkan-1.dll`. | mpv is GPL-2.0-or-later or LGPL-2.1-or-later depending on its build; FFmpeg is LGPL-2.1-or-later or GPL depending on its configuration; bundled codec libraries carry their own licenses. Before any video-enabled release: pin the exact binaries, record the license that applies to each, stage their notices (`licenses/mpv/`), and add their exact corresponding sources and build scripts to the source-release bundle. **Release blockers: GPL corresponding source of the exact build and the codec patent review (H.264, HEVC, AAC and others).** Encoders should not be shipped. |
| Build/package tools | CMake, Ninja, Visual Studio, vcpkg; linuxdeploy, linuxdeploy-plugin-qt, appimagetool | Build-time only; not included in the application packages except AppImage's embedded runtime described above | Preserve tool licenses separately if a build tool is redistributed. AppImage packaging tools are pinned by SHA-256 in `packaging/linux/build-appimage.sh` and are not part of the AppDir. |

### Source and notice requirements for releases

The GPLv3 Qt route requires machine-readable corresponding source for the exact
Qt build, including modifications and the applicable build/install information.
The selected route is **not** LGPLv3, so LGPL relinking notices are not being
claimed as the compliance method. Other bundled libraries retain their own
licenses; source archives/build records are included in the corresponding
source bundle where required. The AppImage runtime's LGPL-2.1 component also
needs its own source/relink review. A release must not be marked ready merely
because upstream source is linked from a web page.

`packaging/create-source-release.ps1` exports one clean Git commit and includes
the supplied pinned third-party source bundle. Binary packagers require that
archive and its matching manifest. The maintainer must verify that the bundle
contains each exact deployed source/patch set before using it. Source assets
must be made available next to the matching binary release and retained for as
long as the binaries are offered.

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
