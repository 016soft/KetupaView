# Roadmap

For developers and the curious: work that is **not done yet**. When an item ships, move its facts into the
guide it belongs in and remove it from this page.

## Distribution channels

| Platform | Channel | Status |
| --- | --- | --- |
| Windows x64 | Inno Setup installer, portable ZIP | Shipped (unsigned) |
| Windows x64 | Microsoft Store | Planned |
| Linux x86_64 | AppImage and Legacy AppImage | Shipped (unsigned) |
| Linux x86_64 | Flatpak bundle on KDE's stable `6.11` runtime | Shipped as a release file; not on Flathub |
| Linux x86_64 | Flatpak repository or Flathub listing | Planned |
| Linux x86_64 | Snap | Planned, not started (no package exists yet) |
| Linux x86_64 | Distribution packages (e.g. AUR) | Not started; `cmake --install` provides the [package contract](../../packaging/linux/native/README.md) |
| macOS | `.dmg` disk image | Planned; no build, preset or test exists |

Keep the application identity and user settings unchanged across releases and
channels.

- **Flatpak updates:** the bundle does not update itself. Publishing to a
  signed Flatpak repository (or Flathub) would let `flatpak update` and the
  software centre update it; the app never replaces its own files there.
- **Snap:** strict confinement would allow home and removable media only, and
  host context menus would need a store-approved `personal-files` plug.
  Decide between the Snap Store and a side-loaded file, and how installed
  snaps are tested in CI, before starting.
- **Microsoft Store:** check how Store packaging interacts with the per-user
  *Open with* and context-menu registration in Preferences.
- **macOS:** needs a preset, native build and test, bundle deployment of Qt
  and the KImageFormats plugins, and a `.dmg`.

## Updates

The Windows installer and the AppImages update themselves; see
[self-update internals](self-update.md). Still open:

- **AppImage delta updates** for AppImageUpdate, Gear Lever and
  AppImageLauncher: embed update information with `appimagetool -u` and
  publish one `.zsync` file per AppImage.
- **Signatures:** the updater verifies the release's SHA-256, which proves
  integrity, not the publisher. Verify a signature before ever updating
  without asking.
- **Legacy AppImage on hosts without OpenSSL 3** (Ubuntu 18.04/20.04) cannot
  check for updates; bundling OpenSSL there needs a notice decision.

## Code signing

Releases are unsigned. The free option for an open-source project is the
SignPath Foundation, which expects public source and builds from public CI.
Signing would also allow Windows 11's compact Explorer menu entry, which needs
a signed sparse package; today the entry is under **Show more options**.

## Archive passwords for 7z and RAR

libarchive cannot decrypt 7z, RAR or CBR content. A different backend (for
example bit7z with the full 7-Zip engine) would be needed, and its licences
(MPL-2.0, LGPL, and unRAR's restrictions) must be compatible with GPL source
distribution before it can ship.

## Before a public release

- Licence notices and corresponding source for the shipped binaries,
  including Qt, Qt Multimedia and FFmpeg; see [THIRD_PARTY.md](../../THIRD_PARTY.md).
- Artwork rights for the owl icon; see [THIRD_PARTY.md](../../THIRD_PARTY.md#artwork-and-fixtures).
- Native install, upgrade and uninstall in both Windows installer scopes on
  disposable VMs, Windows Explorer context menus, and Dolphin/Nemo/Nautilus/Caja
  on real desktops. See the [OS integration test matrix](os-integration-test-matrix.md).
- Native-speaker review of the translations.
- HEIC/HEVC patent and redistribution review for the target territories.
- The application repository must be public for release downloads and update
  checks to work without a token.
