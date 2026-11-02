# KetupaView release and update plan

**Status:** Windows ZIP, Inno Setup, and Linux AppImage packaging are available
in KetupaView-CI. Manual draft-release preparation and shared application
versioning are described in [`docs/releasing.md`](docs/releasing.md). The
automatic update mechanisms and Flatpak distribution below remain planned.

## Current OS-integration implementation status

The application now has an opt-in per-user Windows portable registration
backend, an Inno Setup installer for package-managed image/CBZ Open With
metadata, native Linux CMake install metadata, and optional per-user Dolphin,
Nautilus, and AppImage Open With files. CI builds the Inno installer from the
tested portable package; native installation and upgrade acceptance remain
separate checks. There is no Flatpak manifest until the stable application ID is
approved, and no Snap package is shipped. See
[`docs/os-integration-test-matrix.md`](docs/os-integration-test-matrix.md) for
the exact verification limits. This does not change the planned update/release
mechanisms below.

## Release formats

| Platform | Distribution | Installation | Update approach |
| --- | --- | --- | --- |
| Windows x64 | **Inno Setup** installer (`*-setup.exe`) | Choose **current user** (default, no admin rights) or **all users** (UAC); allow custom directory | KetupaView checks **GitHub Releases** and offers to download/run the newer installer |
| Windows x64 | Existing portable ZIP (retain) | Extract and run | Manual download from GitHub Releases initially |
| Linux x86_64 | **Flatpak** | Prefer `.flatpakref` linked to a self-hosted repository; optional `.flatpak` bundle | Flatpak remote supplies updates through `flatpak update` and compatible software centers |
| Linux x86_64 | **AppImage** | Download, mark executable, run | GitHub Releases-based update check; later support in-app update using AppImageUpdate and `.zsync` |

Keep the **same application identity and user settings** across releases. Retain the existing Windows and Linux release builds, runtime dependencies, tests, and packaging requirements in `AGENTS.md` and `packaging/README.md`.

## Windows: Inno Setup and GitHub updates

- Package the **existing tested Windows deployment directory** (Qt, libarchive, WebP, runtimes) using Inno Setup rather than creating a second dependency-bundling process.
- Use a stable Inno Setup `AppId` so later versions upgrade the same installation. Default per-user directory: `%LOCALAPPDATA%\Programs\KetupaView`; all-users directory: `%ProgramFiles%\KetupaView`. Preserve the selected installation scope and location when upgrading.
- **First release:** add **Help → Check for Updates** (or equivalent) and optionally a configurable periodic check using the latest **stable** GitHub Release. Show version, release notes, and an explicit download/install choice.
- **Later:** download the matching installer, verify its integrity/authenticity, prompt the user, close KetupaView, and launch the installer. Per-machine updates normally require UAC; never silently elevate or force installation.
- Initial installers may be **unsigned**. Investigate free open-source signing (e.g., SignPath Foundation) later. Avoid unattended execution of downloaded installers until a trustworthy verification/signing scheme is in place.

## Linux: Flatpak updates

- Build the Flatpak and publish it to a **GPG-signed OSTree Flatpak repository** hosted separately from Flathub; GitHub Pages is a possible starting host, subject to storage/bandwidth limits.
- Provide `KetupaView.flatpakref` for easy installation. It can configure the application remote during installation (with user confirmation when necessary); no separate manual `remote-add` step should be required.
- Optionally provide a standalone `.flatpak` bundle built with **`--repo-url`** and **`--gpg-keys`** pointing to the same repository, so bundle installations can also configure future updates. A plain `.flatpak` file without a configured app remote **does not update itself**.
- Publish each new stable version to the same Flatpak application ID/branch. Updates are handled by `flatpak update` or software-center update settings—not by KetupaView replacing its own Flatpak files.
- Automate repository export, GPG signing, static deltas (if worthwhile), and hosting updates once the manual process is verified. Keep the private GPG key protected.

## Linux: AppImage updates via GitHub Releases

- Continue publishing a versioned `.AppImage` to GitHub Releases.
- **First release:** offer the same in-app GitHub Release version check used on Windows. Initially open the release/download page when the user chooses to update.
- **Preferred later update mechanism:** embed AppImage update information (`gh-releases-zsync|OWNER|REPO|latest|MATCHING-*.AppImage.zsync`) at build time and upload the **matching `.AppImage.zsync`** beside every AppImage. Use **AppImageUpdate / `appimageupdatetool`** (or its library) for efficient differential updates.
- KetupaView can expose **Update now** by invoking a packaged updater/helper, rather than attempting to overwrite its own running executable. Ask for confirmation, verify the downloaded result, preserve a safe fallback, and restart only after a successful update.
- AppImage update may require the original file to be writable. If it is in a protected location (e.g., `/opt`) or was moved/renamed in a way that prevents updating, report the limitation and offer a manual download instead. Do not silently request root access.
- Prefer a proven AppImage updater over writing custom executable-replacement logic from scratch.

## Common update UX and security

- Add **Check for Updates** and an optional, infrequent background **check for updates** setting; default to **notify and ask**, not forced downloads or installations.
- Use the public GitHub Releases API for stable-version and release-note checks; avoid checking on every launch and handle offline/rate-limit errors gracefully.
- Keep checking separate from installation: **Windows installer/AppImage** may offer in-app updates; **Flatpak** delegates installation to Flatpak/the user's software center; **portable ZIP** remains manual initially.
- Use HTTPS and verify expected release assets. SHA-256 checks are useful for integrity; for unattended installation, require trustworthy publisher signatures or signed update metadata (checksums hosted beside an asset alone do not authenticate the publisher).
- Provide clear failure recovery and avoid deleting a working version until an update has been validated.

## Suggested implementation order

1. **Packaging:** retain Windows ZIP + Linux AppImage; add Windows Inno Setup installer and Linux Flatpak builds, with per-user/all-users installer tests.
2. **Publishing:** establish a signed self-hosted Flatpak repository and `.flatpakref`; publish all downloadable artifacts as GitHub Release assets. Test Flatpak updates between two versions.
3. **Update notifications:** implement a small GitHub Releases update checker in KetupaView for Windows installer and AppImage distributions; leave Flatpak to the system updater.
4. **Optional one-click updating:** integrate signed/verified Windows installer downloads and AppImageUpdate/`.zsync`, with confirmation, error handling, and restart support. Add Windows code signing when feasible.
5. **Automation:** keep the build and release workflows manual-only on `main` for now. Consider enabling automatic CI or release triggers only after the manual workflows pass reliably on supported build environments.

**Release acceptance:** build and run all applicable CTests; verify installer installation/upgrades/uninstall in *both* Windows scopes, Flatpak remote install + upgrade, and AppImage download + update (including writable and read-only locations). Report unverified environments honestly; never claim automatic updates are available until tested end-to-end.

## References

- [Inno Setup installation-mode choices](https://jrsoftware.org/ishelp/topic_setup_privilegesrequiredoverridesallowed.htm)
- [Flatpak repositories and `.flatpakref`](https://docs.flatpak.org/en/latest/repositories.html)
- [Flatpak single-file bundles](https://docs.flatpak.org/en/latest/single-file-bundles.html)
- [AppImage update mechanisms](https://docs.appimage.org/packaging-guide/optional/updates.html)
- [GitHub REST API: releases](https://docs.github.com/en/rest/releases/releases)
