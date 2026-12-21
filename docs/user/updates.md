# Updates

For users: which KetupaView packages update themselves, how to turn the check
off, and what happens when an update fails. How it works inside is in
[self-update internals](../developer/self-update.md).

## Which packages update themselves

| Package | Checks | Installs |
| --- | --- | --- |
| Windows installer | Daily (optional) and **Help → Check for updates** | Runs the new installer silently, restarts KetupaView |
| AppImage, Legacy AppImage | Daily (optional) and the menu | Replaces its own file, restarts KetupaView |
| Portable ZIP, Flatpak, native builds | The menu only | No: opens the [download page](https://ketupaview.com/en/download/) |

Updates come from the newest published release of `016soft/KetupaView`.

## How the check works for you

- Nothing is downloaded or installed until you choose **Install and
  restart**.
- The offer shows the release notes. **Skip this version** silences the
  automatic check for that version.
- The automatic check runs 20 seconds after a start, at most once a day.
- Turn it off in **Preferences → General → Check for updates
  automatically**, or with the same checkbox in the update dialogs
  (`updates/checkAutomatically` in the settings file).
- The option appears only in packages that update themselves; the others
  never check on their own.
- The download is checked against the release's SHA-256 checksums. This proves
  the file is the one in the release, not who published it: releases are not
  signed yet.

## Windows installer

- An all-users installation asks for administrator permission when it
  updates; a current-user installation does not.
- Close any other KetupaView window first; the update stops and asks you to
  close it.
- If the update fails or is cancelled, KetupaView restarts and shows **Update
  not completed**, with the installer log, **Run installer** (the normal
  installer wizard) and the download page.
- If you refuse the administrator prompt, nothing restarts KetupaView; the
  next start reports the update as not completed.

## AppImage

- The AppImage needs write access to its file and its folder. In a folder
  you cannot write to (for example `/opt`), KetupaView shows the download page
  instead.
- The old file is replaced only after the new one has been checked; any
  failure leaves the old AppImage untouched.
- The path does not change, so desktop entries keep working, even if the
  file name names the old version.
- A Legacy AppImage only ever updates to the Legacy file.
- The AppImages use the system's OpenSSL 3 (`libssl.so.3`) for HTTPS. On a
  host without it, such as Ubuntu 18.04 or 20.04 with the Legacy AppImage, the
  check reports that secure connections are unavailable.

## Flatpak

The Flatpak bundle does not update itself: install a newer release the same
way you installed it (see [installation](installation.md#linux)).
