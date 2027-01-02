# Security policy

## Reporting a vulnerability

Please report security problems privately, not in a public issue:

1. Open the repository's **Security** tab on GitHub.
2. Choose **Report a vulnerability** (GitHub's private vulnerability
   reporting). Only the maintainers see the report.

Include, where you can:

- the KetupaView version and package (Windows installer or portable ZIP,
  AppImage, Flatpak, or a build from source) and the operating system;
- what an attacker can do, and the steps to reproduce it;
- the file that triggers it, if a crafted image or archive is involved
  (attach it to the private report, not anywhere public).

Please keep the details private until a fixed release is out, or until we
agree on a date. Reports get an answer in the advisory, and a fix comes as a
new release; tell us whether you want to be credited.

## Supported versions

Only the latest release gets security fixes. Update before reporting, if you
can: the Windows installer and the AppImage update themselves, the portable
ZIP is replaced by the new download, and the Flatpak shows the
commands that update it (see [updates](docs/user/updates.md)).

## What is in scope

- Opening a crafted image, archive or video: crashes, memory corruption, or
  reading or writing files other than the one opened.
- File names or paths that make the context-menu entries, scripts or desktop
  entries run something else ([Open with and context
  menus](docs/user/os-integration.md)).
- The update check and download ([updates](docs/user/updates.md)).
- The OS integration changing files or registry entries it does not own.

A problem in a bundled library (for example libarchive, libheif, LibRaw or
Qt) counts too: report it here, and to the library's own project if it is not
specific to KetupaView. [THIRD_PARTY.md](THIRD_PARTY.md) lists the bundled
libraries.

## Known limits

These are documented and not vulnerabilities on their own:

- Updates are checked against the release's SHA-256 checksums, but releases
  are **not signed yet**: the checksum proves the download matches the
  release, not who published it. Signed updates are planned.
- Windows builds are not code-signed yet, so SmartScreen may ask you to
  confirm before the first start.
