#!/usr/bin/env bash
# Regression tests for packaging/linux/verify-video-appdir.sh and for the
# strict `--video-library-check --require-bundled-mpv` mode on Linux.
#
# A synthetic AppDir is assembled from the build's own libmpv (the runtime
# recorded in ketupaview-video-build.txt) and its dependency closure, linked
# rather than copied, the same way linuxdeploy lays it out: usr/bin/ketupaview
# and usr/lib/*. Driver-stack libraries are left out, as build-appimage.sh
# does. The cases then break the AppDir one way at a time.
#
# Usage: linux_video_appdir_tests.sh <ketupaview> <video-build-info> <qt-plugin-dir>
#                                    <source-dir> <video-file> <work-parent>
set -euo pipefail
(( $# == 6 )) || { echo 'wrong arguments' >&2; exit 2; }
executable=$1 build_info=$2 qt_plugins=$3 source_dir=$4 video=$5 parent=$6
verify="${source_dir}/packaging/linux/verify-video-appdir.sh"
runtime=$(sed -n 's/^mpv_runtime_path=//p' "$build_info")
[[ -r "$runtime" ]] || { echo "SKIP: the build recorded no libmpv runtime" >&2; exit 77; }

mkdir -p "$parent"
work=$(mktemp -d "${parent}/video-appdir.XXXXXX")
cleanup() {
    # Only ever the directory mktemp just created.
    [[ -n "$work" && "$work" == "${parent}/video-appdir."* && -d "$work" ]] && rm -rf -- "$work"
}
trap cleanup EXIT
appdir="${work}/KetupaView.AppDir"
lib="${appdir}/usr/lib"
mkdir -p "${appdir}/usr/bin" "$lib" "${appdir}/usr/plugins"
# Hard link (or copy) so the executable's own directory is inside the AppDir.
ln "$executable" "${appdir}/usr/bin/ketupaview" 2>/dev/null ||
    cp "$executable" "${appdir}/usr/bin/ketupaview"

host_only=()
while read -r class pattern _; do
    [[ "$class" == host-only ]] && host_only+=("$pattern")
done < "${source_dir}/packaging/linux/external-libraries.txt"
is_host_only() {
    local pattern
    for pattern in "${host_only[@]}"; do
        # shellcheck disable=SC2053
        [[ "$1" == $pattern ]] && return 0
    done
    return 1
}
# Absolute DT_NEEDED entries (Arch's libmpv needs /usr/lib/libmujs.so) always
# load the host file. A correct bundle rewrites them to plain SONAMEs, so the
# test does the same on a private copy, after first checking that the
# verifier catches the unmodified library.
absolute_needed=$(readelf -d "$runtime" | sed -n 's/.*(NEEDED).*\[\(\/[^]]*\)\].*/\1/p')
ln -s "$runtime" "${lib}/libmpv.so.2"
link_closure() {
    local name arrow resolved
    while read -r name arrow resolved _; do
        if [[ "$name" == /* && "$arrow" != '=>' && "$name" != */ld-linux* ]]; then
            ln -sf "$name" "${lib}/$(basename "$name")"
            continue
        fi
        [[ "$arrow" == '=>' && "$resolved" == /* ]] || continue
        is_host_only "$name" || ln -sf "$resolved" "${lib}/${name}"
    done < <(ldd "$1")
}
link_closure "$runtime"
while read -r name arrow resolved _; do
    case "$name" in
        libQt6OpenGL.so.6|libQt6OpenGLWidgets.so.6) ln -sf "$resolved" "${lib}/${name}" ;;
    esac
done < <(ldd "$executable")
ln -s "${qt_plugins}/xcbglintegrations" "${appdir}/usr/plugins/xcbglintegrations"

failures=0
expect() {
    local description=$1 expected=$2
    shift 2
    local status=0
    "$@" >"${work}/output.log" 2>&1 || status=$?
    if (( status == expected )); then
        echo "PASS: $description"
    else
        echo "FAIL: $description (exit $status, expected $expected)"
        sed 's/^/    /' "${work}/output.log"
        failures=$((failures + 1))
    fi
}
check() {
    env -i HOME="$work" PATH=/usr/bin:/bin LD_LIBRARY_PATH="$lib" \
        "${appdir}/usr/bin/ketupaview" --video-library-check "$video" "$@"
}
if [[ -n "$absolute_needed" ]]; then
    expect "verification rejects an absolute DT_NEEDED path ($absolute_needed)" 1 \
        bash "$verify" "$appdir"
    rm -f -- "${lib}/libmpv.so.2"
    cp "$runtime" "${lib}/libmpv.so.2"
    for needed in $absolute_needed; do
        if command -v patchelf >/dev/null; then
            patchelf --replace-needed "$needed" "$(basename "$needed")" "${lib}/libmpv.so.2"
        else
            # Same-length rewrite of the string table entry: the basename,
            # padded with NUL bytes, at the same offset.
            python3 -I -c 'import sys
path, old = sys.argv[1], sys.argv[2].encode() + b"\0"
new = old.rsplit(b"/", 1)[1].ljust(len(old), b"\0")
data = open(path, "rb").read()
if data.count(old) < 1: sys.exit("needed entry not found")
open(path, "wb").write(data.replace(old, new))' "${lib}/libmpv.so.2" "$needed"
        fi
    done
    expect 'verification accepts the rewritten DT_NEEDED entries' 0 bash "$verify" "$appdir"
fi
# Libraries opened with dlopen at run time (for example SDL3 behind Arch's
# SDL2 compatibility library) are not in any ldd closure; take the ones the
# strict check reports, as a packager adding --library entries would.
for _ in 1 2 3; do
    outside=$(check --require-bundled-mpv 2>&1 |
        sed -n 's/^video-library-check:   loaded \[OUTSIDE PACKAGE\] //p') || true
    [[ -n "$outside" ]] || break
    for library in $outside; do
        ln -sf "$library" "${lib}/$(basename "$library")"
    done
done

dependency=$(find "$lib" -maxdepth 1 -name 'libavcodec.so.*' -printf '%f\n' | head -n 1)
[[ -n "$dependency" ]] || { echo 'libmpv does not link libavcodec dynamically' >&2; exit 1; }

expect 'complete AppDir passes verification and the strict self-check' 0 \
    bash "$verify" "$appdir" --self-check "$video"
expect 'strict self-check passes in the complete AppDir' 0 check --require-bundled-mpv

mv "${lib}/${dependency}" "${work}/${dependency}"
expect "verification rejects $dependency resolving from the host" 1 bash "$verify" "$appdir"
expect "strict self-check reports $dependency loaded from the host" 7 check --require-bundled-mpv
mv "${work}/${dependency}" "${lib}/${dependency}"

driver=$(ldd "$runtime" | awk '$1 ~ /^libdrm\.so|^libva\.so|^libvulkan\.so|^libEGL\.so/ && $3 ~ /^\// {print $1 " " $3; exit}') || true
if [[ -n "$driver" ]]; then
    ln -s "${driver#* }" "${lib}/${driver%% *}"
    expect "verification rejects a bundled driver library (${driver%% *})" 1 bash "$verify" "$appdir"
    expect "strict self-check rejects a bundled driver library (${driver%% *})" 7 check --require-bundled-mpv
    mv "${lib}/${driver%% *}" "${work}/removed-driver-link"
fi

mv "${appdir}/usr/plugins/xcbglintegrations" "${work}/xcbglintegrations"
expect 'verification requires the XCB GL integration plugins' 1 bash "$verify" "$appdir"
mv "${work}/xcbglintegrations" "${appdir}/usr/plugins/xcbglintegrations"

mv "${lib}/libmpv.so.2" "${work}/libmpv-link"
expect 'verification rejects an AppDir without libmpv' 1 bash "$verify" "$appdir"
expect 'strict self-check never falls back to the system libmpv' 4 check --require-bundled-mpv

printf 'not a library\n' > "${lib}/libmpv.so.2"
expect 'strict self-check reports an unloadable libmpv' 5 check --require-bundled-mpv
mv "${lib}/libmpv.so.2" "${work}/libmpv-text"

ln -s "$(ldd "$runtime" | awk '$1 == "libz.so.1" {print $3}')" "${lib}/libmpv.so.2"
expect 'strict self-check reports an incompatible libmpv' 6 check --require-bundled-mpv

if (( failures > 0 )); then
    echo "${failures} AppDir test(s) failed"
    exit 1
fi
echo 'All video AppDir tests passed'
