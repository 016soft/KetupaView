# Native Linux package contract

CMake installs KetupaView's executable, a generated `ketupaview.desktop` entry,
hicolor icons and the AppStream metainfo
(`share/metainfo/com.ketupaview.KetupaView.metainfo.xml`) using `GNUInstallDirs`. A distro package should run install
into its package staging root (for example, with `DESTDIR` and
`CMAKE_INSTALL_PREFIX=/usr`) and let its package manager own and remove those
files. The install rules do not bundle Qt, KImageFormats, archive libraries, or
other runtime dependencies; the recipe must declare the supported Qt 6.11+ and
image/archive runtime dependencies for its target distribution.

The desktop MIME list comes from
[`../../integration/file-types.json`](../../integration/file-types.json). It is
an Open With availability advertisement for selected image types and CBZ, not
a default-app request. Do not register ZIP, 7z, or `inode/directory` as ordinary
associations, and do not run `xdg-mime default` from package scripts.

Package scripts may run `update-desktop-database` for the staged desktop-file
directory when their distribution requires it. They must not overwrite a user's
default choice. Optional Dolphin/Nemo/Nautilus/Caja entries remain per-user and are
managed from KetupaView Preferences; packages must not write those user files
under `/usr` or remove them on uninstall. No PKGBUILD/AUR recipe is provided.

Basic local staging check:

```sh
cmake --install build/agents/<task>/linux-release \
  --prefix build/agents/<task>/linux-release/install-check
desktop-file-validate \
  build/agents/<task>/linux-release/install-check/share/applications/ketupaview.desktop
appstreamcli validate --no-net \
  build/agents/<task>/linux-release/install-check/share/metainfo/com.ketupaview.KetupaView.metainfo.xml
```

Use a fresh prefix under the task-specific build tree for each check; do not
install into the live host while testing.
