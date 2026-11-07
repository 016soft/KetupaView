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
and the AppImage do not bundle libmpv or its FFmpeg dependencies yet. The
packaging work below is split into decisions, repository changes and the
KetupaView-CI workflow jobs. libmpv is opened at run time, not linked (see the
[development guide](development.md#optional-video-playback-libmpv)), so no
packaging tool finds it on its own: every step names it explicitly.

### Decisions first

- [ ] Where libmpv comes from on each platform. Windows: the prebuilt
      shinchiro `mpv-dev-x86_64` DLL (121.6 MB, GPL build with x264, x265,
      SVT-AV1 and aom encoders compiled in, FFmpeg configuration not recorded)
      or our own decoder-only build from pinned mpv-winbuild-cmake scripts.
      Linux: Ubuntu's libmpv (about 200 shared libraries, encoders included),
      conda-forge mpv/FFmpeg (matches the Ubuntu 18.04 conda-forge AppImage),
      or our own minimal build.
- [ ] Licensing and source: the GPL build needs the exact corresponding source
      of everything inside the binary; decoder patents (H.264, HEVC, AAC, …)
      need the same review as HEIC/HEVC; encoders should not be shipped.
- [ ] Windows without a working OpenGL driver: `opengl32sw.dll` stays blocked
      (see `THIRD_PARTY.md`), so such machines get the "video unavailable"
      message. Confirm that this is acceptable.

### Repository changes

- [ ] Release presets set the outcome explicitly (`KETUPAVIEW_REQUIRE_MPV=ON`
      once bundled, `KETUPAVIEW_ENABLE_MPV=OFF` until then), so a package never
      depends on what happens to be installed on the build host.
- [ ] A pinned lock file for each platform's libmpv input (URL, version,
      SHA-256), like `packaging/linux/appimage-tools.lock`; downloads are
      verified before use and never taken from mutable `latest` links.
- [ ] Windows packager (`package-release.ps1`, `prune-runtime.ps1`): keep
      `libmpv-2.dll` as an explicit pruning root and follow its imports; add it
      to the required files, `BUILD-INFO.txt` and `RUNTIME-DLLS.txt`; stage its
      license notices. Qt6OpenGL and Qt6OpenGLWidgets are imported by the
      executable and are kept automatically.
- [ ] AppImage packager (`build-appimage.sh`): pass `libmpv.so.2` to
      linuxdeploy with `--library`; fail unless it and its dependencies
      resolve from the AppDir; never bundle the host GPU stack (`libGL`,
      `libEGL`, `libvulkan`, `libdrm`, `libva`, `libvdpau`); decide which audio
      client libraries (PulseAudio, PipeWire, ALSA, JACK) are bundled; check
      that Qt's `xcbglintegrations` plugins are staged (the Wayland graphics
      integration already is); copy the copyright notice of every bundled
      libmpv dependency.
- [ ] A packaged-app self-check, for example a `--video-library-check` CLI
      mode that loads libmpv and plays `tests/fixtures/video_clip.mp4` without
      a window being shown to the user, so CI can test the finished package
      rather than the build tree.
- [ ] `THIRD_PARTY.md` rows for libmpv, FFmpeg and their bundled
      dependencies; the source-release bundle gains their exact sources.
- [ ] Acceptance checklist in `packaging/README.md`: MP4/MKV/WebM files and a
      video in an archive; seek, volume, mute, rotate, zoom; a custom mpv
      folder with filtered `input.conf`; playback turned off; hidden media
      controls; on Windows, a machine without a GPU (expect the unavailable
      message, not a crash).
- [ ] Docs: drop the "packages have no video" notes from the README,
      `packaging/README.md` and this page once packages ship it.

### KetupaView-CI workflow jobs

Windows x64 build/package job:

- [ ] Download the pinned libmpv package, verify its SHA-256, extract it (the
      shinchiro archives are `.7z`; 7-Zip is on the hosted Windows images) and
      cache it by its digest.
- [ ] Set `KETUPAVIEW_MPV_ROOT` before configuring the release preset.
- [ ] Run CTest as today. `ketupaview_video_library_tests` runs headless and
      must pass; `ketupaview_video_playback_check` reports skipped (77) on a
      runner without an OpenGL display, which is expected.
- [ ] After packaging, run the packaged self-check from a `PATH` without Qt or
      vcpkg, and fail if `libmpv-2.dll` is missing from the ZIP or installer
      payload.
- [ ] Record the libmpv version and digest in the release manifest
      (`write-release-manifest.ps1`) next to the other pinned inputs.

Linux x86_64 AppImage job (Ubuntu 18.04 conda-forge):

- [ ] Install the chosen libmpv headers and runtime at a pinned version (or
      build them from pinned sources) into the dependency prefix.
- [ ] Configure with `KETUPAVIEW_REQUIRE_MPV=ON`.
- [ ] After `build-appimage.sh`, list the bundled libmpv closure with
      `readelf`/`ldd`, fail on any host GPU library inside the AppDir and on any
      libmpv dependency that resolves from the host instead of the AppDir.
- [ ] Run the finished-AppImage tests under the existing headless Weston and
      Xvfb sessions with Mesa's software renderer, including the packaged
      video self-check, on both Wayland and XCB.
- [ ] Report the AppImage size against the previous release, since libmpv
      and FFmpeg add tens of megabytes.

Release preparation workflow:

- [ ] No new inputs; the draft release notes state whether video playback is
      included and with which libmpv/FFmpeg versions.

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
