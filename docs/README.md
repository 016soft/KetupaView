# KetupaView documentation

Three parts: **user** guides for people who use KetupaView, **build from
source** for building it yourself, and **developer** guides for changing,
testing, translating and releasing it.
Start with the [project README](../README.md) for what KetupaView is and how
to install it.

## Using KetupaView → [user/](user/README.md)

| Guide | What it covers |
| --- | --- |
| [Installation](user/installation.md) | Every package: installer, portable ZIP, AppImages, Flatpak, uninstalling |
| [Features](user/features.md) | The complete feature list and the interface language |
| [Formats, archives and videos](user/formats-and-archives.md) | What opens, loading options for large images, archive passwords and limits, video playback |
| [Thumbnail overview](user/thumbnail-overview.md) | The thumbnail window and its disk cache |
| [Themes](user/themes.md) | Built-in themes and every `theme.ini` key |
| [Open with and context menus](user/os-integration.md) | *Open with*, Explorer/Dolphin/Nemo/Nautilus/Caja menus, Flatpak notes, removal |
| [Updates](user/updates.md) | Which packages update themselves and how to turn it off |
| [Logs and diagnostics](user/diagnostics.md) | The log file and the opt-in performance report for bug reports |

## Building it yourself → [build-from-source.md](build-from-source.md)

The dependencies and commands to build and run KetupaView on Linux and
Windows, nothing else.

## Developing KetupaView → [developer/](developer/README.md)

| Guide | What it covers |
| --- | --- |
| [Building](developer/building.md) | Requirements, SDK setup, presets, IDEs, isolated agent builds |
| [Linux development setup](developer/linux-development.md) | Debug build, own Qt SDK, VS Code/CodeLLDB |
| [Testing](developer/testing.md) | Running tests, smoke tests, file-size check, where feature tests are listed |
| [Architecture](developer/architecture.md) | Layers, design principles, threads, caches, where to start |
| [Translations](developer/translations.md) | Updating catalogs and adding a language |
| [Releasing](developer/releasing.md) | Version number, tags, CI build, draft GitHub Release |
| [Packaging](../packaging/README.md) | Building Windows and Linux packages locally, acceptance checklist |
| [Roadmap](developer/roadmap.md) | Open work: distribution channels (Snap planned), signing, 7z/RAR passwords |

Specialised guides: [benchmarking](developer/benchmarking/README.md) and the
[Windows VM](developer/windows-vm/README.md). The full developer list,
including feature internals, is in [developer/](developer/README.md).

Keep each fact in one place. When planned work ships, move it out of the
roadmap and into the guide it belongs in.
