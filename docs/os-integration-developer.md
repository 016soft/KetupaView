# OS integration developer notes

## Architecture decision record

- **Scope:** make KetupaView discoverable without changing defaults, then add
  opt-in, removable file-manager actions for image/CBZ/CBR, ZIP/7z/RAR, and folders.
  Shell integration must not depend on `MainWindow` or decoder internals.
- **Format source:** `packaging/integration/file-types.json` is the package-level
  catalog. It separates ordinary handler MIME types from context-only extension
  and MIME groups. It is intentionally conservative and does not replace the
  decoder's runtime extension discovery.
- **Current desktop ID:** native package metadata uses `ketupaview.desktop`;
  CMake generates and installs it from the canonical MIME catalog. An AppImage
  opt-in uses a hashed `ketupaview-user-<launcher-hash>.desktop` ID and matching
  hicolor icon so it does not overwrite the package-owned entry. Both native
  metadata and the per-user AppImage Open With entry explicitly set
  `StartupWMClass=KetupaView` (matching Qt/XCB's `WM_CLASS` class field).
  The AppImage's hashed `Icon=` name must match its installed hicolor PNGs
  at the 11 pre-rendered sizes (16, 22, 24, 32, 48, 64, 96, 128, 256,
  512, 1024). Correct WM_CLASS alone is insufficient when Plasma cannot
  resolve that icon name. Assets from
  `packaging/linux/hicolor/<size>x<size>/apps/ketupaview.png` are embedded
  through `resources/os_integration.qrc` so the QtCore-only backend can
  install them without image scaling.
  Do not infer the X11 window class from the hashed desktop filename or use
  the AppRun instance `AppRun.ketupaview` as `StartupWMClass`.
- **Windows identifiers:** portable registrations use a path-derived ProgID
  family and `RegisteredApplications` capabilities; installed IDs are owned by
  the Inno Setup installer. Both use only Open With records. They never write
  extension defaults or `UserChoice`. Per-user verbs use
  `SystemFileAssociations` for extensions and `Directory\shell` for folders.
  CBR is an Open With handler; RAR remains context-menu-only. Existing feature
  enum values, settings keys and catalog group keys `imagesAndCbz`/`zipAnd7z`
  stay stable for upgrade compatibility.
- **Linux integration paths:** package metadata is package-owned under
  `${CMAKE_INSTALL_DATADIR}`. Dolphin Service Menu files and the Nautilus script
  are generated atomically below the user's XDG data directory. Ownership
  markers include a SHA-256 of generated content and the executable identity;
  edited files and registrations from other KetupaView paths are not replaced.
  Preferences never writes to `/usr`.
- **Flatpak ID:** not selected yet. `io.github.szabkel.ketupaview` is only a
  candidate from the plan; do not ship or publish an application ID until the
  product owner confirms the stable reverse-DNS identity. No Flatpak manifest is
  shipped, so host read-only access and narrow XDG host-write grants are blocked.
- **Snap:** strict confinement remains required. Do not add `personal-files`,
  classic confinement, or broad host write permissions to make menu controls
  appear to work. The official `home` interface excludes hidden files;
  `removable-media` grants read/write access to mounted paths and is not
  auto-connected by default. Hidden Dolphin/Nautilus host folders would need a
  targeted `personal-files` plug and a Snap Store declaration. This WSL host has
  snapd client metadata but no installed snaps or snapcraft build command, so no
  runtime test was possible.
- **Windows selection model:** legacy verbs specify `MultiSelectModel=Player`
  and pass `%1`, so Explorer launches one process with the first selected path.
  This avoids depending on `%*` argument-list quoting and matches the app's
  first-only contract. On the report host, invoking the existing `%*` verb via
  Windows ShellExecute started KetupaView but passed no path; the registry entry
  was only inspected and not changed. The fixed command is covered by the INI
  adapter test; the updated app still needs a right-click test to refresh the
  user's existing verb and verify Explorer activation.
- **Unverified GUI behavior:** no Windows Explorer VM or native GNOME Nautilus
  session is available. A KDE tester reports the Dolphin actions execute for
  images, archives, and folders; the icon lookup fix needs native re-test.
  Flatpak host-path testing and Snap store approval are also unavailable. The
  backend tests use temporary data roots and do not write the Windows registry.

## Launch contract

The command line accepts zero or more source paths and opens only the first.
Linux desktop actions may use `%F` to deliver a selection in one process. Any
launcher for a filename beginning with `-` must separate it with `--`. Nautilus
integration must reject remote-only selections that do not resolve to a local
path. Windows static verbs use `Player` plus `%1`; validate activation on
disposable Windows 10 and 11 hosts before claiming end-to-end behavior.

## Validation entry points

- `packaging/integration/file-types.json` — package-level MIME and context
  groups. It advertises CBR as an Open With candidate, CBR in the image/comic
  context group, and RAR in the general archive context group.
- `scripts/check-os-integration-metadata.py` — checks catalog constraints and
  the generated Linux desktop entry.
- `ketupaview_startup_integration_tests` — checks CLI path selection and
  leading-dash handling.
- `ketupaview_os_integration_tests` — checks independent XDG group toggles,
  safe file ownership, AppImage Open With metadata, matching `StartupWMClass`,
  per-user desktop icon resolution, and upgrading an unchanged older AppImage
  registration by re-enabling it. It checks all 11 PNG sizes, migrating known
  legacy full-resolution copies in 256x256 and 512x512, protection of
  user-modified icons, and complete stale/disabled icon cleanup. It also
  tests shell quoting and edited script conflicts. On Windows it exercises
  the registry backend
  through an INI-backed adapter; it never writes the live Windows registry.
- KDE service-menu files use KDE's documented `Type=Service`, which is outside
  the generic Desktop Entry validator's accepted `Type` values. Tests validate
  the Service/action/MIME/Exec structure directly; `desktop-file-validate` is
  used for Application entries (package and Open With launchers), not for those
  KDE-specific service files.
- `scripts/check-os-integration-metadata.py` — also checks the Inno Setup
  association list against the same catalog.
- `cmake --install <linux-build> --prefix <temporary-prefix>` — validates
  package-owned XDG install rules without touching host locations.

See the [test matrix](os-integration-test-matrix.md) before testing on a live
file manager. Automated tests must use temporary XDG roots and must not mutate
the developer's desktop registrations or Windows registry.

Platform reference material:

- [Dolphin Service Menus](https://develop.kde.org/docs/apps/dolphin/service-menus/)
- [Nautilus Scripts](https://help.gnome.org/gnome-help/nautilus-behavior.html)
- [Flatpak sandbox permissions](https://docs.flatpak.org/en/latest/sandbox-permissions.html)
- [Snap home](https://snapcraft.io/docs/reference/interfaces/home-interface/)
- [Snap removable-media](https://snapcraft.io/docs/reference/interfaces/removable-media-interface/)
- [Snap personal-files](https://snapcraft.io/docs/reference/interfaces/personal-files-interface/)

The two platform backend implementations are larger than the preferred 600-line
review threshold. They remain one source file per OS for now because each
contains the complete inspect/apply/ownership transaction and its test adapter;
splitting private registry/XDG helpers alone would spread the safety checks
across modules. Revisit that boundary before adding another package or file
manager backend.
