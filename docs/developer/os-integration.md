# OS integration internals

For developers: the rules, file layout and ownership model behind *Open with*
and context menus, and how to change them safely. The user view is in
[Open with and context menus](../user/os-integration.md); verification status
is in the [test matrix](os-integration-test-matrix.md).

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
  changes until OK.
- Settings keys and the catalog group keys `imagesAndCbz` and `zipAnd7z` stay
  stable so upgrades keep working.

**Launch contract:** the command line accepts any number of paths but opens
only the first. Linux launchers use `%F` so a selection goes to one process.
Every generated Linux command puts `--` before the paths (`Exec=ketupaview --
%F` in the installed and AppImage desktop entries, `-- %F` in the Dolphin and
Nemo menus, `-- "$selected"` in the scripts), so a file name that starts with
`-` is never read as an option; `QCommandLineParser` treats everything after
`--` as positional on every platform. `scripts/check-os-integration-metadata.py`
enforces the form for the installed entry. Flatpak's export rewrites it to
`flatpak run … --file-forwarding com.ketupaview.KetupaView -- @@ %F @@`, the
same form the Flatpak context menus use. The scripts reject selections that
are remote only.

## Windows

- **Installer:** owns its ProgIDs and `OpenWithProgids` entries for the chosen
  current-user or all-users scope; the uninstaller removes them.
- **Portable:** Preferences adds or removes the same *Open with* registration
  for the current user, using ProgIDs derived from the executable path and
  `RegisteredApplications` capabilities. Moving the executable creates a new
  registration identity. Stale records are not removed silently.
- **Context menus:** per-user legacy verbs under `SystemFileAssociations` and
  `Directory\shell`, with `MultiSelectModel=Player` and `%1`, so Explorer
  starts one process with the first selected path.

## Linux

- **Native install:** `cmake --install` installs a generated
  `ketupaview.desktop` (with `%F`, the conservative MIME list and
  `StartupWMClass=KetupaView`) and hicolor icons. The package owns them, and
  Preferences never overwrites them. See the
  [native package notes](../../packaging/linux/native/README.md).
- **AppImage opt-in:** creates a per-user
  `ketupaview-user-<launcher-hash>.desktop` and a matching hicolor icon set at
  all 11 sizes (16–1024). The entry sets `StartupWMClass=KetupaView`, which
  matches Qt/XCB's `WM_CLASS` class. Plasma needs both the matching class and
  a resolvable icon name, or it shows a question-mark taskbar icon. If
  `update-desktop-database` is installed, it refreshes the MIME cache.
- **AppImage managers:** when Gear Lever, AppImageLauncher, appimaged or a
  similar tool already added this AppImage to the menu, Preferences shows
  *Added by another tool* with that entry's file name and adds no second one.
  Such entries are found by their `Exec` or `TryExec` running this AppImage,
  not by file name; hidden entries are ignored. KetupaView's own entry, if it
  already exists, stays removable and its row names the other entry
  (`linux_external_entries.cpp`).
- **Wayland app ID:** Wayland ignores `StartupWMClass` and matches a window to
  its desktop entry only by app ID (`QGuiApplication::desktopFileName`). At
  startup the app sets it to the entry of the running copy:
  `com.ketupaview.KetupaView` in the Flatpak, `ketupaview-user-<launcher-hash>`
  while an AppImage's opt-in entry exists, the AppImage manager's entry name
  when one runs this AppImage, and `ketupaview` otherwise. Without it Qt used
  the executable name, `AppRun` in an AppImage. A change of the AppImage
  opt-in applies to new windows; the main window picks it up at next start.
- **Context menus, four file managers** (`linux_context_menu_set.cpp` owns
  the set; it is written for all four whenever a group is on, without
  detecting which are installed):

  | File manager | File | Filter |
  | --- | --- | --- |
  | Dolphin (KDE) | `$XDG_DATA_HOME/kio/servicemenus/ketupaview-<group>.desktop`, executable | `MimeType=` per group |
  | Nemo (Cinnamon) | `$XDG_DATA_HOME/nemo/actions/ketupaview-<group>.nemo_action` | `Mimetypes=` per group; folders `Extensions=dir;` |
  | Nautilus (GNOME) | `$XDG_DATA_HOME/nautilus/scripts/<View with KetupaView>`, executable | none (one script for all groups) |
  | Caja (MATE) | `$XDG_CONFIG_HOME/caja/scripts/<View with KetupaView>`, executable | none (one script for all groups) |

  `<group>` is `images-cbz`, `zip-7z` or `folders`; the script name is the
  menu label in the system language. Dolphin and Nemo files come from
  `linux_file_manager_actions.cpp`, the scripts from
  `linux_context_scripts.cpp`.
- **Dolphin details:** KIO reads `kio/servicemenus` since KF 5.85 and in KF6,
  and runs a menu there only when it is executable. `X-KDE-ServiceTypes=
  KonqPopupMenu/Plugin` is ignored there but kept: KF5 before 5.85 lists only
  files that declare it, in `kservices5/ServiceMenus`, so the same file works
  if copied there. KetupaView does not write that legacy folder, so Dolphin
  on KF5 < 5.85 (Kubuntu 20.04 and older) shows no entry.
- **Nemo details:** keys from Nemo's `sample.nemo_action` (`Name` with
  translations, `Exec`, `Icon-Name`, `Selection=notnone`,
  `Mimetypes`/`Extensions`). Nemo reads `Exec` as a key-file string,
  replaces `%F` with shell-escaped paths (`%%` with `%`) and splits it with
  `g_shell_parse_argv`, so the launcher is single-quoted, not
  Desktop-Entry-quoted.
- **Scripts:** Nautilus and Caja show a script for every selection. It
  passes the first local path (`NAUTILUS_SCRIPT_SELECTED_FILE_PATHS` or
  `CAJA_SCRIPT_SELECTED_FILE_PATHS`, else the first argument) to KetupaView
  with the hidden `--context-menu` option; KetupaView checks the path's group
  (folder; ZIP, 7z or RAR; any other file counts as an image) and, when that
  group is off, explains it in a dialog with *Open anyway* and *Cancel*. The
  script records its groups in a `# KetupaView context-menu groups:` line
  that Preferences reads back; older scripts still read correctly and are
  rewritten at the next save. `#!/bin/sh` is the first line and the ownership
  header the second, so the script also runs when started directly. Scripts
  written before, with the header first, are still recognised; they get the
  new layout when they are next rewritten.
- **State and repair:** a group is enabled when any of its four entries
  exists and *Repair needed* (naming the missing file managers) when only
  some do, as after an upgrade from a version without Nemo and Caja. Any
  context-menu save writes the missing entries of every enabled group.
- **Exec quoting:** Desktop Entry `Exec` arguments are escaped for the
  quoted argument (`\"`, `` \` ``, `\$`, `\\`, `%%`) and then for the key
  file (each backslash doubled), as the specification requires; GLib refuses
  a value with a bare `\$`. Launcher paths read back from older files still
  parse.
- **Ownership:** files are written atomically below the user's XDG data
  directory (Caja: config directory), with a marker that holds a SHA-256 of the content and the
  executable identity (a hash of the launcher path, or of the Flatpak
  application ID). Edited or foreign files are reported as conflicts and left
  alone. Removal only deletes unchanged files that KetupaView owns.
- **Several installations:** the context-menu files have fixed names, so one
  installation at a time owns the whole set. Enabling or changing any
  context-menu entry moves the whole set to the current installation, keeping
  which entries are enabled; until then the other installation's entries are
  left alone.

## Flatpak

Application ID `com.ketupaview.KetupaView`, released as a bundle.

- **Open With** is reported as *Managed by package*: Flatpak exports the
  desktop entry and icons, and KetupaView cannot change it.
- **Context menus:** the Dolphin service menus, Nemo actions and the
  Nautilus script are written to the host's `~/.local/share`, the Caja script
  to the host's `~/.config` (the sandbox's own XDG directories are private to
  the app). They start
  `flatpak run --file-forwarding com.ketupaview.KetupaView` instead of a path
  inside the sandbox and use the exported application icon; no icon files are
  written. Ownership is tied to the application ID, not to the install path,
  which changes with every update.
- **Permissions:** write access to exactly `xdg-data/kio/servicemenus`,
  `xdg-data/nautilus/scripts`, `xdg-data/nemo/actions` and
  `xdg-config/caja/scripts`, plus read-only host access. Like
  `XDG_DATA_HOME`, the sandbox's `XDG_CONFIG_HOME` is private, so Caja's
  script goes to the host's `~/.config`.
- **Opened files:** a file manager hands a Flatpak a document-portal path
  (`/run/user/<uid>/doc/<id>/<name>`) that has no sibling files. KetupaView
  opens the real host path the portal records instead
  (`src/platform/document_portal_path.cpp`), so the folder can be browsed.
  This needs the read-only host access.
- **Portal versions:** the portal records the real path only since
  xdg-desktop-portal 1.19.0 (first stable series: 1.20). KetupaView detects
  this once by calling the Documents portal's `GetHostPaths` (added in
  1.19.0), and logs the answer ("Document portal reports host paths"). The
  portal file chooser has the same problem, so on older hosts *Automatic*
  file picker uses Qt's built-in dialog, which browses the host through the
  read-only access and passes the real path.
- **Video codecs:** the missing-codec hint is in
  `src/video/flatpak_codec_hint.cpp`.

## Snap

A Snap package is **planned, not built yet** (see the
[roadmap](roadmap.md#distribution-channels)). The code already detects one:
inside a Snap, Preferences reports host integration as needing permission
instead of asking for broad access.

## Developer notes

- The shell integration backend (`src/platform/os_integration/`) must not
  depend on `MainWindow` or on decoder internals.
- Each platform backend has one entry file (`linux_integration.cpp`,
  `windows_integration.cpp`) that runs inspect/apply. Each kind of entry is
  its own component that keeps every ownership check for that entry
  together:
  - Windows: `WindowsContextMenu` (Explorer verbs) and
    `WindowsPortableAssociation` (ProgIDs and `RegisteredApplications`), which
    share the owner identity in `windows_registration_owner` and the registry
    adapter in `windows_registry`.
  - Linux: `linux_context_menu_set.cpp` (the context-menu set across the four
    file managers), `linux_file_manager_actions.cpp` (Dolphin, Nemo),
    `linux_context_scripts.cpp` (Nautilus, Caja), `linux_desktop_entries.cpp`
    (Exec quoting, AppImage entry), `key_file_writer.cpp` (writes every
    Dolphin, Nemo and desktop-entry file, with the key-file escapes),
    `linux_external_entries.cpp`,
    `linux_managed_icons.cpp` and `linux_owned_files.cpp`.
- Automated tests use temporary XDG roots and an INI-backed registry adapter.
  They must never write the live registry, default apps or desktop
  directories. `IntegrationOptions::configHome` left empty with an injected
  `dataHome` stays inside that data home, so a test cannot reach the live
  `~/.config/caja`.
- KDE Service Menus use `Type=Service`, which `desktop-file-validate` rejects.
  Tests check their structure directly. The validator is used only on
  Application entries.
- **Writing key files:** build Dolphin, Nemo and desktop-entry files with
  `KeyFileWriter` (`group`, `set`, `setList`, `setLocalized`), never by
  joining strings. It escapes every value as GLib writes it, plus outer
  spaces as `\s` because KConfig trims them, and refuses invalid keys, groups
  and locales. Command-line quoting is a separate step before `set(u"Exec",
  ...)`: `desktopExecQuote()` for desktop entries, `shellQuote()` for Nemo.
- Validation entry points: `scripts/check-os-integration-metadata.py`
  (catalog, generated desktop entry and Inno list parity),
  `ketupaview_os_integration_tests`, `ketupaview_file_manager_actions_tests`,
  `ketupaview_linux_key_files_tests` (full-text snapshots of the Dolphin, Nemo
  and AppImage files, and `desktop-file-validate` on the AppImage entry),
  `ketupaview_key_file_writer_tests` (escapes, refused misuse, and a round
  trip through GLib and KDE's `kreadconfig6`, each skipped when not
  installed),
  `ketupaview_windows_registration_tests`
  (Windows ownership refusals against the INI registry adapter),
  `ketupaview_startup_integration_tests`,
  and `cmake --install` into a temporary prefix. Commands are in the
  [test matrix](os-integration-test-matrix.md#phase-1-commands).

References: [Dolphin Service Menus](https://develop.kde.org/docs/apps/dolphin/service-menus/),
[Nautilus scripts](https://help.gnome.org/gnome-help/nautilus-behavior.html),
[Nemo actions](https://github.com/linuxmint/nemo/blob/master/files/usr/share/nemo/actions/sample.nemo_action),
[Caja scripts](https://github.com/mate-desktop/caja/blob/master/src/file-manager/fm-directory-view.c),
[Desktop Entry Exec key](https://specifications.freedesktop.org/desktop-entry-spec/latest/exec-variables.html),
[Flatpak sandbox permissions](https://docs.flatpak.org/en/latest/sandbox-permissions.html),
[Snap personal-files](https://snapcraft.io/docs/reference/interfaces/personal-files-interface/).
