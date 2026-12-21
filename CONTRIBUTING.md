# Contributing to KetupaView

Thanks for helping. KetupaView is a C++20 / Qt 6 Widgets application built
with CMake.

## Build and test

1. Build: install the dependencies as in [build from source](docs/build-from-source.md),
   then use a Debug preset: [Linux development setup](docs/developer/linux-development.md);
   Windows and all details, [building](docs/developer/building.md).
2. Test: run `ctest` in your build directory; [testing](docs/developer/testing.md)
   lists the suites and where each feature's tests are.
3. To find the code for a change, start at [architecture](docs/developer/architecture.md).

## Rules for a change

The project rules are in [AGENTS.md](AGENTS.md). The ones that matter most:

- Keep files focused: about 200–500 lines; 600 is the limit
  (`ketupaview_file_size_tests`). Split by real responsibility, not by count.
- `MainWindow` only wires components; new behaviour gets its own component.
- Test-only scenarios go in `tests/smoke/`; the shipped app keeps only its
  package self-checks (`ketupaview_production_boundary_tests`).
- User-visible text is translated into German, Hungarian, Italian and
  Japanese; log messages stay English ([translations](docs/developer/translations.md)).
- OS integration tests use temporary directories; never write the live
  desktop, registry or default-app settings
  ([test matrix](docs/developer/os-integration-test-matrix.md)).
- Dark and Light differ only in colours: same widgets, sizes and style
  ([theme rules](AGENTS.md#qt-widgets-theme-invariants)).
- Indentation and line endings follow [`.editorconfig`](.editorconfig):
  4 spaces for code, 2 for JSON, YAML, XML and Markdown, LF everywhere.
- Release notes go in the AppStream metainfo; `CHANGELOG.md` is generated from
  it ([releasing](docs/developer/releasing.md#appstream-release-entry)).
- Report security problems privately ([SECURITY.md](SECURITY.md)).

## Optional tooling

You do not need these to contribute:

| Path | What it is |
| --- | --- |
| `AGENTS.md`, `.agents/` | Instructions and a skill for coding agents |
| `scripts/vm/`, [docs/developer/windows-vm/](docs/developer/windows-vm/README.md) | The maintainer's local Windows VM, for running Windows tests from Linux |
| [docs/developer/benchmarking/](docs/developer/benchmarking/README.md) | Performance benchmarks and traces |

On Windows, build and test natively instead of using the VM.
