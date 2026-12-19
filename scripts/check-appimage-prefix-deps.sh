#!/usr/bin/env bash
set -uo pipefail

json=0
if [[ ${1:-} == --json ]]; then
    json=1
elif [[ $# -gt 0 ]]; then
    echo "Usage: $0 [--json]" >&2
    exit 2
fi

declare -a check_names=()
declare -a check_statuses=()
declare -a check_details=()
has_failures=0

add_check() {
    check_names+=("$1")
    check_statuses+=("$2")
    check_details+=("$3")
    [[ $2 != FAIL ]] || has_failures=1
}

version_at_least() {
    local actual=$1 required=$2 actual_major actual_minor actual_patch
    local required_major required_minor required_patch
    IFS=. read -r actual_major actual_minor actual_patch <<<"$actual"
    IFS=. read -r required_major required_minor required_patch <<<"$required"
    actual_patch=${actual_patch:-0}
    required_patch=${required_patch:-0}
    ((actual_major > required_major ||
      (actual_major == required_major && actual_minor > required_minor) ||
      (actual_major == required_major && actual_minor == required_minor && actual_patch >= required_patch)))
}

repo_root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd -P)
source "${repo_root}/packaging/linux/appimage-tools.sh"

appimage_tools_dir=
if appimage_tools_dir=$(ketupaview_find_appimage_tools "${APPIMAGE_TOOLS_DIR:-}" 2>/dev/null); then
    add_check 'AppImage pinned tools' PASS "$appimage_tools_dir (all pinned hashes match)"
else
    appimage_hint=${APPIMAGE_TOOLS_DIR:-${HOME:-~}/tools/appimage}
    add_check 'AppImage pinned tools' WARN "No hash-valid tool set found under $appimage_hint. AppImage packaging is optional for development; set APPIMAGE_TOOLS_DIR to a directory containing the pinned set."
fi

manifest_path="$repo_root/vcpkg.json"
manifest_baseline=$(sed -n 's/.*"builtin-baseline"[[:space:]]*:[[:space:]]*"\([0-9a-fA-F]*\)".*/\1/p' "$manifest_path" | head -n 1)
missing_manifest_packages=()
for package in libarchive libzip libwebp libraw openjpeg libheif pkgconf; do
    grep -q "\"${package}\"" "$manifest_path" || missing_manifest_packages+=("$package")
done
if [[ $manifest_baseline =~ ^[0-9a-fA-F]{40}$ ]] && ((${#missing_manifest_packages[@]} == 0)); then
    add_check 'vcpkg manifest' PASS "Pinned baseline $manifest_baseline includes HEIC decoding and pkgconf host dependencies."
else
    add_check 'vcpkg manifest' FAIL "vcpkg.json needs a 40-digit baseline and required archive/HEIC codecs; missing ${missing_manifest_packages[*]}"
fi

platform=$(uname -s)
case "$platform" in
    Linux*)
        triplet=${VCPKG_TARGET_TRIPLET:-x64-linux}
        tiff_name=libqtiff.so
        ;;
    Darwin*)
        triplet=${VCPKG_TARGET_TRIPLET:-arm64-osx}
        tiff_name=libqtiff.dylib
        add_check 'macOS status' WARN 'macOS remains experimental and unverified; this preflight does not imply supported native builds or packaging.'
        ;;
    *)
        triplet=${VCPKG_TARGET_TRIPLET:-x64-linux}
        tiff_name=libqtiff.so
        add_check 'Platform' WARN "Unexpected shell platform: $platform"
        ;;
esac

cmake=$(command -v cmake || true)
if [[ -z $cmake ]]; then
    add_check CMake FAIL 'CMake 3.30+ is required. Install CMake and add it to PATH.'
else
    cmake_version=$($cmake --version 2>/dev/null | sed -n 's/^cmake version \([0-9.]*\).*/\1/p' | head -n 1)
    if [[ -n $cmake_version ]] && version_at_least "$cmake_version" 3.30.0; then
        add_check CMake PASS "$cmake_version ($cmake)"
    else
        add_check CMake FAIL "Found ${cmake_version:-unknown}; install CMake 3.30 or newer."
    fi
fi

git=$(command -v git || true)
if [[ -n $git ]]; then add_check Git PASS "$git"
else add_check Git FAIL 'Git is required for pinned KDE sources. Install Git and add it to PATH.'; fi

ninja=$(command -v ninja || true)
if [[ -n $ninja ]]; then add_check Ninja PASS "$ninja"
else add_check Ninja FAIL 'The shared presets use Ninja. Install Ninja and add it to PATH.'; fi

compiler=${CXX:-}
if [[ -z $compiler ]]; then
    compiler=$(command -v c++ || command -v g++ || command -v clang++ || true)
fi
if [[ -z $compiler ]]; then
    add_check 'C++ compiler' FAIL 'A C++20-capable compiler is required. Install GCC or Clang and configure CXX if needed.'
else
    compiler_version=$($compiler --version 2>/dev/null | head -n 1 || true)
    add_check 'C++ compiler' PASS "$compiler_version ($compiler)"
fi

qt_root=${QT_ROOT:-${QTDIR:-}}
qmake=
if [[ -n $qt_root ]]; then
    for candidate in "$qt_root/bin/qmake" "$qt_root/bin/qmake6"; do
        if [[ -x $candidate ]]; then qmake=$candidate; break; fi
    done
fi
qt_version=
if [[ -n $qmake ]]; then
    qt_version=$($qmake -query QT_VERSION 2>/dev/null || "$qmake" --version 2>/dev/null | sed -n 's/.*Using Qt version \([0-9.]*\).*/\1/p' | head -n 1)
fi
if [[ -z $qt_version ]]; then
    add_check 'Qt 6.12.x' FAIL 'Set QT_ROOT or QTDIR to the selected Qt 6.12.x SDK containing bin/qmake.'
elif [[ $qt_version == 6.12.* ]]; then
    add_check 'Qt 6.12.x' PASS "$qt_version ($qt_root)"
else
    add_check 'Qt 6.12.x' FAIL "Found Qt $qt_version at $qt_root; install/select the matching Qt 6.12.x kit."
fi

tiff_plugin=${qt_root:+$qt_root/plugins/imageformats/$tiff_name}
if [[ -n $tiff_plugin && -f $tiff_plugin ]]; then
    add_check 'Qt Image Formats (TIFF)' PASS "$tiff_plugin"
else
    add_check 'Qt Image Formats (TIFF)' FAIL "${tiff_name} is missing under '${qt_root:-<unset>}/plugins/imageformats'. Install the Qt Image Formats module for the same Qt SDK; this check does not install it."
fi
if [[ $platform == Linux* ]]; then
    qt_dbus_config="${qt_root}/lib/cmake/Qt6DBus/Qt6DBusConfig.cmake"
    if [[ -f $qt_dbus_config ]]; then
        add_check 'Qt DBus' PASS "$qt_dbus_config (Linux file-manager selection)"
    else
        add_check 'Qt DBus' FAIL "Qt6DBusConfig.cmake is missing under '${qt_root:-<unset>}/lib/cmake/Qt6DBus'. Install the Qt DBus module for this SDK."
    fi
fi

vcpkg_root=${VCPKG_ROOT:-}
if [[ -n $vcpkg_root && -x $vcpkg_root/vcpkg && -f $vcpkg_root/scripts/buildsystems/vcpkg.cmake ]]; then
    add_check vcpkg PASS "$vcpkg_root (manifest baseline is read from vcpkg.json)"
    vcpkg_missing=0
else
    vcpkg_missing=1
fi

manifest_prefix="$repo_root/build/ide/linux-debug/vcpkg_installed/$triplet"
classic_prefix=${VCPKG_INSTALLED_DIR:-}
if [[ -z $classic_prefix && -n $vcpkg_root ]]; then classic_prefix="$vcpkg_root/installed/$triplet"; fi
dependency_prefix=${KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX:-}
if [[ -z $dependency_prefix ]]; then
    for candidate in "$manifest_prefix" "$classic_prefix"; do
        if [[ -d $candidate ]]; then dependency_prefix=$candidate; break; fi
    done
fi
required_packages=(libwebp libraw openjpeg libheif libde265)
prefix_packages_ready=0
if [[ -n $dependency_prefix && -d $dependency_prefix ]]; then
    missing_packages=()
    for package in "${required_packages[@]}"; do
        [[ -d "$dependency_prefix/share/$package" ]] || missing_packages+=("$package")
    done
    if ((${#missing_packages[@]} == 0)); then
        add_check 'vcpkg libraries' PASS "${required_packages[*]} under $dependency_prefix"
        prefix_packages_ready=1
    else
        add_check 'vcpkg libraries' FAIL "Missing ${missing_packages[*]} under $dependency_prefix. Restore the vcpkg manifest or set KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX to a complete $triplet prefix."
    fi
else
    add_check 'vcpkg libraries' WARN "No installed $triplet prefix found yet. The Linux workflow restores libarchive, libzip, libwebp, libraw, openjpeg, libheif and libde265 through vcpkg before configure."
fi

if [[ -n $dependency_prefix && -d $dependency_prefix ]]; then
    missing_cmake_configs=()
    for relative in share/WebP/WebPConfig.cmake share/libraw/librawConfig.cmake share/openjpeg/OpenJPEGConfig.cmake share/libheif/libheif-config.cmake; do
        [[ -f "$dependency_prefix/$relative" ]] || missing_cmake_configs+=("$relative")
    done
    if ((${#missing_cmake_configs[@]} == 0)); then
        add_check 'CMake package discovery' PASS "WebP, LibRaw, OpenJPEG and libheif config files resolve under $dependency_prefix."
    else
        add_check 'CMake package discovery' FAIL "Missing ${missing_cmake_configs[*]} under $dependency_prefix. Restore the vcpkg packages for $triplet."
    fi
else
    add_check 'CMake package discovery' WARN 'No installed prefix to inspect yet; vcpkg restore/configure must make the required CMake package configs available.'
fi

libzip_ready=0
if [[ -n $dependency_prefix && -d "$dependency_prefix/share/libzip" ]]; then
    add_check 'libzip CMake package' PASS "$dependency_prefix/share/libzip"
    libzip_ready=1
elif [[ -n ${LIBZIP_DIR:-} && -f ${LIBZIP_DIR}/libzip-config.cmake ||
        -n ${LIBZIP_DIR:-} && -f ${LIBZIP_DIR}/libzipConfig.cmake ]]; then
    add_check 'libzip CMake package' PASS "LIBZIP_DIR=$LIBZIP_DIR"
    libzip_ready=1
else
    add_check 'libzip CMake package' FAIL 'libzip is missing from the selected vcpkg prefix. Install libzip or set LIBZIP_DIR to its CMake package directory.'
fi

archive_ready=0
if [[ -n $dependency_prefix && -d "$dependency_prefix/share/libarchive" ]]; then
    add_check 'libarchive development package' PASS "$dependency_prefix/share/libarchive"
    archive_ready=1
elif command -v pkg-config >/dev/null 2>&1 && pkg-config --exists libarchive; then
    add_check 'libarchive development package' PASS "system libarchive $(pkg-config --modversion libarchive) via pkg-config"
    archive_ready=1
elif [[ -f /usr/include/archive.h || -f /usr/local/include/archive.h ]]; then
    add_check 'libarchive development package' PASS 'system archive.h found (CMake FindLibArchive will resolve the library)'
    archive_ready=1
else
    add_check 'libarchive development package' FAIL 'Install the libarchive development package or provide it in KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX.'
fi

if ((vcpkg_missing)); then
    if ((prefix_packages_ready && libzip_ready && archive_ready)); then
        add_check vcpkg WARN 'No vcpkg checkout found, but the configured classic/prefix workflow has all required installed packages. Set VCPKG_ROOT if you need to restore or update dependencies.'
    else
        add_check vcpkg FAIL 'Set VCPKG_ROOT to a vcpkg checkout with the vcpkg executable and scripts/buildsystems/vcpkg.cmake; the current installed prefixes are incomplete.'
    fi
fi

kde_build=${KETUPAVIEW_BUILD_DIR:-$repo_root/build/ide/linux-debug}
kde_cache=${KETUPAVIEW_KDE_SOURCE_ROOT:-}
if [[ -z $kde_cache && -r "$kde_build/CMakeCache.txt" ]]; then
    kde_cache=$(sed -n 's/^KETUPAVIEW_KDE_SOURCE_ROOT:PATH=//p' "$kde_build/CMakeCache.txt" | tail -n 1)
fi
if [[ -z $kde_cache ]]; then kde_cache="$kde_build/kfsrc"; fi
if [[ -n $git && -d $kde_cache ]]; then
    add_check 'KDE KImageFormats/KArchive/ECM 6.31.0' PASS "Pinned CMake-managed sources are cached at $kde_cache; KDE KImageFormats is distinct from Qt Image Formats."
else
    add_check 'KDE KImageFormats/KArchive/ECM 6.31.0' WARN 'First configure fetches pinned KDE 6.31.0 sources; Git and network access are needed unless an existing build cache is available. These are not separate manual Qt Image Formats installs.'
fi

format_smoke=
format_smoke_build=
if [[ -n ${KETUPAVIEW_BUILD_DIR:-} ]]; then
    build_candidates=("$KETUPAVIEW_BUILD_DIR")
else
    build_candidates=("$repo_root/build/ide/linux-debug" "$repo_root/build/ide/linux-release")
fi
for build in "${build_candidates[@]}"; do
    candidate="$build/ketupaview_image_format_tests"
    if [[ -x $candidate ]]; then format_smoke=$candidate; format_smoke_build=$build; break; fi
done
if [[ -n $format_smoke ]]; then
    plugin_path=$format_smoke_build
    [[ -z ${QT_PLUGIN_PATH:-} ]] || plugin_path="$plugin_path:$QT_PLUGIN_PATH"
    library_path="$format_smoke_build/kimageformats-prefix/lib"
    [[ -z $qt_root ]] || library_path="$qt_root/lib:$library_path"
    [[ -z $dependency_prefix ]] || library_path="$library_path:$dependency_prefix/lib"
    run_format_smoke() {
        if ((json)); then
            KETUPAVIEW_TEST_PLUGIN_ROOT="$format_smoke_build" \
            QT_PLUGIN_PATH="$plugin_path" \
            QT_QPA_PLATFORM=offscreen \
            LD_LIBRARY_PATH="$library_path${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
            "$format_smoke" >&2
        else
            KETUPAVIEW_TEST_PLUGIN_ROOT="$format_smoke_build" \
            QT_PLUGIN_PATH="$plugin_path" \
            QT_QPA_PLATFORM=offscreen \
            LD_LIBRARY_PATH="$library_path${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
            "$format_smoke"
        fi
    }
    if run_format_smoke; then
        add_check 'Qt/KImageFormats decode smoke' PASS "Existing image-format test decoded fixtures using plugins from $format_smoke_build."
    else
        add_check 'Qt/KImageFormats decode smoke' FAIL 'ketupaview_image_format_tests failed. Stage the selected Qt/KDE plugins and resolve missing runtime libraries, then rerun this check.'
    fi
else
    add_check 'Qt/KImageFormats decode smoke' WARN 'No built image-format test executable found. After configure/build, run ctest --test-dir <build-dir> -R ketupaview_image_format_tests to verify actual TIFF/KImageFormats decoding; a plugin directory alone is not a decode test.'
fi

if ((json)); then
    if ! command -v python3 >/dev/null 2>&1; then
        echo 'JSON output requires Python 3; rerun without --json.' >&2
        exit 2
    fi
    python3 - "$has_failures" "${check_names[@]}" -- "${check_statuses[@]}" -- "${check_details[@]}" <<'PY'
import json
import sys

args = sys.argv[1:]
failed = args[0] == "1"
first = args.index("--")
second = args.index("--", first + 1)
names = args[1:first]
statuses = args[first + 1:second]
details = args[second + 1:]
print(json.dumps({
    "platform": "Linux/macOS",
    "result": "FAIL" if failed else "PASS",
    "checks": [
        {"name": name, "status": status, "detail": detail}
        for name, status, detail in zip(names, statuses, details)
    ],
}, indent=2))
PY
else
    for index in "${!check_names[@]}"; do
        printf '%-5s %s: %s\n' "${check_statuses[index]}" "${check_names[index]}" "${check_details[index]}"
    done
    if ((has_failures)); then
        echo 'Environment check failed. No software or system configuration was changed.' >&2
    else
        echo 'Required tool checks passed. Warnings identify optional post-build checks or first-configure work.'
    fi
fi

((has_failures == 0))
