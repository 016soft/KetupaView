#!/usr/bin/env bash
# Runs while the builder image is built, before any application code is
# compiled: the official Qt 6.12 SDK and the Ubuntu 24.04 packages must
# provide everything the KetupaView system-library build needs.
set -euo pipefail
: "${QT_ROOT:?}"
echo '=== Ubuntu 24.04 system libraries + official Qt 6.12 SDK preflight ==='
grep -E '^(NAME|VERSION_ID)=' /etc/os-release
getconf GNU_LIBC_VERSION
g++ --version | head -n 1
cmake --version | head -n 1

require_file() {
    [[ -e "$1" ]] || { echo "Missing required file: $1" >&2; exit 1; }
}
require_tool() {
    local name="$1" executable
    shift
    executable="$QT_ROOT/bin/$name"
    [[ -x "$executable" ]] || executable="$QT_ROOT/libexec/$name"
    [[ -x "$executable" ]] || { echo "Required Qt host tool missing: $name" >&2; exit 1; }
    "$executable" "$@" >/dev/null || {
        echo "Qt host tool '$name' cannot run on Ubuntu 24.04." >&2
        exit 1
    }
    echo "Qt host tool runs: $name"
}

qt_version=$("$QT_ROOT/bin/qmake" -query QT_VERSION)
[[ "$qt_version" == 6.12.* ]] || { echo "Expected Qt 6.12.x, found $qt_version" >&2; exit 1; }
require_tool moc -v
require_tool rcc --version
require_tool lrelease -version
require_tool lupdate -version

for file in \
    plugins/imageformats/libqtiff.so \
    plugins/platforms/libqxcb.so \
    plugins/platforms/libqwayland.so \
    plugins/platformthemes/libqxdgdesktopportal.so \
    plugins/multimedia/libffmpegmediaplugin.so \
    lib/libQt6WaylandClient.so.6 \
    lib/libQt6DBus.so.6 \
    lib/libQt6PrintSupport.so.6 \
    lib/libQt6Multimedia.so.6 \
    lib/cmake/Qt6LinguistTools \
    lib/cmake/Qt6Multimedia \
    translations/qtbase_de.qm; do
    require_file "$QT_ROOT/$file"
done

# Every Qt library and plugin the package uses must find its host libraries
# among the installed Ubuntu packages, or linking and linuxdeploy fail later.
unresolved=0
for elf in lib/libQt6Widgets.so.6 lib/libQt6Multimedia.so.6 lib/libQt6WaylandClient.so.6 \
           plugins/platforms/libqxcb.so plugins/platforms/libqwayland.so \
           plugins/multimedia/libffmpegmediaplugin.so \
           plugins/printsupport/libcupsprintersupport.so plugins/tls/libqopensslbackend.so \
           plugins/xcbglintegrations/libqxcb-egl-integration.so \
           plugins/xcbglintegrations/libqxcb-glx-integration.so \
           plugins/imageformats/libqtiff.so plugins/imageformats/libqjpeg.so \
           plugins/platformthemes/libqxdgdesktopportal.so; do
    if missing=$(ldd "$QT_ROOT/$elf" | grep 'not found'); then
        echo "Unresolved host libraries of $elf:" >&2
        echo "$missing" >&2
        unresolved=1
    fi
done
(( unresolved == 0 )) || exit 1

# Only an LGPL FFmpeg may be bundled (see AGENTS.md). Qt's SDK ships its own.
for library in libavcodec libavformat libavutil libswresample libswscale; do
    file=$(find "$QT_ROOT/lib" -maxdepth 1 -type f -name "$library.so.*" -print -quit)
    [[ -n "$file" ]] || { echo "Qt SDK has no bundled FFmpeg $library" >&2; exit 1; }
    license=$(grep -a -o -m 1 -E '(L)?GPL version [0-9.]+ or later' "$file" | head -n 1)
    [[ "$license" == LGPL* ]] || {
        echo "Qt SDK $library is not an LGPL build (found: ${license:-unknown})" >&2
        exit 1
    }
done
echo 'Qt SDK FFmpeg: LGPL build'

# Ubuntu 24.04 library versions, recorded in the image build log.
pkg-config --print-errors --exists libheif libde265 libraw lcms2 libwebp libarchive libzip libopenjp2
for module in libheif libde265 libraw lcms2 libwebp libarchive libzip libopenjp2; do
    printf 'Ubuntu %s: %s\n' "$module" "$(pkg-config --modversion "$module")"
done
# Ubuntu's libzip and OpenJPEG CMake packages fail when a program they refer
# to is not installed. Load them exactly as the application does, now, rather
# than after the whole image has been built.
probe=$(mktemp -d /tmp/ketupaview-cmake-probe.XXXXXX)
cat > "$probe/CMakeLists.txt" <<'CMAKE'
cmake_minimum_required(VERSION 3.30)
project(KetupaViewPackageProbe LANGUAGES C CXX)
find_package(LibArchive REQUIRED)
find_package(libzip CONFIG REQUIRED)
find_package(OpenJPEG CONFIG REQUIRED)
find_package(Qt6 6.12 REQUIRED COMPONENTS Core Gui Widgets Concurrent DBus LinguistTools Multimedia PrintSupport)
CMAKE
cmake -S "$probe" -B "$probe/build" -G Ninja -DCMAKE_PREFIX_PATH="$QT_ROOT" > "$probe/configure.log" 2>&1 || {
    cat "$probe/configure.log" >&2
    echo 'The Ubuntu CMake packages or the Qt SDK cannot be used by a CMake project.' >&2
    exit 1
}
if grep -B2 -A8 'references the file' "$probe/configure.log"; then
    echo 'A CMake package refers to a file that is not installed.' >&2
    exit 1
fi
rm -rf "$probe"
echo 'CMake finds libarchive, libzip, OpenJPEG and the Qt 6.12 modules.'

find /usr/lib/x86_64-linux-gnu/libheif -name 'libheif-libde265.so' | grep -q . || {
    echo 'libheif HEVC decoder plugin (libheif-plugin-libde265) is not installed' >&2
    exit 1
}
echo 'PASS: Qt 6.12 SDK and Ubuntu 24.04 development packages are complete.'
