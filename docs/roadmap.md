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

The player is implemented and uses dynamic loading. The chosen distribution
model avoids building mpv or FFmpeg from source:

- [x] **Windows:** checksum-pinned upstream prebuilt `libmpv-2.dll` plus
  headers, DLL copied into the ZIP and installer, dependency closure verified
  by the Windows packager and video smoke checks.
- [x] **Linux:** compile with mpv headers; AppImage **does not** bundle
  `libmpv.so.2` or a codec stack. Users install a compatible system libmpv2
  package for video. Without it, images and archives keep working.
- [ ] Pass native Windows playback and ZIP/installer smoke tests with the
  selected upstream binary.
- [ ] Pass Ubuntu 18.04 no-libmpv image smoke tests and modern Linux
  system-libmpv decoding and OpenGL tests on both X11 and Wayland.
- [ ] Finish Windows binary license and corresponding-source audit before
  enabling public video-enabled releases.
- [ ] Document optional system-libmpv installation for supported distributions.

See [development](development.md#optional-video-playback-libmpv) and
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
