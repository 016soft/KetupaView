# Planned: Windows 11 compact context menu

**Status: planned, not implemented.** It is blocked on free, trusted code
signing. Today KetupaView's Explorer entry appears only under **Show more
options** on Windows 11 (see [OS integration](os-integration.md#windows)).

## Goal

- Show **View with KetupaView** in Windows 11's compact (first-level) File
  Explorer context menu.
- Keep the legacy entry under **Show more options** and on Windows 10.
- Keep the file groups and folders controlled by Preferences > OS integration.
- Add no large dependency, no PowerShell, and no prompt or admin step for the
  user.
- Use no paid or monthly certificate.

## Why it needs a signed package

Windows 11 builds the compact menu only from **package manifests**. An
`IExplorerCommand` registered through the registry still appears only under
**Show more options**. So the app needs package identity. The smallest form
is a *sparse package* ("packaged with external location"): an `.msix` that
holds just a manifest and a logo, and points to the existing KetupaView
folder.

Windows registers a package only if its signature chains to a trusted root:

| Signing | Registration without prompt or admin |
| --- | --- |
| Certificate from a trusted CA | Yes, per user |
| Self-signed | No: the certificate has to go into `LocalMachine\TrustedPeople` (admin) |
| Unsigned (`-AllowUnsigned`) or Developer Mode | No: needs admin or a developer setting |

Only the `.msix` must be signed. The exe and the DLL can stay unsigned.
Signing them too would also remove SmartScreen's "unknown publisher" warning.

### Signing options

- **SignPath Foundation**: free for OSI-licensed open-source projects. This
  is the only option that fits a free app. Their terms expect public source
  and signed builds from verifiable public CI, so it can only start after the
  app repository (and its release build) is public. Check their current terms
  when applying. Packages are published as *SignPath Foundation*.
- Azure Trusted Signing and commercial OV certificates are paid. They are
  rejected.

## Design (proven on a Windows 11 VM)

A proof of concept built with MSVC, and the sparse package registered per
user, on a Windows 11 VM. The certificate was self-signed and trusted
machine-wide for the test only. The menu appearance itself still needs a
manual check.

### `ketupaview_shell.dll`

A WRL `IExplorerCommand` (`src/platform/windows_shell/view_command.cpp`,
about 270 lines) with exports in a `.def` file. It has no Qt and uses the
static MSVC runtime, because Explorer loads it.

- **CLSID**: one fixed GUID, shared with the manifest.
- **`GetState`**: shows the entry only when this installation's classic verb
  exists for the item:
  - files: `HKCU\Software\Classes\SystemFileAssociations\.<ext>\shell\KetupaView.ViewWithKetupaView.*`;
  - folders: `Directory\shell\...`;
  - the verb's `KetupaViewOwner` must equal the `ketupaview.exe` beside the
    DLL (compared case-insensitively).

  So Preferences keeps controlling which file groups and folders get the
  entry, with no new settings.
- **`GetTitle`**: the verb's translated `MUIVerb`, falling back to
  "View with KetupaView".
- **`GetIcon`**: `ketupaview.exe,0`.
- **`Invoke`**: `CreateProcessW` with `"<exe>" -- "<first item>"`, then
  `AllowSetForegroundWindow`. This matches the classic verb's
  `MultiSelectModel=Player` and `%1`.

The DLL does a few registry reads per menu, never throws and does no other
work in Explorer's process.

### Sparse package manifest (`packaging/windows/shell/AppxManifest.xml.in`)

- Identity: `KetupaView.ShellIntegration`, x64, version `major.minor.patch.0`.
  `Publisher` must equal the signing certificate's subject.
- `uap10:AllowExternalContent`, `MinVersion` 10.0.22000.0 (Windows 11 21H2).
- Capabilities: `runFullTrust` and `unvirtualizedResources`.
- Application: `ketupaview.exe` with `uap10:TrustLevel="mediumIL"`,
  `uap10:RuntimeBehavior="win32App"` and `AppListEntry="none"`, so it adds no
  Start menu tile.
- `desktop4:FileExplorerContextMenus` with `desktop5:ItemType` `*` and
  `Directory`, both using verb `ViewWithKetupaView` and the CLSID.
- `com:SurrogateServer` with the class at `ketupaview_shell.dll`, threading
  model STA.

### Build (`cmake/KetupaViewWindowsShell.cmake`, Windows only)

- A `SHARED` target `ketupaview_shell`:
  - no prefix;
  - AUTOMOC, AUTOUIC and AUTORCC off;
  - links `shlwapi`, `ole32` and `runtimeobject`;
  - a dependency of `ketupaview`.
- A cache variable `KETUPAVIEW_SHELL_PUBLISHER` sets the publisher.
- Configures the manifest and copies the logo into `<build>/shell-package/`.
- When MakeAppx is found, runs `makeappx pack /o /nv` to make the unsigned
  `KetupaView.ShellIntegration.msix`. `/nv` is required because
  `ketupaview.exe` lives in the external location, not in the package.

## Remaining work

1. Make the repository and release CI public. Then apply to the SignPath
   Foundation and add a signing step for the `.msix` (and the exe and
   installer).
2. Build and ship the DLL and package only when a signed package is
   produced. Unsigned builds stay as they are today: legacy entry only.
3. Inno installer, per-user: register the signed package with its external
   location set to `{app}`. Use the packaging API
   (`PackageManager.AddPackageByUriAsync` with `ExternalLocationUri`) from a
   small helper or from KetupaView itself, not PowerShell. Remove the package
   on uninstall and re-register it on upgrade.
4. Decide on the portable ZIP. Either register from Preferences (same API,
   per user) or keep it legacy-only.
5. Avoid duplicates. Windows 11 may show both the packaged command and the
   legacy verb under **Show more options**. Check this, and if it happens,
   hide one with `LegacyDisable` or `ProgrammaticAccessOnly` without losing
   the Windows 10 entry.
6. Tests: unit-test the verb lookup against a temporary registry hive, never
   the live user's registry. Add the native Explorer checks to the
   [OS integration test matrix](os-integration-test-matrix.md):
   - compact menu;
   - **Show more options**;
   - folders;
   - a file type with its group turned off;
   - uninstall.
