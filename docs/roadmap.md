# Roadmap

Planned work that is **not implemented yet**. This replaces the earlier
`RELEASE_PLAN.md` and the bit7z evaluation proposal. When an item ships, move
its facts into the relevant guide and remove it from this page.

## Distribution channels

| Platform | Channel | Status |
| --- | --- | --- |
| Windows x64 | Inno Setup installer, portable ZIP | Shipped (unsigned) |
| Windows x64 | Microsoft Store | Planned |
| Linux x86_64 | AppImage | Shipped (unsigned) |
| Linux x86_64 | Flatpak | Planned. Blocked until a stable reverse-DNS application ID is approved |
| Linux x86_64 | Distribution packages (e.g. AUR) | Not started. `cmake --install` already provides the package contract |
| macOS | `.dmg` disk image | Planned for the future. No build, preset or test exists yet |

Keep the application identity and user settings unchanged across releases and
channels.

### Flatpak

- Publish to a GPG-signed OSTree repository with a `.flatpakref` file for
  one-click installation. Optionally also provide a `.flatpak` bundle built with
  `--repo-url`/`--gpg-keys` so it can update itself.
- Updates come from `flatpak update` or the software centre. The app never
  replaces its own files.
- Host file-manager integration needs narrow, explicitly reviewed permissions.
  Preferences currently reports it as unsupported inside a sandbox.

### Microsoft Store

- Reuse the tested Windows deployment directory. The Store handles updates.
- Check how Store packaging interacts with the per-user *Open with* and
  context-menu registration in Preferences.

### macOS

- Needs a preset, native configure/build/test, bundle deployment of Qt and the
  KImageFormats plugins, and a `.dmg`. CMake already handles the macOS plugin
  suffixes and loader paths, but none of this has been verified.

## Video playback in packages

Video playback works in builds that find libmpv, but the Windows ZIP/installer
and the AppImage that CI builds do not bundle libmpv or its FFmpeg
dependencies yet. The application repository is prepared for it (packaging
contract, packager support and a packaged self-check, see
[packaging/README.md](../packaging/README.md#video-playback-in-release-packages));
what is left are the decisions below and the KetupaView-CI jobs. libmpv is
opened at run time, not linked (see the
[development guide](development.md#optional-video-playback-libmpv)), so no
packaging tool finds it on its own: every step names it explicitly.

### Decisions first

- [x] Where libmpv comes from: a **custom, minimal, decoder-only build from
      pinned sources** on both platforms, specified in
      [libmpv runtime builds](libmpv-runtime-builds.md). The prebuilt
      candidates were rejected: the shinchiro Windows DLL imports
      `vulkan-1.dll` and contains x264/x265/SVT-AV1/aom encoders, and the
      conda-forge libmpv requires Python 3.14 (VapourSynth), libplacebo with
      the Vulkan loader and shaderc, and a GPL FFmpeg.
- [x] Vulkan: a release libmpv must not require the Vulkan loader on either
      platform (enforced by the packagers); KetupaView renders through OpenGL.
- [x] Linux audio: ALSA may be required from the host, the PulseAudio client
      is bundled if used, JACK and PipeWire may only be optional
      (`packaging/linux/external-libraries.txt`, enforced).
- [ ] Licensing and source: prefer an LGPL configuration (FFmpeg without
      `--enable-gpl`, mpv `-Dgpl=false`); the exact corresponding source of
      everything inside the binaries is needed either way; decoder patents
      (H.264, HEVC, AAC, …) need the same review as HEIC/HEVC.
- [ ] Windows without a working OpenGL driver: `opengl32sw.dll` stays blocked
      (see `THIRD_PARTY.md`), so such machines get the "video unavailable"
      message. Confirm that this is acceptable.

### Repository changes

- [ ] Release presets: deliberately unchanged while CI provides no libmpv.
      Until then CI passes `-DKETUPAVIEW_ENABLE_MPV=OFF`; video builds pass
      `-DKETUPAVIEW_ENABLE_MPV=ON -DKETUPAVIEW_REQUIRE_MPV=ON`. The packagers
      already refuse a build that merely found libmpv. Change the presets once
      CI ships video.
- [x] Pinned-input contract: `packaging/video-runtime.lock` (including the
      `build_recipe` of the custom builds) with
      `scripts/check-video-runtime-lock.py`. Both platforms stay `unresolved`
      until a custom build passes its acceptance criteria.
- [x] Release-input rules enforced by the packagers: no Vulkan loader import
      or copy (Windows), no required `not-needed` host library (Linux),
      decoder-only builds (`--video-library-check --require-decoder-only`),
      required non-empty notices, and a Linux closure inventory with digests
      (`VIDEO-LIBRARIES.txt`). Local-test relaxations, including skipping the
      self-check, are refused for pinned inputs.
- [x] Codec fixtures for package checks: H.264/MP4, HEVC+AAC/MKV,
      VP9+Opus/WebM and AV1+Opus/MP4 in `tests/fixtures`.
- [x] Windows packager: `libmpv-2.dll` is a dynamic pruning root with its
      imports, verified against CMake's selection and the lock file, required
      with Qt6OpenGL/Qt6OpenGLWidgets, listed in `RUNTIME-DLLS.txt` and
      `BUILD-INFO.txt`, with `-VideoRuntimeNotices` and a packaged self-check.
- [x] Generic AppImage packager (`build-appimage.sh`): `--library` for
      libmpv, driver stack excluded, `verify-video-appdir.sh` for the closure,
      SONAME, absolute `DT_NEEDED` paths, driver libraries, Qt OpenGL and
      `xcbglintegrations`, plus the self-check. Not yet run end to end (needs
      the pinned AppImage tools and a provided libmpv); KetupaView-CI's Ubuntu
      18.04 packager needs the same steps.
- [x] Packaged self-check: `ketupaview --video-library-check <file>
      [--require-bundled-mpv]`, headless, with distinct exit codes.
- [ ] `THIRD_PARTY.md` and the source-release bundle: a placeholder row and
      the blockers are recorded; exact rows and sources once inputs are pinned.
- [x] Acceptance tests for video packages are listed in `packaging/README.md`;
      add them to the main checklist when packages ship video.
- [ ] Docs: drop the "packages have no video" notes from the README,
      `packaging/README.md`, the package READMEs and this page once packages
      ship it.

### KetupaView-CI workflow jobs

libmpv build jobs (new, see [libmpv runtime builds](libmpv-runtime-builds.md)):

- [ ] Windows: cross-build the decoder-only `libmpv-2.dll` development package
      from pinned sources and a pinned toolchain, publish it as an immutable
      artifact, and record it in the lock file once it passes the criteria.
- [ ] Linux: build the decoder-only `libmpv.so.2` in the Ubuntu 18.04 conda
      container from pinned sources, with the conda-forge dependencies pinned
      by an exact package list with SHA-256.

Windows x64 build/package job:

- [ ] Read the input from `packaging/video-runtime.lock` (for example
      `scripts/check-video-runtime-lock.py --get windows-x64.archive_url`),
      download it, verify `archive_sha256`, extract it (the shinchiro archives
      are `.7z`; 7-Zip is on the hosted Windows images) and cache it by its
      digest. Fail with `--require-pinned windows-x64` while it is unresolved.
- [ ] Set `KETUPAVIEW_MPV_ROOT` and configure the release preset with
      `-DKETUPAVIEW_ENABLE_MPV=ON -DKETUPAVIEW_REQUIRE_MPV=ON`; until the input
      is pinned, pass `-DKETUPAVIEW_ENABLE_MPV=OFF` instead.
- [ ] Run CTest as today. `ketupaview_video_check*` (including the four
      codec fixtures),
      `ketupaview_video_library_tests` and
      `ketupaview_windows_video_package_tests` run headless and must pass;
      `ketupaview_video_playback_check` reports skipped (77) on a runner
      without an OpenGL display, which is expected and not package evidence.
- [ ] Package with `package-release.ps1 -RequireVideo -VideoRuntimeNotices
      <notices from the input>`; it runs the packaged self-check itself. Run
      `ketupaview.exe --video-library-check <fixture> --require-bundled-mpv
      --require-decoder-only` for all four fixtures again from the extracted
      ZIP and from the installed setup payload, on a machine without
      `vulkan-1.dll`.
- [ ] Record the libmpv identity and digest in the release manifest
      (`write-release-manifest.ps1`) next to the other pinned inputs.

Linux x86_64 AppImage job (Ubuntu 18.04 conda-forge):

- [ ] Install the libmpv headers and runtime pinned in the lock file into the
      dependency prefix (or build them from pinned sources), visible to
      pkg-config.
- [ ] Configure with `-DKETUPAVIEW_ENABLE_MPV=ON -DKETUPAVIEW_REQUIRE_MPV=ON`
      (until pinned: `-DKETUPAVIEW_ENABLE_MPV=OFF`).
- [ ] In the CI packager (`docker/ubuntu18.04-conda/scripts/package-appimage.sh`):
      read `ketupaview-video-build.txt`, pass the recorded runtime with
      `--library`, exclude the `host-only` patterns of
      `external-libraries.txt`, and run this repository's
      `packaging/linux/verify-video-appdir.sh <AppDir> --self-check <fixture>
      --require-decoder-only --inventory <AppDir>/usr/share/doc/ketupaview/VIDEO-LIBRARIES.txt`
      (exclude both `host-only` and `not-needed` patterns).
- [ ] Run the finished-AppImage tests under the existing headless Weston and
      Xvfb sessions with Mesa's software renderer, including
      `--video-library-check --require-bundled-mpv`, on both Wayland and XCB.
- [ ] Report the AppImage size against the previous release, since libmpv
      and FFmpeg add tens of megabytes.

Release preparation workflow:

- [ ] No new inputs; the draft release notes state whether video playback is
      included and with which libmpv/FFmpeg versions (from the lock file).

## Update checks

**Help → Check for updates** exists but is disabled. The plan:

1. Use one small GitHub Releases checker for the Windows installer and the
   AppImage: manual check plus an optional, infrequent background check.
   It notifies and asks, and never downloads on its own.
2. Store and Flatpak builds leave updates to their platform. The portable ZIP
   stays manual.
3. Later, optional one-click updates:
   - **Windows**: download the matching installer, verify it, close
     KetupaView and run it. Never elevate silently.
   - **AppImage**: embed `gh-releases-zsync` update information, publish
     `.AppImage.zsync` files, and update through AppImageUpdate. Report the
     problem and fall back to a manual download if the file is not writable.
4. Use HTTPS throughout. A checksum hosted next to the asset does not prove who
   published it, so unattended installation requires real signatures.

## Code signing

Releases are unsigned. Investigate free open-source signing (for example the
SignPath Foundation) before shipping any automatic installer execution.

## Archive passwords for 7z and RAR

libarchive cannot decrypt 7z/RAR/CBR content. One candidate is
[bit7z](https://github.com/rikyoz/bit7z) with the full 7-Zip engine:

1. Run a standalone spike for 7z/RAR3/RAR5/CBR with right/wrong passwords and
   encrypted headers, extracting a single image into memory.
2. If the spike works, write an adapter behind the existing
   `listImages`/`readImageEntry` contract. Add a `passwordRequired` result for
   *listing* (needed for encrypted headers) and reuse the session-only password
   dialog.
3. Run the full archive test matrix and keep every existing safety limit.
   Measure latency and memory.
4. Licensing gate: bit7z is MPL-2.0 and 7-Zip is LGPL, and the unRAR licence
   restrictions may conflict with GPL corresponding-source distribution.
   Resolve this before shipping.

Keep libzip for ZIP/CBZ. Replace libarchive only if every use of it, including
the ZIP fallback, is covered.

## Release acceptance still pending

- Native install, upgrade and uninstall in both Windows installer scopes, run
  on disposable VMs.
- Windows Explorer context-menu activation, and native Nautilus and GNOME
  sessions. See the [OS integration test matrix](os-integration-test-matrix.md).
- Native-speaker review of the translations.
- HEIC/HEVC patent and redistribution review for the target territories.
