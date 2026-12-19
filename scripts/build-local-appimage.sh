#!/usr/bin/env bash
set -euo pipefail

project_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd -P)

if [[ $(uname -s) != Linux || $(uname -m) != x86_64 ]]; then
    echo 'This AppImage builder requires Linux x86_64 (Ubuntu 24.04 is the verified baseline).' >&2
    exit 1
fi

ask_value() {
    local variable_name=$1
    local prompt=$2
    local default_value=$3
    local required=$4
    local value

    while true; do
        if [[ -n $default_value ]]; then
            read -r -p "$prompt [$default_value]: " value
            value=${value:-$default_value}
        else
            read -r -p "$prompt: " value
        fi
        if [[ -n $value || $required != yes ]]; then
            printf -v "$variable_name" '%s' "$value"
            return
        fi
        echo 'A value is required.' >&2
    done
}

expand_home_path() {
    case $1 in
        '~') printf '%s\n' "$HOME" ;;
        '~/'*) printf '%s/%s\n' "$HOME" "${1#\~/}" ;;
        *) printf '%s\n' "$1" ;;
    esac
}

cmake_is_supported() {
    local executable=$1 version major=0 minor=0 patch=0
    version=$($executable --version 2>/dev/null |
        sed -n '1s/^cmake version \([0-9.]*\).*/\1/p')
    [[ -n $version ]] || return 1
    IFS=. read -r major minor patch <<<"$version"
    [[ $major =~ ^[0-9]+$ && $minor =~ ^[0-9]+$ ]] || return 1
    ((major > 3 || (major == 3 && minor >= 30)))
}

discover_cmake() {
    local candidate
    local -a candidates=()
    if [[ -n ${CMAKE_EXE:-} ]]; then
        candidates+=("$CMAKE_EXE")
    fi
    candidate=$(command -v cmake || true)
    [[ -z $candidate ]] || candidates+=("$candidate")

    shopt -s nullglob
    local local_cmake_candidates=(
        "$HOME"/.local/share/ketupaview-tools/cmake-*/cmake/data/bin/cmake
        "$HOME"/tools/cmake-*/bin/cmake
    )
    shopt -u nullglob
    if ((${#local_cmake_candidates[@]} > 0)); then
        while IFS= read -r candidate; do
            candidates+=("$candidate")
        done < <(printf '%s\n' "${local_cmake_candidates[@]}" | sort -V -r)
    fi

    for candidate in "${candidates[@]}"; do
        candidate=$(expand_home_path "$candidate")
        if [[ -x $candidate ]] && cmake_is_supported "$candidate"; then
            realpath "$candidate"
            return 0
        fi
    done
    return 1
}

qt_sdk_at() {
    local candidate qmake version
    candidate=$(expand_home_path "$1")
    for qmake in "$candidate/bin/qmake" "$candidate/bin/qmake6" \
                 "$candidate/gcc_64/bin/qmake" "$candidate/linux_gcc_64/bin/qmake"; do
        if [[ -x $qmake ]]; then
            version=$($qmake -query QT_VERSION 2>/dev/null || true)
            if [[ $version == 6.12.* ]]; then
                if [[ $qmake == */gcc_64/bin/qmake || $qmake == */linux_gcc_64/bin/qmake ]]; then
                    candidate=${qmake%/bin/qmake}
                fi
                realpath "$candidate"
                return 0
            fi
        fi
    done
    return 1
}

discover_qt_root() {
    local candidate qmake qt_core_dir cache
    for candidate in "${QT_ROOT:-}" "${QTDIR:-}"; do
        [[ -n $candidate ]] || continue
        if qt_sdk_at "$candidate"; then return 0; fi
    done

    for qmake in "$(command -v qmake6 || true)" "$(command -v qmake || true)"; do
        [[ -x $qmake ]] || continue
        candidate=$($qmake -query QT_INSTALL_PREFIX 2>/dev/null || true)
        if [[ -n $candidate ]] && qt_sdk_at "$candidate"; then return 0; fi
    done

    shopt -s nullglob
    local caches=(
        "$project_dir"/build/ide/linux-debug/CMakeCache.txt
        "$project_dir"/build/ide/linux-release/CMakeCache.txt
        "$project_dir"/build/agents/*/linux-debug/CMakeCache.txt
        "$project_dir"/build/agents/*/linux-release/CMakeCache.txt
    )
    shopt -u nullglob
    for cache in "${caches[@]}"; do
        [[ -r $cache ]] || continue
        qt_core_dir=$(sed -n 's/^Qt6Core_DIR:[^=]*=//p' "$cache" | tail -n 1)
        [[ -n $qt_core_dir ]] || continue
        candidate=$(realpath -m "$qt_core_dir/../../..")
        if qt_sdk_at "$candidate"; then return 0; fi
    done

    shopt -s nullglob
    local candidates=("$HOME"/Qt/6.12.*/gcc_64 "$HOME"/Qt/6.12.*/linux_gcc_64)
    shopt -u nullglob
    for candidate in "${candidates[@]}"; do
        if qt_sdk_at "$candidate"; then return 0; fi
    done
    return 1
}

has_image_dependencies() {
    local prefix=$1
    [[ -d "$prefix/share/libwebp" && -d "$prefix/share/libraw" &&
       -d "$prefix/share/openjpeg" ]]
}

discover_dependency_prefix() {
    local candidate
    local -a candidates=()
    [[ -n ${KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX:-} ]] &&
        candidates+=("$KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX")
    candidates+=(
        "$project_dir/build/ide/linux-release/vcpkg_installed/x64-linux"
        "$project_dir/build/ide/linux-debug/vcpkg_installed/x64-linux"
        "$HOME/.local/share/ketupaview-tools/kif-vcpkg-installed/x64-linux"
    )
    if [[ -n ${VCPKG_ROOT:-} ]]; then
        candidates+=("$VCPKG_ROOT/installed/x64-linux")
    fi
    if [[ -n ${VCPKG_INSTALLED_DIR:-} ]]; then
        candidates+=("$VCPKG_INSTALLED_DIR" "$VCPKG_INSTALLED_DIR/x64-linux")
    fi

    for candidate in "${candidates[@]}"; do
        candidate=$(expand_home_path "$candidate")
        if has_image_dependencies "$candidate"; then
            realpath "$candidate"
            return 0
        fi
    done
    return 1
}

has_libzip_config() {
    [[ -f "$1/libzip-config.cmake" || -f "$1/libzipConfig.cmake" ]]
}

discover_libzip_dir() {
    local candidate cache
    if [[ -n ${LIBZIP_DIR:-} ]]; then
        candidate=$(expand_home_path "$LIBZIP_DIR")
        if has_libzip_config "$candidate"; then
            realpath "$candidate"
            return 0
        fi
    fi
    for candidate in \
        "$KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX/share/libzip" \
        "$KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX/lib/cmake/libzip"; do
        if has_libzip_config "$candidate"; then
            realpath "$candidate"
            return 0
        fi
    done

    shopt -s nullglob
    local caches=(
        "$project_dir"/build/ide/linux-debug/CMakeCache.txt
        "$project_dir"/build/ide/linux-release/CMakeCache.txt
        "$project_dir"/build/agents/*/linux-debug/CMakeCache.txt
        "$project_dir"/build/agents/*/linux-release/CMakeCache.txt
    )
    shopt -u nullglob
    for cache in "${caches[@]}"; do
        [[ -r $cache ]] || continue
        candidate=$(sed -n 's/^libzip_DIR:[^=]*=//p' "$cache" | tail -n 1)
        [[ -n $candidate ]] || continue
        candidate=$(expand_home_path "$candidate")
        if has_libzip_config "$candidate"; then
            realpath "$candidate"
            return 0
        fi
    done
    return 1
}

CMAKE_EXE=$(discover_cmake || true)
if [[ -z $CMAKE_EXE ]]; then
    ask_value CMAKE_EXE 'CMake executable or path' '' yes
    CMAKE_EXE=$(expand_home_path "$CMAKE_EXE")
fi
if [[ ! -x $CMAKE_EXE ]] || ! cmake_is_supported "$CMAKE_EXE"; then
    echo "CMake 3.30+ executable not found or unsupported: $CMAKE_EXE" >&2
    exit 1
fi
CMAKE_EXE=$(realpath "$CMAKE_EXE")
CMAKE_BIN_DIR=$(dirname "$CMAKE_EXE")
export PATH="$CMAKE_BIN_DIR:$PATH"
export CMAKE_EXE

CTEST_EXE="$CMAKE_BIN_DIR/ctest"
if [[ ! -x $CTEST_EXE ]]; then
    CTEST_EXE=$(command -v ctest || true)
fi
if [[ -z $CTEST_EXE || ! -x $CTEST_EXE ]]; then
    echo 'CTest was not found beside CMake or on PATH.' >&2
    exit 1
fi

QT_ROOT=$(discover_qt_root || true)
if [[ -z $QT_ROOT ]]; then
    ask_value QT_ROOT 'Qt 6.12 Linux SDK root' '' yes
    QT_ROOT=$(qt_sdk_at "$QT_ROOT" || true)
fi
if [[ -z $QT_ROOT ]]; then
    echo 'Could not locate a Qt 6.12 SDK. Point QT_ROOT to the SDK itself (for example, ~/Qt/6.12.0/gcc_64).' >&2
    exit 1
fi
export QT_ROOT

restore_dependencies=no
if ! KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX=$(discover_dependency_prefix); then
    default_dependency_prefix=${KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX:-\
${HOME}/.local/share/ketupaview-tools/kif-vcpkg-installed/x64-linux}
    ask_value KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX \
        'Installed x64-linux dependency prefix' "$default_dependency_prefix" yes
    KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX=$(expand_home_path \
        "$KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX")
fi
if ! has_image_dependencies "$KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX"; then
    echo "Required vcpkg image packages are missing under $KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX." >&2
    VCPKG_ROOT=${VCPKG_ROOT:-}
    if [[ -z $VCPKG_ROOT ]]; then
        ask_value VCPKG_ROOT 'vcpkg checkout path' '' yes
    fi
    VCPKG_ROOT=$(expand_home_path "$VCPKG_ROOT")
    if [[ ! -x "$VCPKG_ROOT/vcpkg" ]]; then
        echo "vcpkg executable not found under VCPKG_ROOT: $VCPKG_ROOT/vcpkg" >&2
        exit 1
    fi
    if [[ $(basename "$KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX") != x64-linux ]]; then
        echo 'For vcpkg restore, the dependency prefix must end in x64-linux.' >&2
        exit 1
    fi
    ask_value restore_dependencies 'Restore the four missing packages now? [Y/n]' 'Y' no
    if [[ $restore_dependencies =~ ^[Nn]$ ]]; then
        echo 'Cancelled dependency restore; no build or package was created.'
        exit 0
    fi
    vcpkg_downloads=${VCPKG_DOWNLOADS:-$HOME/.cache/ketupaview-vcpkg/downloads}
    vcpkg_buildtrees="$HOME/.cache/ketupaview-vcpkg/buildtrees"
    mkdir -p "$vcpkg_downloads" "$vcpkg_buildtrees"
    export VCPKG_FORCE_SYSTEM_BINARIES=1
    export VCPKG_DOWNLOADS="$vcpkg_downloads"
    "$VCPKG_ROOT/vcpkg" install libraw openjpeg libwebp libzip \
        --triplet x64-linux --classic \
        --x-install-root="$(dirname "$KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX")" \
        --x-buildtrees-root="$vcpkg_buildtrees" \
        --downloads-root="$VCPKG_DOWNLOADS"
fi
export KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX

LIBZIP_DIR=$(discover_libzip_dir || true)
if [[ -z $LIBZIP_DIR ]]; then
    ask_value LIBZIP_DIR 'Separate libzip CMake package directory' '' yes
    LIBZIP_DIR=$(expand_home_path "$LIBZIP_DIR")
    if ! has_libzip_config "$LIBZIP_DIR"; then
        echo "libzip CMake config not found under: $LIBZIP_DIR" >&2
        exit 1
    fi
fi
if [[ -n $LIBZIP_DIR ]]; then
    export LIBZIP_DIR
else
    unset LIBZIP_DIR || true
fi

source "$project_dir/packaging/linux/appimage-tools.sh"
APPIMAGE_TOOLS_DIR=${APPIMAGE_TOOLS_DIR:-}
if [[ -n $APPIMAGE_TOOLS_DIR ]]; then
    APPIMAGE_TOOLS_DIR=$(expand_home_path "$APPIMAGE_TOOLS_DIR")
fi
if ! resolved_tools_dir=$(ketupaview_find_appimage_tools "$APPIMAGE_TOOLS_DIR" 2>/dev/null); then
    ask_value APPIMAGE_TOOLS_DIR 'Pinned AppImage tools directory' '' yes
    APPIMAGE_TOOLS_DIR=$(expand_home_path "$APPIMAGE_TOOLS_DIR")
    resolved_tools_dir=$(ketupaview_find_appimage_tools "$APPIMAGE_TOOLS_DIR") || exit 1
fi
APPIMAGE_TOOLS_DIR=$resolved_tools_dir
export APPIMAGE_TOOLS_DIR

RELEASE_ID=${RELEASE_ID:-"appimage-$(date +%Y%m%d-%H%M%S)"}
while true; do
    if [[ ! $RELEASE_ID =~ ^[A-Za-z0-9][A-Za-z0-9._-]*$ ]]; then
        echo 'Use only letters, digits, dots, underscores, and hyphens in the release ID.' >&2
        ask_value RELEASE_ID 'Unique release ID' '' yes
        continue
    fi
    build_dir="$project_dir/build/release/linux-x86_64_${RELEASE_ID}"
    release_dir="$project_dir/release/linux-x86_64_${RELEASE_ID}"
    if [[ -e $build_dir || -e $release_dir ]]; then
        echo 'That ID already has a build or release directory; choose another ID.' >&2
        ask_value RELEASE_ID 'Unique release ID' '' yes
        continue
    fi
    break
done

STAGING_PARENT=$(expand_home_path "${APPIMAGE_STAGING_PARENT:-$HOME}")
while true; do
    if [[ ! -d $STAGING_PARENT ]]; then
        echo "Staging parent is not a directory: $STAGING_PARENT" >&2
        ask_value STAGING_PARENT 'Temporary AppImage staging parent (must be on ext4)' '' yes
        STAGING_PARENT=$(expand_home_path "$STAGING_PARENT")
        continue
    fi
    filesystem_type=$(df --output=fstype "$STAGING_PARENT" | tail -n 1 | tr -d '[:space:]')
    if [[ $filesystem_type != ext4 ]]; then
        echo "Staging parent is on '$filesystem_type', not ext4. Choose an ext4 directory." >&2
        ask_value STAGING_PARENT 'Temporary AppImage staging parent (must be on ext4)' '' yes
        STAGING_PARENT=$(expand_home_path "$STAGING_PARENT")
        continue
    fi
    break
done

echo
echo "Project:       $project_dir"
echo "CMake:         $CMAKE_EXE"
echo "Qt SDK:        $QT_ROOT"
echo "Dependencies:  $KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX"
echo "AppImage tools: $APPIMAGE_TOOLS_DIR"
echo "Build tree:    $build_dir"
echo "Package dir:   $release_dir"
echo "Staging:       fresh directory under $STAGING_PARENT (ext4)"
read -r -p 'Continue with configure, build, tests, and packaging? [Y/n] ' confirmation
if [[ $confirmation =~ ^[Nn]$ ]]; then
    echo 'Cancelled; no build or package was created.'
    exit 0
fi

export KETUPAVIEW_BUILD_DIR="$build_dir"
cd "$project_dir"
bash "$project_dir/scripts/check-appimage-prefix-deps.sh"

"$CMAKE_EXE" --preset linux-release -B "$build_dir"
"$CMAKE_EXE" --build "$build_dir" --parallel
"$CTEST_EXE" --test-dir "$build_dir" --output-on-failure

staging_dir=$(mktemp -d "$STAGING_PARENT/ketupaview-appimage.XXXXXX")
trap 'rm -rf "$staging_dir"' EXIT
bash "$project_dir/packaging/linux/build-appimage.sh" "$build_dir" "$staging_dir"

mkdir -p "$project_dir/release"
mkdir "$release_dir"
install -m 755 "$staging_dir/KetupaView-x86_64.AppImage" \
    "$release_dir/KetupaView-x86_64.AppImage"
sha256sum "$release_dir/KetupaView-x86_64.AppImage"
echo "AppImage written to: $release_dir/KetupaView-x86_64.AppImage"
