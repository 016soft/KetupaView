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
| Linux x86_64 | Flatpak | Private CI test bundle (`com.ketupaview.KetupaView`). On hold until KDE publishes a stable Qt 6.12 runtime; only `6.12-beta` exists |
| Linux x86_64 | Snap | Planned. Nothing is built or tested yet; see [Snap](#snap) |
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
- Host file-manager integration is opt-in and uses two narrow writable
  directories; see [OS integration](os-integration.md#flatpak-and-snap). It
  still needs a test in Dolphin and Nautilus on a real desktop.
- The build needs `-DKETUPAVIEW_USE_RUNTIME_IMAGEFORMATS=ON` (image plugins
  come from the runtime and the manifest, not from CMake downloads) and, since
  the build has no `.git`, the commit in `KETUPAVIEW_SOURCE_COMMIT`.
  `-DKETUPAVIEW_FLATPAK_CODEC_EXTENSION=<id>//<branch>` names the runtime
  codec extension for the in-app hint. The manifest and build script live in
  the CI repository.

### Snap

Planned, not started. The points below are an assessment made on 2026-11-14
from how snaps work and from the existing builds; **none of it is tested**.

Approach:

- Base `core24` (Ubuntu 24.04) and strict confinement. The main AppImage is
  already built against Ubuntu 24.04 libraries and the official Qt 6.12 SDK,
  so the snap repacks that compiled tree with a `snap.yaml`, a launch wrapper
  and an interface list. No second dependency stack.
- Bundle our own Qt 6.12, as the AppImage does. Unlike the Flatpak, the snap
  then does not wait for a runtime. KDE's snap extension with a shared Qt is
  the alternative; whether it provides Qt 6.12 has not been checked.
- Classic confinement is not planned: it removes the file-access limits but
  needs a manual store approval an image viewer is unlikely to get.

Known work and limits:

- **Launch environment:** Qt plugin paths, fonts, icon themes and graphics
  inside confinement. A `core24` snap gets its GPU drivers from a separate
  content snap, not from the host, which affects OpenGL and video output.
  This is the part most likely to take longer than estimated.
- **File access** is narrower than the Flatpak's read-only host access:
  non-hidden files in the home directory, plus `/media`, `/run/media` and
  `/mnt` when the removable-media interface is connected. Files elsewhere
  arrive through the document portal and, without access to their real
  location, are shown alone without next/previous navigation (the
  [limitation described for Flatpak](os-integration.md#flatpak-and-snap)).
- **Host context menus** would need the `personal-files` interface, which
  requires store approval. Not planned: Preferences keeps reporting them as
  needing permission. *Open With* comes from the snap's own desktop entry.
- **CI testing:** installing a snap needs snapd and root, and snapd does not
  run in a plain Docker container. CI does not use `sudo` on the runner
  today. Open decision: a narrowly scoped `sudo snap install --dangerous`,
  a VM, or structural checks in CI with installed-snap tests by hand.
- **Distribution:** a `.snap` file can be side-loaded with `--dangerous` but
  does not update itself. The Snap Store needs a registered name and a
  request to auto-connect removable media.
- **Licence notices:** the same bundled libraries as the main AppImage, so
  the snap inherits that package's open notice work.

Rough effort:

| Step | Effort | Needs |
| --- | --- | --- |
| Prototype from the Ubuntu 24.04 build, side-loaded and tried by hand | 1–2 days | a machine with snapd (for example an Ubuntu VM) |
| CI job: build, provenance and structural checks | about 1 day | |
| Installed-snap tests in CI | about 1 day | the decision on snapd and root on the runner |
| Application changes | small | Snap detection and the document-portal path lookup exist |
| Store registration and interface requests | little work, weeks of waiting | a Snapcraft account |

Decide before starting: Snap Store or only a side-loadable test file, and
how installed snaps are tested.

### Microsoft Store

- Reuse the tested Windows deployment directory. The Store handles updates.
- Check how Store packaging interacts with the per-user *Open with* and
  context-menu registration in Preferences.

### macOS

- Needs a preset, native configure/build/test, bundle deployment of Qt and the
  KImageFormats plugins, and a `.dmg`. CMake already handles the macOS plugin
  suffixes and loader paths, but none of this has been verified.

## Video playback in packages

Playback uses Qt Multimedia's FFmpeg backend, so packages ship Qt's own
multimedia plugins and FFmpeg libraries; nothing multimedia-specific is built
from source.

- [x] **Windows:** `windeployqt` deploys Qt Multimedia, its `multimedia`
  plugins and Qt's LGPL FFmpeg DLLs; the packager checks the FFmpeg plugin's
  imports survive pruning.
- [ ] Pass native Windows playback and ZIP/installer smoke tests.
- [ ] **Linux AppImage:** provide Qt Multimedia and an LGPL FFmpeg in the
  Ubuntu 18.04 build environment, bundle them, and verify playback on X11 and
  Wayland. The packager already refuses an AppDir whose FFmpeg resolves from
  the host.
- [ ] Review Qt Multimedia and FFmpeg notices and corresponding source before
  enabling public video-enabled releases.

See [development](development.md#video-playback-qt-multimedia) and
[packaging](../packaging/README.md#video-playback-in-release-packages).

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
   - **AppImage**: see [AppImage self-update](#appimage-self-update).
4. Use HTTPS throughout. A checksum hosted next to the asset does not prove who
   published it, so unattended installation requires real signatures.

### AppImage self-update

Planned; nothing below is built. Today `packaging/linux/build-appimage.sh`
calls `appimagetool` without update information, no `.zsync` files are
published, and the application links no network code.

The work has three steps, each useful without the next:

1. **Standard update information.** Embed it with `appimagetool -u` and
   publish one `.zsync` file per AppImage, so AppImageUpdate, Gear Lever and
   AppImageLauncher can update KetupaView with delta downloads:

   | Package | Update information |
   | --- | --- |
   | AppImage | `gh-releases-zsync\|016soft\|KetupaView\|latest\|KetupaView-*-Linux-x86_64.AppImage.zsync` |
   | Legacy AppImage | `gh-releases-zsync\|016soft\|KetupaView\|latest\|KetupaView-*-Linux-x86_64-Legacy.AppImage.zsync` |

   The two patterns do not overlap, so each package updates to its own kind.
   `latest` skips drafts and prereleases.
2. **The checker** from step 1 of the plan above: notify and link to the
   download.
3. **One-click update inside the application.** Download the matching
   AppImage in full, verify it, replace the running file and offer to restart.
   Bundling `appimageupdatetool` for in-app delta downloads is not planned: it
   is a second toolchain to ship and license.

Constraints:

- **Create the `.zsync` file after the release rename.** It records the file
  name, and `scripts/publish-release.py` gives the packages their versioned
  names after the build. Generate it there (`zsyncmake`), or have CI build
  under the final name. Embedding the update information changes the AppImage
  bytes, so that happens in the build, before the release manifest is written.
- **Replace in place and keep the path.** Write the download next to
  `$APPIMAGE`, make it executable and `rename()` it over the old file; the
  running instance keeps its mounted image. Keeping the path keeps the
  [OS integration](os-integration.md) entries valid. The cost: a file named
  after one version then holds a newer one.
- **Not writable** (read-only location, another owner): report it and open
  the download page instead.
- **Networking is a new dependency.** Qt Network and a TLS backend must be
  deployed in both AppImages and listed in the third-party notices.
- **Never in Flatpak or Snap builds**; they update through their platform.
- **Trust.** The first version asks before every update and downloads over
  HTTPS from GitHub. Updating without asking waits for
  [signatures](#code-signing); AppImage's embedded GPG signature is the
  candidate, as AppImageUpdate already checks it.

Testing while the repository is private (anonymous requests for its releases
and assets get 404):

- Let an environment variable point the checker at another base URL, and serve
  a saved releases response and a test AppImage from a local HTTP server.
- Use a public throwaway repository with a few fake releases to exercise the
  real `gh-releases-zsync` path with AppImageUpdate.
- Once the repository is public no token is needed. Anonymous API access is
  limited to 60 requests per hour per address, which an infrequent check does
  not approach.

## Code signing

Releases are unsigned. Investigate free open-source signing (for example the
SignPath Foundation) before shipping any automatic installer execution.

## Windows 11 compact context menu

Show **View with KetupaView** in Windows 11's first-level Explorer menu as
well as under **Show more options**. This needs a signed sparse package, so it
waits for free open-source signing (above). See the
[Windows 11 context menu plan](windows11-context-menu.md).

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
