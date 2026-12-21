#!/usr/bin/env python3
"""Keep test code out of the shipped application, except the listed self-checks.

The shipped executable keeps a few test hooks on purpose: CI runs them on the
finished packages (AppImage, Flatpak, Windows), so they are the only way to
check a package as users get it. Everything else that tests the application
belongs in tests/ and in test executables. This check fails when a production
target compiles or links new test code, when production sources include a
header from tests/, or when they read a new KETUPAVIEW_TEST_* variable.

Usage: check-production-boundary.py <source-root> <targets-file>
The targets file is written by CMake: one "<target>|SOURCES|a;b" and one
"<target>|LINK_LIBRARIES|x;y" line per production target.
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

# Test sources a production target may compile, with the reason.
ALLOWED_TEST_SOURCES = {
    "tests/smoke/viewer_behavior_smoke_tests.cpp":
        "--viewer-smoke-test: package self-check, run by the Flatpak CI on the installed app",
    "tests/smoke/viewer_canvas_transform_smoke_support.cpp":
        "helper of the --viewer-smoke-test package self-check",
}

# Test libraries the shipped executable may link, with the reason.
ALLOWED_TEST_LIBRARIES = {
    "ketupaview_viewer_smoke": "the --viewer-smoke-test package self-check",
}

# Production files that may include a header from tests/, and which headers.
ALLOWED_TEST_INCLUDES = {
    "src/app/main.cpp": {"main_window_smoke_tests.h"},
}

# KETUPAVIEW_TEST_* variables production code may read, with the reason.
# KETUPAVIEW_PERF_* variables are user-facing diagnostics and always allowed.
ALLOWED_TEST_VARIABLES = {
    "KETUPAVIEW_TEST_CLI_PROBE":
        "runs the --startup-smoke-test check after normal command-line parsing",
    "KETUPAVIEW_TEST_CLI_EXPECT_EMPTY": "option of KETUPAVIEW_TEST_CLI_PROBE",
    "KETUPAVIEW_TEST_SETTINGS_ROOT":
        "keeps tests and package checks away from the user's settings",
    "KETUPAVIEW_TEST_LANGUAGE": "fixes the UI language for tests and package checks",
}

PRODUCTION_DIRECTORIES = ("src", "include")
TEST_VARIABLE = re.compile(r"\bKETUPAVIEW_TEST_[A-Z0-9_]+")
INCLUDE = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]', re.MULTILINE)


def relative(path: str, root: Path) -> str:
    candidate = Path(path)
    if not candidate.is_absolute():
        candidate = root / candidate
    try:
        return candidate.resolve().relative_to(root).as_posix()
    except ValueError:
        return candidate.as_posix()  # Generated files in the build tree.


def check_targets(root: Path, targets_file: Path) -> list[str]:
    errors = []
    for line in targets_file.read_text(encoding="utf-8").splitlines():
        if not line.strip():
            continue
        target, kind, values = line.split("|", 2)
        for value in filter(None, values.split(";")):
            if kind == "SOURCES":
                path = relative(value, root)
                if path.startswith("tests/") and path not in ALLOWED_TEST_SOURCES:
                    errors.append(f"{target} compiles test source {path}")
            elif kind == "LINK_LIBRARIES":
                name = value.split("::")[-1]
                if "test" in name.lower() or "smoke" in name.lower():
                    if name not in ALLOWED_TEST_LIBRARIES:
                        errors.append(f"{target} links test library {value}")
    return errors


def check_sources(root: Path) -> list[str]:
    errors = []
    test_headers = {path.name for path in (root / "tests").rglob("*.h")}
    for directory in PRODUCTION_DIRECTORIES:
        for path in sorted((root / directory).rglob("*")):
            if path.suffix not in {".h", ".cpp"}:
                continue
            name = path.relative_to(root).as_posix()
            text = path.read_text(encoding="utf-8", errors="replace")
            allowed_includes = ALLOWED_TEST_INCLUDES.get(name, set())
            for include in INCLUDE.findall(text):
                header = Path(include).name
                own = (path.parent / include).exists() or (root / "src" / include).exists() or \
                    (root / "include" / include).exists()
                if header in test_headers and not own and header not in allowed_includes:
                    errors.append(f"{name} includes test header {include}")
            for variable in sorted(set(TEST_VARIABLE.findall(text))):
                if variable not in ALLOWED_TEST_VARIABLES:
                    errors.append(f"{name} reads test variable {variable}")
    return errors


def main() -> int:
    if len(sys.argv) != 3:
        print(__doc__, file=sys.stderr)
        return 2
    root = Path(sys.argv[1]).resolve()
    errors = check_targets(root, Path(sys.argv[2])) + check_sources(root)
    for error in errors:
        print(f"FAIL: {error}")
    if errors:
        print("Test code belongs in tests/ and test executables. A new package "
              "self-check must be added to the allow-lists in "
              "scripts/check-production-boundary.py with its reason.")
        return 1
    print("PASS: production targets contain only the listed package self-checks")
    return 0


if __name__ == "__main__":
    sys.exit(main())
