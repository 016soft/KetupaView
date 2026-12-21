# Open with and context menus

For users: how KetupaView shows up in *Open with* and in file-manager context
menus on Windows and Linux, and how to remove it again. How it is built and
tested is in the [developer page](../developer/os-integration.md).

## What KetupaView does and never does

- It can appear as an **available** viewer for images (including
  HEIC/HEIF/HIF), CBZ and CBR in *Open with*.
- ZIP, 7z, RAR and folders are never general file associations; they are
  available only through context menus.
- It **never becomes your default app** and never changes your defaults.
- Context-menu actions are opt-in and removable.

**Preferences → OS Integration** shows the current state and applies changes
when you press OK. There are three independent context-menu groups:

- **Images, CBZ and CBR**
- **ZIP, 7z and RAR**
- **Folders**

Selecting several files opens only the first one.

## Windows 10/11

| Package | *Open with* | Context menus |
| --- | --- | --- |
| Installer | Optional *Start Menu* and *Open with* tasks (both checked by default). The uninstaller removes them. | Opt-in in Preferences |
| Portable ZIP | Opt-in in Preferences, for the current user | Opt-in in Preferences |

- On Windows 11 the context-menu entries are under **Show more options**.
- **Portable copy moved?** Moving `ketupaview.exe` creates a new
  registration; the old one is not removed silently.
- **Portable copy updated?** Turn a context-menu group off and on to refresh
  its command.

## Linux

| Package | *Open with* and menu entry | Dolphin / Nemo / Nautilus / Caja context menus |
| --- | --- | --- |
| Native install (`cmake --install`, distribution package) | Installed by the package; Preferences never changes it | Opt-in in Preferences |
| AppImage | Opt-in in Preferences, for your user only | Opt-in in Preferences |
| Flatpak | *Managed by package*: Flatpak provides it | Opt-in in Preferences |

### Supported file managers

| File manager | Desktop | Where the entry appears |
| --- | --- | --- |
| Windows Explorer | Windows 10/11 | Context menu (Windows 11: *Show more options*) |
| Dolphin | KDE Plasma | Context menu, for matching file types |
| Nautilus (Files) | GNOME | **Scripts → View with KetupaView** |
| Nemo | Cinnamon | Context menu, for matching file types |
| Caja | MATE | **Scripts → View with KetupaView** |

Other file managers, such as Thunar (Xfce) and PCManFM-Qt (LXQt), get no
context-menu entry; *Open with* still lists KetupaView there.

After installing Flatpak itself for the first time, log out and back in
once: until then the desktop does not see Flatpak apps, so KetupaView is
missing from the application menu and *Open with*.

- **Dolphin** (KDE) and **Nemo** (Cinnamon) get menu entries filtered by
  file type. Dolphin needs KDE Frameworks 5.85 or newer (Plasma 5.23 era, or
  Plasma 6); older Dolphin versions do not show the entry.
- **Nautilus** (GNOME) and **Caja** (MATE) get one script under
  **Scripts → View with KetupaView**. It is visible for every selection while
  any group is on, because these file managers cannot filter scripts by file
  type. For a file of a group that is off, KetupaView says so and offers
  *Open anyway*.
- The entries are written for all four file managers, whichever you have
  installed; they are small files that the others ignore.
- **AppImage managers:** if Gear Lever, AppImageLauncher or a similar tool
  already put this AppImage in the applications menu, Preferences shows
  *Added by another tool* and does not add a second entry.
- Labels use the interface language that was active when the entries were
  made.
- **Several installations** (every AppImage path, and the Flatpak, count
  separately): one installation at a time owns the context menus. Another
  installation's entries show as *Used by another installation* (or *Repair
  needed* when that launcher no longer exists). Changing any context-menu
  entry moves the whole set to the current installation, keeping which
  entries are on. *Open with* entries are per installation and coexist.
- Entries you edited by hand, or files that are not KetupaView's, are shown as
  conflicts and left alone.

### Flatpak

- **Context menus** are written to your normal `~/.local/share` (Caja's
  script to `~/.config/caja/scripts`) and start
  `flatpak run --file-forwarding com.ketupaview.KetupaView`.
- **Uninstalling:** Flatpak does not remove these context-menu files. Turn the
  groups off in Preferences first.
- **Next/previous after opening from the file manager** needs
  xdg-desktop-portal 1.19 or newer on the host. On an older portal, such as
  Ubuntu 22.04 (1.14) or 24.04 (1.18), a file opened from the file manager is
  shown alone, without next/previous navigation. Starting
  `flatpak run com.ketupaview.KetupaView /path/to/image.jpg` from a terminal
  works on any portal.
- **Open file/folder** uses Qt's built-in dialog on such hosts, so navigation
  still works (see the file picker below).
- **Video codecs:** H.264 and HEVC come from the runtime's codec extension
  (`org.freedesktop.Platform.codecs-extra//25.08-extra` for the KDE 6.11
  runtime), which Flatpak installs with the runtime. If it was removed later
  (for example by `flatpak uninstall --unused`), a failing video's error ends
  with the command that installs it again.

### File picker (Linux only)

**Preferences → OS Integration → File picker** chooses the dialog for Open
file and Open folder (`General/filePicker`):

| Choice | Dialog |
| --- | --- |
| Automatic (default, `automatic`) | The built-in dialog only in a Flatpak whose portal cannot report host paths, otherwise the system dialog. The page states which one Automatic uses on this system. |
| System (`system`) | Always the system (portal or desktop) dialog, accepting that an older portal opens the chosen file without its neighbours. |
| Built-in (`built-in`) | Always Qt's built-in dialog, which shows only the filter names so that it fits on screen. |

Other systems always use the native dialog and do not show the choice.

### Snap

A Snap package is **planned and not available yet** (see the
[roadmap](../developer/roadmap.md#distribution-channels)).

## Repair and removal

- If a registration is partial, or a new version changed the generated files
  (icons, the Explorer command), turn the group off and on again. Known older
  icon layouts are upgraded automatically.
- After updating from a version without Nemo and Caja support, the enabled
  groups show *Repair needed* and name the missing file managers. Saving any
  context-menu change (for example turning one group off and on) adds the
  missing entries to every enabled group.
- Remove context actions in Preferences **before uninstalling**, while the app
  is still available. The package manager or uninstaller removes the package's
  own entries.
- Do not hand-edit generated files to get around ownership protection.
