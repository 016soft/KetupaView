# Experiment: prebuilt DLL on Windows, optional system library on Linux

Branches: `experiment/prebuilt-libmpv-runtime` in both KetupaView and
KetupaView-CI.

## Design

**Windows:** download a specific SHA-256-pinned upstream development archive
and extract its libmpv headers and DLL without compiling the multimedia stack.
Build the existing video-enabled application. Copy `libmpv-2.dll` alongside
`ketupaview.exe` in the portable package and installer, preserving the PE
dependency closure. Test both the packaged codecs and real Qt OpenGL rendering.

**Linux:** obtain only upstream mpv client headers for the Ubuntu 18.04
cross-distro AppImage build. Do **not** build or ship any libmpv/FFmpeg binaries.
The AppImage contains the video feature and Qt OpenGL modules, but deliberately
has no `libmpv.so.2`. A user installs a compatible system libmpv2 package to
enable playback. When absent, images/archives must still open normally.

The `QLibrary` loader remains optional on both platforms; no multimedia
library is linked into the application.

## Acceptance

1. Windows: SHA-256 of upstream archive and selected DLL verified. PE imports
   and native codec/OpenGL tests pass from an extracted portable ZIP.
2. Linux: no bundled libmpv, clean Ubuntu 18.04 startup/image tests pass
   without it; newer Linux host with system libmpv2 decodes video and renders
   through X11 and Wayland.
3. No custom FFmpeg/mpv/libplacebo build workflows, scripts or pinned source
   builders are part of this experimental branch.
4. License and corresponding-source compliance for any redistributed Windows
   binary must be reviewed separately; the experiment is not a release.
