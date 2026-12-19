# KetupaView documentation

Start with the [project README](../README.md) for installation and features.
These pages are for contributors and maintainers.

## Using and understanding the app

| Guide | What it covers |
| --- | --- |
| [Installation](installation.md) | Every package in detail: installer options, portable ZIP, AppImages, Flatpak, updates, uninstalling |
| [Features](features.md) | The complete feature list |
| [Themes](themes.md) | Built-in themes, `theme.ini` keys for the controls, notifications, EXIF box and counter, where the theme code lives |
| [Formats and archives](formats-and-archives.md) | Supported image formats, archive backends, ZIP passwords, RAR/CBR limits, video playback, related tests |
| [Thumbnail overview](thumbnail-overview.md) | The thumbnail window, how thumbnails of folders, ZIP and solid 7z/RAR archives are made, the disk cache and its preferences |
| [OS integration](os-integration.md) | *Open with* and context menus on Windows and Linux, ownership rules, repair, developer notes |
| [OS integration test matrix](os-integration-test-matrix.md) | What is verified, partial or unverified, and safe test procedures |
| [Architecture](architecture.md) | Layers, design principles, threading, caches, where to start for a task |

## Building and testing

| Guide | What it covers |
| --- | --- |
| [Linux quick start](linux-development.md) | Arch system packages, `linux-system-debug`, external Qt SDK, VS Code/CodeLLDB |
| [Development guide](development.md) | Requirements, Windows SDK setup, presets, IDEs, isolated agent builds |
| [Windows VM development](windows-vm-development.md) | Native MSVC builds and CTest in a local Windows VM, run from Linux |
| [Benchmarking](benchmarking.md) | Synthetic benchmarks, fixture generators, the opt-in `--perf-log` trace |
| [Internationalization](internationalization.md) | Updating translations and adding a language |

## Releasing

| Guide | What it covers |
| --- | --- |
| [Packaging](../packaging/README.md) | Windows ZIP/installer, Linux AppImage and Flatpak packaging, acceptance checklist |
| [Releasing](releasing.md) | Version number, tags, preparing a draft GitHub Release |
| [Automatic updates](auto-update.md) | How the Windows installer and AppImages update themselves, failure handling, testing while the repository is private |
| [Roadmap](roadmap.md) | Open work: more distribution channels, update signatures, code signing, 7z/RAR passwords, public-release blockers |

Keep each fact in one place. When planned work ships, move it out of the
roadmap and into the guide it belongs in.
