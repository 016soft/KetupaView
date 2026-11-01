#!/usr/bin/env bash
set -euo pipefail

# Build all targets so CTest can find standalone test executables.
repo_root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
build_dir="$repo_root/build/ide/linux-system-debug"

cmake --build "$build_dir" --parallel 4
ctest --test-dir "$build_dir" --output-on-failure
