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

- [ ] Where libmpv comes from on each platform. Windows: the prebuilt
      shinchiro `mpv-dev-x86_64` DLL (121.6 MB, GPL build with x264, x265,
      SVT-AV1 and aom encoders compiled in, FFmpeg configuration not recorded)
      or our own decoder-only build from pinned mpv-winbuild-cmake scripts.
      Linux: Ubuntu's libmpv (about 200 shared libraries, encoders included),
      conda-forge mpv/FFmpeg (matches the Ubuntu 18.04 conda-forge AppImage),
      or our own minimal build. Record the choice in
      `packaging/video-runtime.lock`.
- [ ] Licensing and source: the GPL build needs the exact corresponding source
      of everything inside the binary; decoder patents (H.264, HEVC, AAC, …)
      need the same review as HEIC/HEVC; encoders should not be shipped.
- [ ] Windows without a working OpenGL driver: `opengl32sw.dll` stays blocked
      (see `THIRD_PARTY.md`), so such machines get the "video unavailable"
      message. Confirm that this is acceptable.
- [ ] Windows without the Vulkan loader: the shinchiro DLL imports
      `vulkan-1.dll`, which comes with the graphics driver. Without it libmpv
      does not load at all, even where OpenGL works (the message is the same).
      This also applies to CI runners: the packaged self-check needs
      `vulkan-1.dll` on the runner. A build without that import avoids both.
- [ ] Linux audio client libraries: ALSA, JACK and PipeWire clients are taken
      from the host (`packaging/linux/external-libraries.txt`), anything else
      (for example libpulse) is bundled. Confirm, or change the list.

### Repository changes

- [ ] Release presets: deliberately unchanged while CI provides no libmpv.
      Until then CI passes `-DKETUPAVIEW_ENABLE_MPV=OFF`; video builds pass
      `-DKETUPAVIEW_ENABLE_MPV=ON -DKETUPAVIEW_REQUIRE_MPV=ON`. The packagers
      already refuse a build that merely found libmpv. Change the presets once
      CI ships video.
- [x] Pinned-input contract: `packaging/video-runtime.lock` with
      `scripts/check-video-runtime-lock.py`. Both platforms are `unresolved`
      until the source decision; fill in the values from the reviewed inputs.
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

Windows x64 build/package job:

- [ ] Read the input from `packaging/video-runtime.lock` (for example
      `scripts/check-video-runtime-lock.py --get windows-x64.archive_url`),
      download it, verify `archive_sha256`, extract it (the shinchiro archives
      are `.7z`; 7-Zip is on the hosted Windows images) and cache it by its
      digest. Fail with `--require-pinned windows-x64` while it is unresolved.
- [ ] Set `KETUPAVIEW_MPV_ROOT` and configure the release preset with
      `-DKETUPAVIEW_ENABLE_MPV=ON -DKETUPAVIEW_REQUIRE_MPV=ON`; until the input
      is pinned, pass `-DKETUPAVIEW_ENABLE_MPV=OFF` instead.
- [ ] Run CTest as today. `ketupaview_video_check*`,
      `ketupaview_video_library_tests` and
      `ketupaview_windows_video_package_tests` run headless and must pass;
      `ketupaview_video_playback_check` reports skipped (77) on a runner
      without an OpenGL display, which is expected and not package evidence.
- [ ] Package with `package-release.ps1 -RequireVideo -VideoRuntimeNotices
      <notices from the input>`; it runs the packaged self-check itself. Run
      `ketupaview.exe --video-library-check <fixture> --require-bundled-mpv`
      again from the extracted ZIP and from the installed setup payload.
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
      `packaging/linux/verify-video-appdir.sh <AppDir> --self-check <fixture>`.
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
