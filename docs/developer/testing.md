# Testing

For developers: how to run the tests, what the smoke tests and the file-size
check do, and where each feature's tests are described.

## Running the tests

All C++ and most Python tests are registered with CTest in
`cmake/KetupaViewTests.cmake`.

```sh
ctest --preset linux-system-debug                      # IDE build tree
ctest --test-dir build/agents/<task-name>/linux-system-debug --output-on-failure
ctest --test-dir <build-dir> -R '^ketupaview_rar_archive_tests$' --output-on-failure
```

- On Windows use `ctest --preset windows-debug`; with a multi-config
  generator add `--build-config Debug` or `Release`.
- Agents use their own build tree under `build/agents/<task-name>/`; see
  [isolated agent builds](building.md#isolated-codexagent-builds).
- Native Windows tests can be run from Linux in the
  [Windows VM](windows-vm/README.md).

## Smoke tests and package diagnostics

- The end-to-end window scenarios (`tests/smoke/`, `MainWindowSmokeTests`)
  run from a separate test executable, `ketupaview_smoke_tests`
  (`--smoke-test`, `--preferences-smoke-test`, `--viewer-smoke-test`,
  `--archive-smoke-test`, `--startup-smoke-test`); CTest calls it.
- The shipped `ketupaview` keeps only the two diagnostics that are run on
  finished packages, both listed in `--help`:
  `--startup-smoke-test <source> [--expect-empty]` and `--viewer-smoke-test`.

## File-size check

`ketupaview_file_size_tests` fails when a `src/**/*.cpp` file exceeds 600
lines and is not on the allow-list in `scripts/check-file-sizes.py`, which
states why the file stays whole.

## Python tests that run without a build

| Command | Checks |
| --- | --- |
| `python3 tests/publish_release_tests.py` | `scripts/publish-release.py`, without network or GitHub CLI ([releasing](releasing.md#focused-validation)) |
| `python3 tests/version_metadata_tests.py --cmake cmake --module cmake/KetupaViewVersion.cmake --work-dir build/agents/version-check/fixtures` | Version metadata generation, without Qt ([releasing](releasing.md#focused-validation)) |
| `python3 tests/navigation_trace_summarizer_tests.py tools/summarize_navigation_trace.py` | The navigation trace summarizer ([navigation trace](benchmarking/navigation-trace.md)) |
| `python3 tests/third_party_notices_tests.py packaging/third-party/generate-notices.py` | The third-party notice generator |
| `python scripts/check-translations.py translations` | Translation catalogs ([translations](translations.md)) |
| `python scripts/check-os-integration-metadata.py ...` | OS integration catalog parity ([test matrix](os-integration-test-matrix.md#phase-1-commands)) |

## Feature tests

| Area | Where the tests are listed |
| --- | --- |
| Image formats, archives, video, logging | [Formats, archives and video](formats-and-archives.md#tests) |
| Thumbnails | [Thumbnail overview internals](thumbnails.md#code) |
| Themes | [Theme code](themes.md#adding-a-themable-property) |
| Self-update | [Self-update internals](self-update.md#tests) |
| OS integration | [Test matrix](os-integration-test-matrix.md) |
| Benchmarks (not timing gates) | [Benchmarking](benchmarking/README.md) |
| Release packages | [Packaging acceptance checklist](../../packaging/README.md#acceptance-checklist) |
