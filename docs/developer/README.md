# Developer guides

For people who build, change, test, translate or release KetupaView.
New here? Start with [CONTRIBUTING.md](../../CONTRIBUTING.md); the full rules are
in [AGENTS.md](../../AGENTS.md).

## Start here

| Guide | Read it to |
| --- | --- |
| [Build from source](../build-from-source.md) | Install the dependencies and build once (start here) |
| [Linux development setup](linux-development.md) | Debug build, tests, own Qt SDK, VS Code debugging |
| [Building](building.md) | All presets, Windows SDK setup, IDEs, prefix mode, agent builds |
| [Testing](testing.md) | Run tests and find where each feature's tests are described |
| [Architecture](architecture.md) | Understand the layers and find the files for a task |

## Feature internals

| Guide | Covers |
| --- | --- |
| [Formats, archives and video](formats-and-archives.md) | Format discovery, archive backends and safety, video module, tests |
| [Thumbnail overview](thumbnails.md) | Scheduling, the one-pass archive read, code map |
| [Theme code](themes.md) | Theme files and adding a themable property |
| [OS integration](os-integration.md) | Catalog, ownership model, Windows/Linux/Flatpak details, Snap (planned) |
| [OS integration test matrix](os-integration-test-matrix.md) | Verification status and safe test procedures |
| [Self-update](self-update.md) | Finding, verifying and applying a release; testing it |
| [Translations](translations.md) | Catalogs, what stays English, adding a language |

## Releasing

| Guide | Covers |
| --- | --- |
| [Releasing](releasing.md) | Version, tags, CI build, draft and published release |
| [Packaging](../../packaging/README.md) | Local Windows and Linux packages, acceptance checklist |
| [Roadmap](roadmap.md) | Work not done yet |

## Specialised guides

| Folder | Covers |
| --- | --- |
| [benchmarking/](benchmarking/README.md) | Synthetic benchmarks, the `--perf-log` trace, the diagnostics report format |
| [windows-vm/](windows-vm/README.md) | Native MSVC builds and CTest in a local Windows VM, driven from Linux |
