# libmpv runtime builds for release packages

This is the specification for the libmpv inputs of video-enabled packages: what
KetupaView needs, why prebuilt libraries were rejected, how the custom builds
must be configured, and how a build is accepted. KetupaView-CI implements the
builds. This repository only defines the contract
([`packaging/video-runtime.lock`](../packaging/video-runtime.lock)) and the
checks that enforce it
([packaging/README.md](../packaging/README.md#video-playback-in-release-packages)).

**Status:** decided, not built. Both platforms use a **custom, minimal,
decoder-only build** from pinned sources. The lock file stays `unresolved`
until such a build exists and has been verified.

## Why not a prebuilt libmpv

Both candidates were inspected on 2026-11-07.

| Candidate | Problem |
| --- | --- |
| Windows: shinchiro `mpv-dev-x86_64` 2026-11-04 (mpv `v0.41.0-1434-g46787be25`, FFmpeg `N-128391-g200a98d5b`) | `libmpv-2.dll` imports `vulkan-1.dll`, so it does not load on machines without a Vulkan driver even where OpenGL works (and on CI runners without the Vulkan runtime). GPL build with the x264, x265, SVT-AV1 and aom encoders compiled in. 121.6 MB. |
| Linux: conda-forge `mpv-0.41.0-he3185a0_2` (package SHA-256 `0158eaa29d5995b461bc701af6227be3f38361c4fd75d44feacb0bcf8b4b63fb`) | `libmpv.so.2` has `DT_NEEDED` entries for `libvapoursynth-script.so.0` (which needs `libpython3.14.so.1.0`) and `libplacebo.so.360` (conda-forge `libplacebo-7.360.1-h9669efe_2`, which needs `libvulkan.so.1`, `libshaderc.so.1` and `libdovi.so.3`). It also requires `libpulse`, `libasound`, `libarchive` and `libavdevice`. Its FFmpeg is `ffmpeg-9.0.2-gpl_h653a188_107`, the GPL variant. The AppImage would have to ship Python and shaderc, and hosts would need the Vulkan loader. |

## What KetupaView needs from libmpv

Both platforms need the same things.

- **API:** libmpv client API major version 2 (`MPV_CLIENT_API_VERSION`
  2.x), the same major version as the headers KetupaView is built against. The
  loader resolves `mpv_client_api_version`, `mpv_create`, `mpv_initialize`,
  `mpv_terminate_destroy`, `mpv_set_option_string`, `mpv_set_property_string`,
  `mpv_get_property_string`, `mpv_observe_property`, `mpv_command_async`,
  `mpv_wait_event`, `mpv_set_wakeup_callback`, `mpv_request_log_messages`,
  `mpv_error_string`, `mpv_free`, `mpv_render_context_create`,
  `mpv_render_context_free`, `mpv_render_context_render`,
  `mpv_render_context_set_update_callback` and `mpv_stream_cb_add_ro`
  (`src/video/mpv_library.cpp`).
- **Rendering:** the render API with `MPV_RENDER_API_TYPE_OPENGL`. KetupaView
  renders into a Qt `QOpenGLWidget` with `vo=libmpv`, so mpv's own windows and
  Vulkan, D3D11 or other GPU APIs are not used. Build only the OpenGL support
  the render API needs on each platform.
- **Input:** local files and `mpv_stream_cb_add_ro` (videos inside archives
  are streamed from memory by KetupaView itself, so mpv's libarchive support is
  not needed).
- **Scripting: not supported.** KetupaView does not use Lua, and mpv scripts
  and mpv's on-screen controller (OSC, which is a Lua script) are not
  supported features of the packaged player. Build libmpv without Lua and
  without JavaScript (mpv: `-Dlua=disabled -Djavascript=disabled`); the
  release self-checks do not test scripting.
- **Subtitles:** libass with FreeType, FriBidi and HarfBuzz (mpv requires
  libass).
- **libplacebo:** mpv's renderer requires it. Build it with OpenGL only:
  without Vulkan, shaderc, glslang, D3D11 or Dolby Vision (`libdovi`).
- **Containers:** the files the app opens as video (`src/video/video_formats.cpp`):
  Matroska/WebM, MP4/MOV/M4V/3GP, AVI, ASF/WMV, FLV, MPEG-PS (`mpg`, `mpeg`),
  MPEG-TS (`ts`, `m2ts`, `mts`), Ogg (`ogv`).
- **Video decoders:** H.264, HEVC, VP8, VP9, AV1 (dav1d), MPEG-1/2,
  MPEG-4 Part 2, H.263/FLV1, VC-1/WMV1-3, Theora, MJPEG.
- **Audio decoders:** AAC, MP3, Opus, Vorbis, FLAC, AC-3/E-AC-3, WMA 1/2,
  ALAC, PCM. Native FFmpeg decoders are preferred to external libraries.
  Which patent-encumbered decoders (H.264, HEVC, AAC, AC-3, …) are shipped is
  part of the legal review, not a build default.
- **Encoders:** none, except the image encoders mpv uses for screenshots
  (PNG, MJPEG; optionally libwebp/libjxl). FFmpeg:
  `--disable-encoders --enable-encoder=png,mjpeg`, and no
  `--enable-libx264/libx265/libsvtav1/libaom` etc.
- **Not needed** (disable explicitly so the closure stays small): Lua,
  VapourSynth, JavaScript, libarchive, CD/DVD/Blu-ray, SDL2, JACK, PipeWire, Vulkan,
  shaderc/glslang/SPIRV-Cross, CUDA/NVDEC, libavdevice capture devices
  (x11grab, V4L2, …) that add host dependencies, and network protocols
  beyond `file` (KetupaView
  plays local files; mpv's `ytdl` hook is turned off by the self-check).
- **Hardware decoding** is off by default (`resources/mpv/mpv.conf`). FFmpeg
  hwaccels may be compiled in only if they add **no** `DT_NEEDED`/import on a
  driver library: Windows D3D11VA/DXVA2 use system DLLs; Linux VA-API/VDPAU/
  NVDEC must be loaded at run time (`dlopen`), never linked.

### Licensing configuration

Prefer an **LGPL** configuration: FFmpeg without `--enable-gpl` and
`--enable-nonfree`, and mpv with `-Dgpl=false`. mpv's LGPL mode leaves out its
GPL-only parts (for example some of its own windowing code); confirm with the
acceptance criteria below that everything listed above still works. If a GPL
component turns out to be necessary, record why. Either way, the exact corresponding source and build
scripts of every component ship in the source-release bundle, and the codec
patent review stays a release blocker
([`packaging/source-release/README.md`](../packaging/source-release/README.md)).

## Windows x64 build

- **Toolchain:** a pinned cross toolchain on Linux, for example a dated
  llvm-mingw release targeting UCRT, identified by its archive SHA-256. The
  same recipe must produce the same `libmpv-2.dll` digest when run twice.
- **Output:** a development package with `include/mpv/*.h` and a
  **self-contained** `libmpv-2.dll`. Link FFmpeg, libplacebo, libass and its
  dependencies and the C/C++ runtime statically. The DLL may import only
  Windows system DLLs (including `api-ms-win-crt-*`) and `opengl32.dll`. The
  packager only stages `libmpv-2.dll` from `KETUPAVIEW_MPV_ROOT` and fails on
  any other non-system import.
- **Forbidden:** any import of `vulkan-1.dll`, a copy of the Vulkan loader in
  the package, and `opengl32sw.dll`.
- **Notices:** a folder with the license and copyright files of every
  statically linked component, passed to the packager as
  `-VideoRuntimeNotices`.

## Linux x86_64 build (Ubuntu 18.04 conda-forge AppImage)

- **Toolchain and baseline:** the existing Ubuntu 18.04 container with the
  conda-forge GCC and `sysroot_linux-64=2.17`, so every ELF needs at most
  `GLIBC_2.27` (the AppImage ABI audit already enforces this). Dependencies
  that come from conda-forge are pinned by an exact package list with
  SHA-256 (an explicit/lock file), not by version ranges.
- **Output:** `libmpv.so.2` (SONAME `libmpv.so.2`) and its pkg-config file
  and headers in the dependency prefix, so `pkg_check_modules(mpv)` finds it.
  Shared FFmpeg libraries are fine; they are bundled through the closure.
- **Closure rules,** enforced by `packaging/linux/verify-video-appdir.sh`:
  - no absolute `DT_NEEDED` paths;
  - every dependency is bundled or listed as `host` in
    `packaging/linux/external-libraries.txt`;
  - nothing from the `host-only` or `not-needed` classes is bundled;
  - nothing from the `not-needed` class (Vulkan loader, VA-API, VDPAU, CUDA,
    OpenCL, JACK, PipeWire) is required.
- **Audio:** ALSA (`libasound.so.2`) may be required from the host; the
  PulseAudio client is bundled if used; JACK and PipeWire may only be optional.
- **Notices:** passed to the packager as `--video-notices`; for conda-forge
  dependencies, from each package's `info/licenses`.

## Acceptance criteria for a build

A build may be pinned in `packaging/video-runtime.lock` only after all of these
pass on the exact binary:

1. The PE imports (Windows, `dumpbin /DEPENDENTS`, recursively) or the ELF
   `DT_NEEDED` closure (Linux) satisfy the rules above; the packagers check
   this.
2. `ketupaview --video-library-check <clip> --require-bundled-mpv
   --require-decoder-only` passes from the finished package for each of
   `tests/fixtures/video_clip.mp4` (H.264), `video_clip_hevc_aac.mkv`,
   `video_clip_vp9_opus.webm` and `video_clip_av1_opus.mp4`, in an environment
   without the SDK, without a system libmpv/FFmpeg and, on Windows, without
   `vulkan-1.dll`. The packagers run it with the default clip; CI runs all
   four. Exit code 11 means encoders are compiled in.
3. `ketupaview_video_playback_check` passes (not skipped) with a real OpenGL
   context: on Windows in the desktop session, and on Linux under Xvfb (XCB)
   and headless Weston (Wayland) with Mesa's software renderer. A skip (77)
   is not a pass.
4. The lock entry is filled from the measured files: `mpv_version`,
   `ffmpeg_version`, `build_identity`, `build_recipe` (repository, commit and
   path of the build script and its source/toolchain lock), `archive_url` and
   `archive_sha256` of the immutable development package, `library_sha256`,
   `license`, `corresponding_source` and `notices`.
   `python3 scripts/check-video-runtime-lock.py --require-pinned <platform>`
   passes.
5. The size of the package is reported against the previous image-only
   package.

Once pinned, the packagers refuse the local-test relaxations
(`-AllowVulkanLoaderImport`, `--allow-optional-host-libraries`,
`-SkipVideoSelfCheck`, `--skip-video-self-check`), require a non-empty notices
directory, and always run the self-check with `--require-bundled-mpv
--require-decoder-only`.
