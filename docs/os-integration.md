# Operating-system integration

KetupaView can show up as an **available** viewer for images, CBZ and CBR
(including HEIC/HEIF/HIF) without ever becoming the default app. Context-menu
actions are opt-in and removable. For verification status, see the
[test matrix](os-integration-test-matrix.md).

## Rules

- `packaging/integration/file-types.json` is the canonical catalog. It
  separates ordinary *Open with* MIME types from the extension and MIME groups
  used only for context menus. It is deliberately conservative and does not
  replace the decoder's runtime extension list.
- *Open with* covers images, CBZ and CBR. ZIP, 7z, RAR and folders are never
  general file associations; they are available only through context menus.
- KetupaView never writes defaults: no `UserChoice`, no `xdg-mime default`, no
  writes to `/usr`.
- **Preferences → OS Integration** shows the actual current state and stages
  changes until you press OK. There are three independent context groups:
  **Images, CBZ and CBR**; **ZIP, 7z and RAR**; **Folders**.
- Settings keys and the catalog group keys `imagesAndCbz` and `zipAnd7z` stay
  stable so upgrades keep working.

**Launch contract**: the command line accepts any number of paths but opens
only the first. Linux launchers use `%F` so a selection goes to one process.
A filename that starts with `-` must follow `--`. Nautilus rejects selections
that are remote only.

## Windows 10/11

- **Installer**: optional *Start Menu* and *Open with* tasks (both checked by
  default) for the chosen current-user or all-users scope. The installer owns
  its ProgIDs and `OpenWithProgids` entries, and the uninstaller removes them.
- **Portable**: Preferences can add or remove the same *Open with*
  registration for the current user, using ProgIDs derived from the
  executable path and `RegisteredApplications` capabilities. Moving the
  executable creates a new registration identity. Stale records are not
  removed silently.
- **Context menus**: per-user legacy verbs under `SystemFileAssociations` and
  `Directory\shell`, with `MultiSelectModel=Player` and `%1`, so Explorer starts
  one process with the first selected path. On Windows 11 they appear under
  **Show more options**. After updating a portable copy, turn a group off and on
  to refresh its command.

## Linux

- **Native install**: `cmake --install` installs a generated `ketupaview.desktop`
  (with `%F`, the conservative MIME list and `StartupWMClass=KetupaView`) and
  hicolor icons. The package owns them, and Preferences never overwrites them.
  See [native package notes](../packaging/linux/native/README.md).
- **AppImage opt-in**: creates a per-user `ketupaview-user-<launcher-hash>.desktop`
  and a matching hicolor icon set at all 11 sizes (16–1024). The entry sets
  `StartupWMClass=KetupaView`, which matches Qt/XCB's `WM_CLASS` class. Plasma
  needs both the matching class and a resolvable icon name, or it shows a
  question-mark taskbar icon. If `update-desktop-database` is installed, it
  refreshes the MIME cache. When an AppImage manager (Gear Lever,
  AppImageLauncher, appimaged or similar) already added this AppImage to the
  menu, Preferences shows *Added by another tool* with that entry's file name
  and does not add a second one. Such entries are recognised by their `Exec`
  or `TryExec` running this AppImage, not by their file names; hidden entries
  are ignored. An entry of KetupaView's own that already exists stays
  removable, and its row names the other entry.
- **Wayland app ID**: Wayland ignores `StartupWMClass` and matches a window to
  its desktop entry only by app ID, which Qt takes from
  `QGuiApplication::desktopFileName`. At startup the app sets it to the entry
  that represents the running copy: `com.ketupaview.KetupaView` in the Flatpak,
  `ketupaview-user-<launcher-hash>` while an AppImage's opt-in entry exists,
  the AppImage manager's entry name when one runs this AppImage, and
  `ketupaview` otherwise (the native entry and the AppImage's embedded one).
  Without it, Qt used the executable name, which is `AppRun` in an AppImage.
  Changing the AppImage opt-in updates it for new windows; the main window
  picks it up at the next start.
- **Dolphin / Nautilus**: Dolphin gets per-user Service Menu files filtered by
  MIME group. Nautilus gets a single script under **Scripts → View with
  KetupaView**. Nautilus cannot filter scripts by type, so the script is
  visible for every selection while any group is enabled. It passes the first
  local path to KetupaView with the hidden `--context-menu` option; KetupaView
  then checks the path's group (folder; ZIP, 7z or RAR; any other file counts
  as an image) and, when that group is turned off, explains it in a dialog
  with *Open anyway* and *Cancel* instead of failing silently. The script
  records its groups in a `# KetupaView context-menu groups:` line, which
  Preferences reads back; scripts written before that line still read
  correctly and are rewritten when a group is next saved. Labels use the interface language that was active when
  the files were generated.
- **Ownership**: files are written atomically below the user's XDG data
  directory, with a marker that holds a SHA-256 of the content and the
  executable identity (a hash of the launcher path, or of the Flatpak
  application ID). Files that were edited or are not KetupaView files are
  reported as conflicts and left alone. Removal only deletes unchanged files
  that KetupaView owns.
- **Several installations**: the context-menu files have fixed names, so one
  installation at a time owns the whole set; every AppImage path, and the
  Flatpak, counts as a separate installation. Another installation's
  unchanged entries are shown as *Used by another installation*, naming the
  AppImage path or the Flatpak it opens (*Repair needed* when that launcher
  no longer exists). Enabling or changing any context-menu entry there moves
  the whole set to the current installation, keeping which entries are
  enabled; until then the other installation's entries are left alone.
  "Open With" entries are per installation and coexist.

## Flatpak and Snap

The Flatpak (application ID `com.ketupaview.KetupaView`) is released as a
bundle; there is no Snap yet. Inside the Flatpak:

- **Open With** is reported as *Managed by package*: Flatpak exports the
  desktop entry and icons, and KetupaView cannot change it.
- **Context menus** stay opt-in. The Dolphin service menus and the Nautilus
  script are written to the host's `~/.local/share` (the sandbox's own
  `XDG_DATA_HOME` is private to the app), and they start
  `flatpak run --file-forwarding com.ketupaview.KetupaView` instead of a path
  inside the sandbox. They use the exported application icon; no icon files
  are written. Ownership is tied to the application ID, not to the install
  path, which changes with every update.
- **Opened files**: a file manager hands a Flatpak a document-portal path
  (`/run/user/<uid>/doc/<id>/<name>`) that has no sibling files. KetupaView
  opens the real host path the portal records instead
  (`src/platform/document_portal_path.cpp`), so the folder can be browsed.
  This needs the package's read-only host access.
- **Known limitation:** the portal records the real path only since
  xdg-desktop-portal 1.19.0 (first stable series: 1.20). On a host with an
  older portal, such as Ubuntu 22.04 (1.14) or 24.04 (1.18), a file opened
  from the file manager is shown alone, without next/previous navigation.
  The portal file chooser has the same problem, so on such hosts the Flatpak's
  Open file/folder commands use Qt's built-in file dialog instead, which
  browses the host through the read-only host access and passes the real
  path. KetupaView detects this once by calling the Documents portal's
  `GetHostPaths` (added in 1.19.0), and logs the answer
  ("Document portal reports host paths"). Starting
  `flatpak run com.ketupaview.KetupaView /path/to/image.jpg` from a terminal
  also passes the real path.
- **File picker preference (Linux only):** Preferences → OS Integration →
  File picker chooses the dialog for Open file and Open folder, stored as
  `General/filePicker`:
  - `automatic` (default): the built-in dialog only in a Flatpak whose portal
    cannot report host paths, otherwise the system dialog. The page states
    which one Automatic uses on this system.
  - `system`: always the system (portal or desktop) dialog, accepting that an
    older portal opens the chosen file without its neighbours.
  - `built-in`: always Qt's built-in dialog, which shows only the filter names
    so that it fits on screen.

  Other systems always use the native dialog and do not show the choice.
- **Video codecs**: H.264 and HEVC come from the runtime's codec extension
  (`org.freedesktop.Platform.codecs-extra//25.08-extra` for the KDE 6.11
  runtime), which Flatpak installs together with the runtime. If it was
  removed later (for example by `flatpak uninstall --unused`), a failing
  video's error ends with the command that installs it again
  (`src/video/flatpak_codec_hint.cpp`).
- The package needs write access to exactly `xdg-data/kio/servicemenus` and
  `xdg-data/nautilus/scripts`. Flatpak does not remove these host files on
  uninstall; disable the groups in Preferences first.

There is no Snap yet (see the [roadmap](roadmap.md#distribution-channels)).
The code already detects one: inside a Snap, Preferences reports host
integration as needing permission instead of asking for broad access.

## Repair and removal

- If a registration is partial, or a new version changed the generated files
  (icons, `StartupWMClass`, the Explorer command), turn the group off and on
  again. Known older icon layouts are upgraded automatically.
- Remove per-user context actions in Preferences before uninstalling, while the
  app is still available. The package manager or uninstaller removes package
  metadata.
- Do not hand-edit generated files to get around ownership protection.

## Developer notes

- The shell integration backend (`src/platform/os_integration/`) must not
  depend on `MainWindow` or on decoder internals.
- Each platform backend stays in a single file, even above 600 lines. The
  file holds the complete inspect/apply/ownership transaction and its test
  adapter, and splitting it would scatter the safety checks across modules.
  Revisit this before adding another backend.
- Automated tests use temporary XDG roots and an INI-backed registry adapter.
  They must never write the live registry, default apps or desktop
  directories.
- KDE Service Menus use `Type=Service`, which `desktop-file-validate` rejects.
  Tests check their structure directly. The validator is used only on
  Application entries.
- Validation entry points: `scripts/check-os-integration-metadata.py` (catalog,
  generated desktop entry and Inno list parity), `ketupaview_os_integration_tests`,
  `ketupaview_startup_integration_tests`, and `cmake --install` into a temporary
  prefix.

References: [Dolphin Service Menus](https://develop.kde.org/docs/apps/dolphin/service-menus/),
[Nautilus scripts](https://help.gnome.org/gnome-help/nautilus-behavior.html),
[Flatpak sandbox permissions](https://docs.flatpak.org/en/latest/sandbox-permissions.html),
[Snap personal-files](https://snapcraft.io/docs/reference/interfaces/personal-files-interface/).
