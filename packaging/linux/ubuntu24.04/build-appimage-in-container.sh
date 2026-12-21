#!/usr/bin/env bash
# Runs inside the appimage-builder image (see Dockerfile and build.sh).
# Configures KetupaView with its SYSTEM dependency provider (Ubuntu 24.04
# packages) and the official Qt 6.12 SDK, builds it, runs CTest and packages
# the main AppImage with packaging/linux/build-appimage.sh.
#
# Mounts: the source tree at /workspace/ketupaview (read-write: the build tree
# lives inside it), the output directory at /workspace/output, and the pinned
# AppImage tools at $APPIMAGE_TOOLS_DIR.
# Optional environment:
#   KV_PACKAGE               file name of the AppImage (KetupaView-x86_64.AppImage)
#   KV_BUILD_DIR             build tree, relative to the source root
#   KV_EXPORT_RUNTIME_TESTS  1: also export the video decoding test and its
#                            fixtures, to rerun them against the finished
#                            AppImage in a clean runtime image (CI does)
set -euo pipefail
: "${QT_ROOT:?}"
: "${APPIMAGE_TOOLS_DIR:?}"
jobs="${KETUPAVIEW_BUILD_JOBS:-4}"
source_dir=/workspace/ketupaview
out=/workspace/output
cd "$source_dir"
dir="$source_dir/${KV_BUILD_DIR:-build/ci/linux-ubuntu24-system}"
package_name="${KV_PACKAGE:-KetupaView-x86_64.AppImage}"
mkdir -p "$out"

# Qt's SDK FFmpeg has no software AV1 decoder (as on Windows): without an
# AV1-capable GPU the player must report the clip as undecodable.
export KETUPAVIEW_TEST_AV1_MAY_NEED_HARDWARE=1

cmake --preset linux-system-release -B "$dir" \
    -DCMAKE_PREFIX_PATH="$QT_ROOT" \
    -DKETUPAVIEW_ENABLE_VIDEO=ON
grep -qx 'KETUPAVIEW_DEPENDENCY_PROVIDER:STRING=SYSTEM' "$dir/CMakeCache.txt"
# The application must use the official SDK, not an Ubuntu Qt package.
grep -qx "Qt6Core_DIR:PATH=$QT_ROOT/lib/cmake/Qt6Core" "$dir/CMakeCache.txt" || {
    echo 'ERROR: the build did not select the official Qt 6.12 SDK' >&2
    grep '^Qt6Core_DIR' "$dir/CMakeCache.txt" >&2
    exit 1
}
cmake --build "$dir" --parallel "$jobs"
ctest --test-dir "$dir" --output-on-failure --parallel 1

if [[ "${KV_EXPORT_RUNTIME_TESTS:-0}" == 1 ]]; then
    video_test="$dir/ketupaview_qt_video_player_tests"
    test -x "$video_test" || { echo 'Missing Qt Multimedia decoding test' >&2; exit 1; }
    install -m 755 "$video_test" "$out/ketupaview_qt_video_player_tests"
    mkdir -p "$out/video-fixtures"
    for clip in video_clip.mp4 video_clip_hevc_aac.mkv video_clip_vp9_opus.webm \
                video_clip_av1_opus.mp4 video_clip_rotated90.mp4; do
        install -m 644 "tests/fixtures/$clip" "$out/video-fixtures/$clip"
    done
fi

stage=$(mktemp -d /tmp/ketupaview-ubuntu24-appimage.XXXXXX)
trap 'rm -rf "$stage"' EXIT
bash packaging/linux/build-appimage.sh --require-video "$dir" "$stage" "$APPIMAGE_TOOLS_DIR"

appdir="$stage/KetupaView.AppDir"
inventory="$appdir/usr/share/doc/ketupaview/BUNDLED-DISTRIBUTION-PACKAGES.txt"
test -s "$inventory"
install -m 644 "$inventory" "$out/appimage-distribution-packages.txt"
(cd "$appdir/usr/lib" && find . -type f -name '*.so*' -printf '%s\t%P\n' | sort -k2) \
    > "$out/appimage-libraries.txt"

# No encoders and no GPL FFmpeg may be shipped. Ubuntu's libheif keeps its
# encoders in separate plugin packages, which are not installed; fail if one
# arrives through a dependency anyway.
if forbidden=$(grep -E '(libx264|libx265|libaom|libSvtAv1Enc|librav1e|libkvazaar|libopenh264)\.so' \
        "$out/appimage-libraries.txt"); then
    echo 'ERROR: the AppImage bundles encoder libraries:' >&2
    echo "$forbidden" >&2
    exit 1
fi
for library in libavcodec libavformat libavutil libswresample libswscale; do
    file=$(find "$appdir/usr/lib" -maxdepth 1 -type f -name "$library.so.*" -print -quit)
    [[ -n "$file" ]] || { echo "ERROR: FFmpeg $library is not bundled" >&2; exit 1; }
    license=$(grep -a -o -m 1 -E '(L)?GPL version [0-9.]+ or later' "$file" | head -n 1)
    [[ "$license" == LGPL* ]] || {
        echo "ERROR: bundled $library is not an LGPL build (found: ${license:-unknown})" >&2
        exit 1
    }
done
# The Ubuntu HEVC decoder plugin must be the bundled one.
test -s "$appdir/usr/lib/libheif-plugins/libheif-libde265.so"
grep -q 'LIBHEIF_PLUGIN_PATH' "$appdir/AppRun"

install -m 755 "$stage/KetupaView-x86_64.AppImage" "$out/$package_name"
# The version and commit the package was built from, for release manifests.
install -m 644 "$dir/ketupaview-version.json" "$out/ketupaview-version.json"
(cd "$out" && sha256sum "$package_name" > SHA256SUMS)
echo "PASS: $out/$package_name"
