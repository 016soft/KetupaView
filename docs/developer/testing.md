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
  [isolated agent builds](building.md#isolated-agent-builds).
- Native Windows tests can be run from Linux in the
  [Windows VM](windows-vm/README.md).

## Where the tests live

The folders under `tests/` follow `src/`, so a feature's tests sit in the
folder of the same name.

| Folder | Tests |
| --- | --- |
| `archive/` | Archive listing and reading, RAR; shared archive fixtures |
| `core/` | Settings, logging, translations, startup |
| `image/` | Decoding, the canvas, loading generations, thumbnails, memory release |
| `navigation/` | Collection and page navigation |
| `performance/` | Diagnostics, navigation traces, process heap |
| `platform/` | OS integration: Linux file managers, Windows registry, the task runner |
| `preferences/` | The Preferences dialog, its pages, fit and theme parity |
| `ui/` | Theme, window helpers, title bar, loading indicator, view commands |
| `update/` | Update checks, downloads and the update controller |
| `video/` | Video playback, module loading, transport controls |
| `smoke/` | End-to-end window scenarios (`MainWindowSmokeTests`) |
| `benchmarks/` | Synthetic benchmarks ([benchmarking](benchmarking/README.md)) |
| `python/` | Tests of the scripts and packaging files |
| `fixtures/` | Test images, archives and video |

A new test goes in its feature's folder and is registered in
`cmake/KetupaViewTests.cmake`.

## Smoke tests and package diagnostics

- The end-to-end window scenarios (`tests/smoke/`, `MainWindowSmokeTests`)
  run from a separate test executable, `ketupaview_smoke_tests`
  (`--smoke-test`, `--preferences-smoke-test`, `--viewer-smoke-test`,
  `--archive-smoke-test`, `--startup-smoke-test`); CTest calls it.
- The shipped `ketupaview` keeps only the two diagnostics that are run on
  finished packages, both listed in `--help`:
  `--startup-smoke-test <source> [--expect-empty]` and `--viewer-smoke-test`.
- `ketupaview_production_boundary_tests` (`scripts/check-production-boundary.py`)
  fails when the shipped targets compile or link other test code, include a
  header from `tests/`, or read a new `KETUPAVIEW_TEST_*` variable. A new
  package self-check goes on its allow-list with a reason.

## File-size check

`ketupaview_file_size_tests` fails when a `src/**/*.cpp` file exceeds 600
lines and is not on the allow-list in `scripts/check-file-sizes.py`. Each
entry states why the file stays whole, its planned split and its maximum,
which only goes down; an entry fails once its file is back under the limit.
Files above 540 lines are listed as notices. `ketupaview_file_size_check_tests`
(`tests/python/file_size_check_tests.py`) tests these rules.

## Window, threading and command tests

| Test | Checks |
| --- | --- |
| `ketupaview_preferences_fit_tests` | Preferences fits small screens in every language at 11 pt: minimum size, no scrolling on a large screen, no sideways scrolling on a 1366×768 laptop at 125 % |
| `ketupaview_os_integration_page_tests` (Linux) | OS Integration work off the GUI thread: busy state, refused overlap, event-loop gaps during a slow helper, closing or destroying the dialog mid-apply |
| `ketupaview_preferences_pages_tests` | The General and View pages alone: every option round-trips, dependent controls follow their option, the update check is saved only on OK |
| `ketupaview_windows_registration_tests` | Owner identity everywhere; on Windows, Explorer verbs and the portable *Open with* registration refuse to change or remove edited or foreign entries (INI registry adapter) |
| `ketupaview_integration_task_runner_tests` | The background runner on Linux and Windows, including the Windows registry redirect on the worker thread |
| `ketupaview_menu_bar_auto_hide_tests` | The auto-hidden menu bar alone: reveal over the top chrome area or frame edge, one hide countdown per departure, leaving the window with a stale (Wayland) cursor position, closing menus, the pinned mode and delay clamping |
| `ketupaview_viewer_command_dispatcher_tests` | Viewer commands, zoom, fullscreen/Escape, navigation boundaries and their toasts, command traces |
| `ketupaview_loading_state_smoke` | What `SourceSession` reports to the loading indicator: opening, a page request with its name, a starting video, video extraction, page-list and collection waits, and idle afterwards |
| `ketupaview_navigation_trace_recorder_tests` | Trace records, stage durations, session start/end, first-paint recording |

## Python tests that run without a build

| Command | Checks |
| --- | --- |
| `python3 tests/python/publish_release_tests.py` | `scripts/publish-release.py`, without network or GitHub CLI ([releasing](releasing.md#focused-validation)) |
| `python3 tests/python/version_metadata_tests.py --cmake cmake --module cmake/KetupaViewVersion.cmake --work-dir build/agents/version-check/fixtures` | Version metadata generation, without Qt ([releasing](releasing.md#focused-validation)) |
| `python3 tests/python/navigation_trace_summarizer_tests.py tools/summarize_navigation_trace.py` | The navigation trace summarizer ([navigation trace](benchmarking/navigation-trace.md)) |
| `python3 tests/python/third_party_notices_tests.py packaging/third-party/generate-notices.py` | The third-party notice generator |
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
