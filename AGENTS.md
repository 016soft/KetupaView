# Agent instructions

These rules apply to every change, by people or coding agents. Human
contributors can start with [CONTRIBUTING.md](CONTRIBUTING.md); the build
directory, Windows VM and reporting rules are written for agents, but the
code, theme, test and translation rules apply to everyone.

## Development and agent build workflow

- For a code change, configure, build, and run the relevant tests on the
  available affected platform(s). Do not automatically build or package both
  Windows and Linux for routine changes. Report unavailable toolchains and
  platform-specific validation limits accurately.
- GitHub Actions are manual-dispatch-only on `main` for now. Do not wait for or
  depend on hosted Actions in an agent task; perform the applicable local
  validation above and report hosted CI as unverified unless explicitly run.
- Human IDE builds use reusable directories under `build/ide/`. Agent builds
  must use a separate task-specific directory under `build/agents/<task-name>/`
  (for example, `cmake --preset windows-debug -B build/agents/<task-name>/windows-debug`).
  Never configure, clean, or reuse an IDE's active build directory for an agent
  task. Use different directories for incompatible generators, configurations,
  compilers, or benchmark baselines.
- Delete your own `build/agents/<task-name>/` tree when its change is merged or
  abandoned, unless its benchmark data is still needed; see
  [isolated agent builds](docs/developer/building.md#isolated-agent-builds).
- Preserve all other build trees, benchmark fixtures/results, and release
  artifacts. Do not clean or overwrite them unless the user explicitly requests
  it and the target is confirmed safe to remove.
- Release packaging is a separate, explicit operation for a user-requested
  release or integration task. Use a dedicated Release build tree and the
  platform packaging instructions in [`packaging/README.md`](packaging/README.md).
  Packages are local unsigned test distributions; do not publish or upload them.
- Before packaging, check that the uniquely named canonical output directory
  does not already exist. Never overwrite or delete an existing package. Linux
  AppImage staging must use a fresh temporary directory on ext4, then copy only
  the finished AppImage into `release/`.
- Keep machine-specific checkout, Qt, vcpkg, and packaging-tool paths out of
  tracked documentation. Use environment variables, IDE kits, or ignored
  `CMakeUserPresets.json` values for local tool installations.

### Native Windows validation from Linux

When changes affect Windows-specific code, Windows Qt behavior/integration, or
a task explicitly calls for Windows regression testing, use the
[KetupaView Windows VM skill](.agents/skills/ketupaview-windows-vm/SKILL.md)
**if the configured VM is available**. The skill gives the normal build/test
commands and common fixes; the [full VM guide](docs/developer/windows-vm/README.md)
covers installation and deeper troubleshooting. Do not use the VM for unrelated
Linux-only changes by default.

Unlike isolated agent builds, the VM helper uses **shared persistent guest
build caches**. Serialize VM jobs, never overwrite a concurrent build or
reuse one cache for baseline/candidate comparison, and preserve its source
mirror ownership guard. Report VM checks as unverified when unavailable;
never substitute a successful SSH or Linux test for native Windows CTest.

## Project build and test requirements

KetupaView is a C++20 / Qt 6 Widgets CMake project. CMake 3.30+ and Qt 6.11+ are
required. Qt 6.11 is the minimum because the Flatpak builds against the stable
KDE 6.11 runtime; Windows and both AppImage release toolchains stay pinned to
Qt 6.12, so do not downgrade them. Full-feature development/release configurations require archive
support (`KETUPAVIEW_ENABLE_ARCHIVES=ON` and `KETUPAVIEW_REQUIRE_ARCHIVES=ON`);
missing dependencies must not silently select the stub backend. Windows also
requires the manifest-provided vcpkg `libwebp` dependency.

The verified release environments and commands are documented in
[`packaging/README.md`](packaging/README.md). Keep it as the source of truth if
versions, environment variables, or packaging requirements change. Run commands
from the project root and use the documented ignored build/release directories.

For the current synthetic benchmark targets, fixture generators, and interactive
trace workflow, see [`docs/developer/benchmarking/`](docs/developer/benchmarking/README.md). Keep generated
fixtures and results in ignored task-specific directories under `build/agents/`.

For OS integration work, use the temporary-XDG and platform test procedures in
[`docs/developer/os-integration-test-matrix.md`](docs/developer/os-integration-test-matrix.md).
Automated tests must not write the live user's registry, default-app choices,
`/usr`, or desktop integration directories. Treat Windows Explorer selection,
native Dolphin/Nautilus, Flatpak host paths, and Snap permissions as unverified
until tested on their actual target environments.

### Explicit Windows x64 and Linux x86_64 releases

For a user-requested release or integration gate, use the shared Release preset
with a unique build directory under `build/release/` and a unique package
directory under `release/`. Check the package destination before configuring or
building; never reuse an IDE directory or overwrite an existing artifact.
Follow the current Windows/MSVC or Linux/WSL commands, dependency versions,
acceptance checklist, and script options in
[`packaging/README.md`](packaging/README.md). The Windows packager supports
single- and multi-config trees; Linux AppImage creation still requires pinned
tool hashes and a fresh ext4 staging directory. The AppImage script discovers
the pinned set under `$HOME/tools/appimage/ketupaview-pinned-*`; use
`APPIMAGE_TOOLS_DIR` only to override that default. `.gitattributes` keeps the
tracked Linux scripts and desktop file LF-normalized.

## Final checks and reporting

- Run the packaging acceptance checklist in `packaging/README.md` where the
  environment allows. Use the package READMEs for platform-specific limits and
  manual checks; offscreen/WSL testing is not evidence of native Wayland, X11,
  macOS, or broader Linux compatibility.
- Report the exact output paths, platform test results, and any failed tests or
  unverified manual checks. Do not label unsigned local test packages as
  installers or public releases.

## Qt Widgets theme invariants

- Windows Dark is the locked Preferences appearance and interaction baseline.
  Light must use the same widget classes, tree, native Qt style, geometry,
  metrics, layouts, and interactions; only palette/theme colors may differ.
- Do not add appearance-specific structural QSS for Preferences controls
  (`QComboBox`, `QSpinBox`, `QCheckBox`, `QTabBar`, `QPushButton`, or editors),
  custom arrows, delegates, replacement widgets, local styles, or painting
  workarounds to repair a color problem. Do not change the working Dark look or
  switch to Fusion without explicit approval.
- Apply Windows' Qt color-scheme hint in the centralized appearance path before
  setting the explicit application palette. Preferences inherits that palette;
  it must not create a second mode-specific control renderer.
- Diagnose the effective Windows Qt style, palette, color-scheme hint, and
  actual widget/popup metrics before changing theme code. If native Windows
  rendering still prevents readable parity, report the affected controls and
  evidence and ask before introducing a fallback.
- Run the Windows Preferences style/metric parity tests and compare fresh Dark
  and Light screenshots after theme changes. Headless/Linux checks do not prove
  native Windows appearance. Keep the persisted Dark/Light preference IDs.

## Code quality and organization

- Aim for cohesive implementation files of approximately 200–500 lines. Files exceeding 600 lines should trigger an architectural review and be split where reasonable.
- Extract responsibilities into real components that own their relevant logic and state. Do not merely distribute one monolithic class across multiple `.cpp` files to reduce line counts.
- Organize related `.cpp` and `.h` files into feature-based directories where appropriate, avoiding unnecessary nesting.
- Keep components independently understandable so future AI agents can work on individual features with minimal unrelated context.
- Extract cohesive responsibilities rather than splitting files to meet a number. If an oversized file is best kept intact, briefly explain why: add it to the allow-list in `scripts/check-file-sizes.py` with its reason, maximum and planned split; `ketupaview_file_size_tests` enforces it. A maximum may only go down, and the entry must be removed once the file is back under 600 lines.
- `MainWindow` wires components, dispatches commands and forwards Qt events; give new behaviour its own component (as `SourceSession`, `ListingService`) instead of growing `main_window.cpp`.
- Test-only scenarios belong in `tests/smoke/` (`MainWindowSmokeTests`, run by `ketupaview_smoke_tests`), not in the shipped executable. CMake test targets live in `cmake/KetupaViewTests.cmake`, Linux install rules in `cmake/KetupaViewInstall.cmake`.
- Keep files, classes, and functions focused on cohesive responsibilities; prefer small, readable modules without excessive fragmentation or needless abstractions.
- Use descriptive names and extract helpers when they improve clarity.
- Briefly explain complex or non-obvious behavior, assumptions, and reasoning; avoid comments that merely restate code.
- Preserve behavior during refactoring, including Qt ownership, event handling, asynchronous work, and platform-specific code.
- Update build configuration when moving files, and build and test after significant changes.
