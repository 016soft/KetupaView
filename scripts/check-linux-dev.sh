#!/usr/bin/env bash
# Read-only prerequisite check for native Linux development; no installation.
set -euo pipefail
if [[ ${1:-} == "--help" ]]; then
    echo "Usage: bash scripts/check-linux-dev.sh [--help]"
    echo "Checks native Linux/Qt/codec dependencies without modifying the host."
    exit 0
fi
if (($#)); then echo "Unknown argument: $1" >&2; exit 2; fi
if [[ $(uname -s) != Linux ]]; then echo "This check is for Linux." >&2; exit 2; fi
failures=0
check() {
    local label=$1; shift
    if "$@" >/dev/null 2>&1; then
        printf 'PASS %-22s\n' "$label"
    else
        printf 'FAIL %-22s\n' "$label"
        failures=$((failures + 1))
    fi
}
min_cmake() {
    command -v cmake >/dev/null || return 1
    local v
    v=$(cmake --version | head -n1 | awk '{print $3}')
    [[ $(printf '%s\n' 3.30.0 "$v" | sort -V | head -n1) == 3.30.0 ]]
}
check "CMake >= 3.30" min_cmake
check "Ninja" command -v ninja
check "Git" command -v git
check "C++ compiler" command -v c++
check "pkg-config" command -v pkg-config
# CodeLLDB runs with its own LLDB adapter; GDB is optional for Code - OSS.
if command -v gdb >/dev/null 2>&1; then
    printf 'PASS %-22s\n' "GDB (optional)"
else
    printf 'WARN %-22s\n' "GDB (optional)"
fi
for p in libwebp libwebpdemux libwebpmux libraw lcms2 libarchive libzip libheif libde265; do
    check "$p" pkg-config --exists "$p"
done
check "LibRaw >= 0.20.2" pkg-config --atleast-version=0.20.2 libraw
check "libheif >= 1.17" pkg-config --atleast-version=1.17.0 libheif
check "OpenJPEG CMake config" bash -c 'find /usr/lib /usr/local/lib -name OpenJPEGConfig.cmake -print -quit 2>/dev/null | grep -q .'
# Query the selected kit using CMake's config discovery when possible. A
# standalone Qt SDK can be chosen with CMAKE_PREFIX_PATH, not shell exports.
qt_cmake_dir=''
for base in "${CMAKE_PREFIX_PATH:-}" /usr /usr/local; do
    [[ -n $base ]] || continue
    if [[ -f "$base/lib/cmake/Qt6/Qt6Config.cmake" ]]; then qt_cmake_dir="$base/lib/cmake/Qt6"; break; fi
done
if [[ -n $qt_cmake_dir ]]; then
    echo "INFO Qt CMake config: $qt_cmake_dir"
else
    echo "INFO Qt: run 'cmake --preset linux-system-debug' for precise Qt 6.11+ component validation."
fi
printf '\nNative Linux packages are checked without modifying your machine.\n'
if ((failures)); then
    printf 'Missing checks: %d. Read docs/developer/linux-quick-start.md for installation commands.\n' "$failures" >&2
    exit 1
fi
echo 'Prerequisites detected. Run: cmake --preset linux-system-debug'
