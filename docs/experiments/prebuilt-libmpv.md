# Experiment: package prebuilt libmpv instead of compiling it

Branch: `experiment/prebuilt-libmpv-runtime`, forked from
`feature/mpv-video-poc` (commit `e88d852c71dd7fa92b28bd261730df0257588409`).
This branch intentionally retains KetupaView's existing optional runtime
loading via `QLibrary`; neither the player implementation nor the release
runtime lock is changed.

The companion CI branch of the same name contains
`.github/workflows/experiment-prebuilt-libmpv.yml`.

## Hypothesis

Reusing existing prebuilt libmpv releases might make Windows portable ZIP and
Ubuntu 18.04 AppImage video packaging substantially less expensive to maintain
than our bespoke FFmpeg, libplacebo, libass, font stack, and mpv source recipes.

## Test design

- **Windows:** Download a fixed `zhongfly/mpv-winbuild` LGPL-oriented
  `mpv-dev-lgpl-x86_64` archive, verify its exact archive SHA-256, inspect
  library imports, compile the existing video-enabled KetupaView target, and
  package a private portable ZIP. This is not an assumption that the DLL
  works without Vulkan or additional dependency DLLs. Failures identify
  dependency gaps to decide whether the dependency-bundling path is practical.
- **Linux:** In the existing Ubuntu 18.04 / Qt 6.12 AppImage build chain,
  create a *separate* conda-forge prefix with prebuilt `mpv=0.41.0`, copy the
  real ELF dependency closure into a staged experimental runtime, and attempt
  normal application build, packaging, GLIBC/ELF inspection, Xvfb/OpenGL,
  Wayland/Weston and all four video-format decode checks.
- **Control:** Existing image-only and source-built video workflows are
  unchanged on their original feature branches. Only experiment-specific CI
  stages and flags use the more permissive upstream binary profile.
- **Optional loading:** The same `src/video/mpv_library.cpp` remains in use.
  Missing or incompatible libmpv must not prevent viewing images. A deliberate
  video-enabled package is still required to ship and verify a working library.

The prebuilt experiment does **not** enforce our custom build's
decoder-only encoder inventory. It also permits examining Vulkan dependencies
in a private build. Both changes are scoped to experiment code only and do
not weaken the existing pinned-release path.

## Acceptance / comparison

Document package sizes, native startup, missing dependency import/relocation
errors, decoder availability (H.264/HEVC/VP9/AV1), OpenGL on Windows/XCB/
Wayland, glibc 2.27 compatibility, and actual number of libraries required.

A prebuilt binary is **not** release-eligible merely because all technical
tests pass. Its dependency inventory, licenses, corresponding source,
upstream artifact stability, and security update strategy must also be
reviewed. The existing `packaging/video-runtime.lock` stays unresolved
until that work is completed.

Do not publish experiment artifacts or point a production release workflow
at them.
