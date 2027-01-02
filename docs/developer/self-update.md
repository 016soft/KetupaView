# Self-update internals

For developers: how the Windows installer and the AppImages find, download,
verify and apply a release, and how to test it. The user view is in
[updates](../user/updates.md).

The Windows installer and the release AppImages update themselves from the
newest published release of `016soft/KetupaView`. The Flatpak shows the
commands that update it. Other packages check too, but only point at the
[download page](https://ketupaview.com/en/download/).

| Package | Checks | Installs |
| --- | --- | --- |
| Windows installer | Daily (optional) and **Help → Check for updates** | Runs the new installer silently, restarts KetupaView |
| AppImage, Legacy AppImage | Daily (optional) and the menu | Replaces its own file, restarts KetupaView |
| Flatpak | Daily (optional) and the menu | No: shows the commands to run in a terminal |
| Portable ZIP, native builds | The menu only | No: opens the download page |

When it checks, **Skip this version** and the preference
(`updates/checkAutomatically`) are described for users in
[updates](../user/updates.md). The offer shows the part of the release notes
above `<!-- build-info -->`.

The code is in `src/update/`; `UpdateController` is the entry point.

## How a release is found

- `GET https://api.github.com/repos/016soft/KetupaView/releases/latest`:
  GitHub's newest published release, never a draft or prerelease. Its tag
  must be `vMAJOR.MINOR.PATCH` and newer than the running version.
- The package is the release file with the name
  [`publish-release.py`](../../scripts/publish-release.py) gives it
  (`KetupaView-<version>-Windows-x64-Setup.exe`,
  `KetupaView-<version>-Linux-x86_64.AppImage`,
  `KetupaView-<version>-Linux-x86_64-Legacy.AppImage`,
  `KetupaView-<version>-Linux-x86_64.flatpak`). Rename them in both
  places together. A release without the file for this package is reported as
  newer but cannot be installed (download page instead).
- The download must match `SHA256SUMS.txt` of the release and GitHub's own
  digest of the file; both, when both exist, at least one. Its size must match
  too. Any mismatch deletes the download.
- Only HTTPS is used (plain HTTP only from a loopback address, for testing).

The checksum proves the file is the one in the release, not who published
it: releases are not signed yet ([roadmap](roadmap.md#code-signing)).

## Which package am I?

- **Windows installer:** `HKCU` or `HKLM\Software\KetupaView\Installations\Installed`
  `InstallPath`, written by the installer, names the folder of the running
  `ketupaview.exe`. HKLM means an all-users installation, so the update runs
  the installer with `/ALLUSERS` and Windows asks for administrator
  permission; otherwise `/CURRENTUSER`, without a prompt. A portable copy has
  no such entry.
- **AppImage:** `$APPIMAGE` is set and the AppDir contains
  `usr/share/ketupaview/self-update.json`:
  `{"schema_version": 1, "package": "linux-appimage"}` or
  `"linux-appimage-legacy"`. `packaging/linux/build-appimage.sh` writes it
  (`--update-package`, default `linux-appimage`, `none` to leave it out); the
  CI repository's Legacy packager writes the Legacy one. The file is looked up
  from the real executable, because AppRun starts the `AppRun.wrapped` link and
  Qt reports that link as the application path. Without the file an
  AppImage never replaces itself, and a Legacy AppImage only ever updates to
  the Legacy file.
- **Flatpak:** `FLATPAK_ID` is set and `/.flatpak-info` names
  `com.ketupaview.KetupaView`. An `app-path` below `/var/lib/flatpak/` means
  the system installation, so the commands use `--system`; otherwise `--user`.

## Applying the update, and what happens when it fails

**Windows.** The installer is downloaded to `%TEMP%\KetupaView-update\` and
started with:

```text
/SILENT /SP- /SUPPRESSMSGBOXES /CLOSEAPPLICATIONS /NORESTART /CURRENTUSER|/ALLUSERS
/LOG=<...>\KetupaView-update.log /KETUPAVIEWUPDATE=1 /KETUPAVIEWRELAUNCH=<ketupaview.exe>
```

1. KetupaView lets go of the installer's `AppMutex` and instead holds
   `Local\KetupaView.SelfUpdate.<AppId>` until it has exited. If another
   KetupaView window is still running it stops here and asks to close it.
2. KetupaView records the pending update in its settings, starts the
   installer and closes.
3. The installer (`ketupaview.iss`, `InitializeSetup`) waits up to 60 seconds
   for the self-update mutex to disappear, then installs as usual, keeping
   the previous folder, language and tasks.
4. When the setup ends, **successfully or not** (error, cancel), it starts
   `ketupaview.exe` again as the user who started the update
   (`DeinitializeSetup`).
5. That start compares its version with the pending record. New version: a
   short "updated" notification; the installer and log are deleted. Still the
   old version: **Update not completed**, with the installer log, **Run
   installer** (the same installer with its normal wizard) and the download
   page. Inno Setup rolls back a failed installation itself.

If the user refuses the administrator prompt, nothing restarts KetupaView;
the next start reports the update as not completed.

**AppImage.** The new file is downloaded beside the running one as
`.KetupaView-<version>-Linux-x86_64.AppImage.part`, made executable and run
with `--version` (with the AppImage environment of the running copy removed).
Only if it prints `KetupaView <version>` is it renamed over the old file
(`rename(2)`: atomic, same folder). Any failure before that removes the
download and leaves the old AppImage untouched. The running copy keeps its
mounted image; after KetupaView has closed and saved its state, the new file
is started. The path does not change, so desktop entries keep working, even
if the file name names the old version. A folder or file the user cannot
write (for example `/opt`) is reported with the download page instead.

**Flatpak.** The sandbox cannot run `flatpak install` on the host, and the
bundle has no repository for `flatpak update`, so `flatpak_update_dialog.cpp`
shows a command that downloads the bundle with `curl`, installs it over the
current version and deletes the download. `flatpak install` refuses a bundle
URL, hence the separate download. The command is built only from the version
number, never from text in the release feed, because users paste it into a
shell. KetupaView does not check the SHA-256 here; the download relies on
HTTPS. The manifest's `--share=network` exists only for the check.

The AppImages load `libssl.so.3` from the host for HTTPS (Qt's OpenSSL TLS
plugin is bundled, OpenSSL is not). On a host without OpenSSL 3, such as
Ubuntu 18.04 or 20.04 with the Legacy AppImage, the check reports that secure
connections are unavailable. Windows uses its own TLS (Schannel).

## Testing an update

The repository is public, so a build with an older version number than the
newest release updates to it without any setup. Two environment variables
cover the other cases, such as a private fork (GitHub answers 404 to anonymous
requests, reported as "No published release was found"); neither is stored
anywhere:

| Variable | Effect |
| --- | --- |
| `KETUPAVIEW_UPDATE_GITHUB_TOKEN` | A GitHub token sent to the API host only (never across GitHub's download redirects). With it, files are downloaded through the API. A fine-grained token limited to `016soft/KetupaView` with **Contents: read-only** is enough. |
| `KETUPAVIEW_UPDATE_FEED_URL` | Another "latest release" URL, for example a local test feed. |

**A specific version.** `--force-update <version>` installs exactly that
release after the start, without asking, even if it is older or the same:

```sh
./KetupaView-0.1.2-Linux-x86_64.AppImage --force-update 0.1.1
```

- It works in the packages that update themselves; the Flatpak shows the
  commands for that version. Other packages report that they cannot update.
- It also finds releases marked as prerelease, which the normal check never
  offers, so a version can be tested before it becomes `latest`.
- A version that is not released, or has no file for this package, is
  reported and nothing changes. The checksum is verified as always.
- On Windows use the installed `ketupaview.exe`. Going back keeps the settings
  file, and files that only the newer version had stay in the folder.
- Versions up to 0.1.1 do not have the option, and the 0.1.1 AppImages cannot
  update themselves at all: after going back to one, start the newer AppImage
  by hand.

**Against a real release.** Publish a release with `publish-release.py` (a
real, non-draft release is required: `latest` never returns drafts), install
an older version, and start it with the token:

```powershell
$env:KETUPAVIEW_UPDATE_GITHUB_TOKEN = '<token>'; & "$env:LOCALAPPDATA\Programs\KetupaView\ketupaview.exe"
```

```sh
KETUPAVIEW_UPDATE_GITHUB_TOKEN=<token> ./KetupaView-0.1.0-Linux-x86_64.AppImage
```

**Without any release**, from a local feed. Take two CI builds of different
versions (`ci-run-*` prereleases of KetupaView-CI), install or run the older
one and serve the newer one:

```sh
python3 scripts/serve-update-feed.py --version 0.2.0 \
    --windows-installer KetupaView-Setup.exe --linux-appimage KetupaView-x86_64.AppImage
KETUPAVIEW_UPDATE_FEED_URL=http://127.0.0.1:8765/latest ./KetupaView-0.1.0.AppImage
```

The served files must really be version `--version`. For Windows run the
feed on the Windows machine (it listens on 127.0.0.1 only). `--bad-checksum`
publishes a wrong `SHA256SUMS.txt` to see the refusal.

## Release-candidate checks

Manual checks:

- Windows per-user and all-users installations: update, restart, Start menu
  and desktop shortcuts and *Open with* entries kept; the portable ZIP only
  opens the download page.
- Windows failure path: cancel the installer's progress window; KetupaView
  restarts and reports the update as not completed; **Run installer** works.
- Flatpak, user and system installation: the check finds the release, the
  copied commands install it, and the restarted KetupaView is the new version.
- AppImage in a writable and a read-only folder; Legacy AppImage updates to
  the Legacy file.

## Tests

Automated tests: `ketupaview_update_release_tests` (release JSON, versions,
names, checksums, markers, installer arguments),
`ketupaview_update_transfer_tests` (downloads from local servers, the token
never crossing a redirect, the AppImage swap) and, on Linux,
`ketupaview_update_controller_tests` (the whole flow with its dialogs). The
installer script's self-update code is only exercised by a real update.
