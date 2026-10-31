# Operating-system integration

KetupaView can be advertised as an **available** image/CBZ/CBR viewer (including HEIC/HEIF/HIF) without
becoming the default. Ordinary associations contain only the conservative MIME
list in [`../packaging/integration/file-types.json`](../packaging/integration/file-types.json).
CBR is an ordinary Open With candidate; ZIP, 7z, RAR and folders are never
general file-handler associations.

The command line accepts multiple positional paths but opens only the first.
Linux launchers use `%F` to send selections to one process. Use `--` before a
filename beginning with `-`. Folder and archive opening retain the normal
KetupaView navigation behavior.

## Windows 10/11

- **Installed build:** the Inno Setup wizard offers a checked-by-default
  Start Menu shortcut and a separate checked-by-default Open With registration
  task. When selected, it registers image, CBZ and CBR Open With
  capabilities in the selected current-user or all-users installation scope.
  It adds `OpenWithProgids` records and owned ProgIDs, but never writes an
  extension's default value or protected `UserChoice` data.
- **Portable build:** Preferences can add/remove the same Open With registration
  for the current user only. Moving the executable produces a distinct portable
  registration identity; stale records are not silently removed.
- **Context menus:** Preferences expose separate **Images, CBZ and CBR**, **ZIP,
  7z and RAR**, and **Folders** switches. They are off by default and write per-user
  legacy Explorer verbs. Windows 11 places these under **Show more options**.
  The verbs request Explorer's `Player` model and pass `%1`, so the app receives
  only the first selected path. Toggle an existing context group off and on after
  updating a portable copy so its registry command is refreshed. Target Windows
  Explorer activation still needs Windows 10/11 acceptance testing.

The Inno Setup source and build wrapper are present, but this environment does
not have Inno Setup, so the installer has not been compiled or installed here.

## Linux native packages and AppImage

- The CMake Linux install rules install a generated `ketupaview.desktop` with
  `%F`, conservative image/CBZ/CBR MIME types, and the hicolor icons. A native
  package owns this entry; Preferences will not overwrite it or set the default
  application.
- When launched as an AppImage, KetupaView can opt in to a distinct per-user
  desktop entry and icon for Open With. It does not run `xdg-mime default` or
  overwrite desktop entries owned by other integration tools. It refreshes the
  user application MIME cache with `update-desktop-database` when that standard
  utility is present; otherwise a desktop/file-manager refresh may be needed.
- Both the native desktop entry and the AppImage's per-user Open With entry set
  `StartupWMClass=KetupaView`. Qt/XCB (including XWayland on Plasma Wayland)
  identifies the window with `WM_CLASS` instance `AppRun.ketupaview` and
  class `KetupaView`. The matching class lets Plasma associate the running
  window with the correct desktop entry and its installed `Icon=` image.
  The AppImage's icon name is installation-specific; Plasma must also resolve
  that icon through the user's hicolor theme. Older AppImages installed only
  one full-resolution PNG under `512x512/apps`. On Arch Plasma Wayland,
  copying that PNG into `256x256/apps` restored the question-mark taskbar icon.
  KetupaView now installs the project's existing, correctly sized PNGs at all
  11 available sizes: 16, 22, 24, 32, 48, 64, 96, 128, 256, 512 and 1024.
- The three independent context switches generate per-user Dolphin Service
  Menu files and a single Nautilus script. Dolphin actions use the supported
  MIME group; Nautilus actions appear under **Scripts → View with KetupaView**.
  CBR follows the image/comic group while RAR follows the general archive group.
  The script derives those extension sets from the shared catalog, selects the
  first local path, classifies its type, and refuses
  disabled/unsupported groups. It does not require `nautilus-python`.
- Dolphin actions install all 11 pre-rendered sizes into the user's XDG
  hicolor icon theme and reference them by an installation-specific name.
  All unchanged managed icon sizes are removed when the final context action
  is disabled; modified or unrelated files are left untouched. Toggle existing
  groups off and on after updating to regenerate these icons.
- Generated Dolphin action labels and the Nautilus Scripts filename use the
  current interface language when those files are created. Desktop environments
  may cache menu entries; if the language changes, turn all context groups off
  and back on to recreate the shared Nautilus entry in the new language.
- Files are written atomically below the user's XDG data directory. An existing
  file must carry KetupaView's owner/hash marker and remain unmodified before
  it can be updated or removed. Conflicting or edited files are left untouched.

These host file-manager integrations have automated temporary-XDG and metadata
coverage. A KDE tester reports the Dolphin actions execute for images, archives,
and folders; the context icon fix still needs native confirmation. Native
Nautilus behavior has not been smoke-tested. A Nautilus script entry is always present in its Scripts submenu while
at least one group is enabled; Nautilus does not provide the same MIME-filtered
visibility as Dolphin.

## Flatpak and Snap

No Flatpak manifest is shipped yet because the stable reverse-DNS application
ID has not been approved. Consequently, the proposed `host:ro` browsing grant,
package-exported handler metadata, and narrow host-menu write permissions are
not implemented or verified. The Preferences backend reports host integration
as unsupported instead of requesting broad host writes.

No Snap package is shipped. Strict confinement remains required; `home` exposes
non-hidden home files, while `removable-media` grants read/write access to
mounted media (and is not auto-connected by default). Neither provides blanket
read-only access. Writing hidden host-side Dolphin/Nautilus directories would
require narrowly scoped `personal-files` access, which is super-privileged and
needs a Snap Store declaration/approval. No snapcraft build tool or native Snap
runtime was available here. Controls are capability-gated; no classic
confinement or shell escape is used. See the official [home], [removable-media],
and [personal-files] interface docs.

## Removal and repair

Use the Preferences switches to remove only an unchanged, KetupaView-owned
per-user registration. After updating an AppImage that was registered before
the Plasma taskbar icon fix, turn **Open With** registration off and on in
Preferences > OS Integration to regenerate its desktop entry with the correct
`StartupWMClass`. Close and reopen KetupaView so Plasma rematches its window.
The app automatically installs every bundled size, so manual copying is
unnecessary. Existing unmodified legacy full-resolution icons (including
copies in 256x256) are recognized and upgraded when integration is re-enabled.
If a file was modified outside KetupaView, the ownership protection deliberately
refuses to overwrite it; do not bypass that protection by editing generated
desktop files manually. A modified script/desktop file or an entry owned by
another application is reported as a conflict and left alone. Native package
metadata is removed by the package manager. Windows installed handler metadata
is removed by its uninstaller; per-user context verbs are user-owned and should
be removed from Preferences before uninstall if the application is still
available. If a registration is partial, toggle its group off and back on to
recreate the missing generated files. No host default is changed by removal.

See the [developer decision record](os-integration-developer.md) and
[reproducible test matrix](os-integration-test-matrix.md) for limitations and
platform validation status. macOS is out of scope.

[home]: https://snapcraft.io/docs/reference/interfaces/home-interface/
[removable-media]: https://snapcraft.io/docs/reference/interfaces/removable-media-interface/
[personal-files]: https://snapcraft.io/docs/reference/interfaces/personal-files-interface/
