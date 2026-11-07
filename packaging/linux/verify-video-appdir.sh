#!/usr/bin/env bash
# Verify the video runtime inside a KetupaView AppDir:
#   - usr/lib/libmpv.so.2 is present and has the SONAME libmpv.so.2;
#   - every library libmpv needs resolves, from the AppDir or from the
#     documented host-library list (external-libraries.txt);
#   - no graphics driver library ("host-only") is inside the AppDir;
#   - Qt's OpenGL modules and XCB GL integration plugins are present;
#   - the libmpv closure does not require a "not-needed" host library (the
#     Vulkan loader, VA-API/VDPAU/CUDA, JACK, PipeWire: often missing, so only
#     optional run-time use is allowed), unless --allow-optional-host-libraries
#     is given for a local test package;
#   - optionally, the bundled executable passes its strict video self-check
#     with a sanitized environment (no host library path, no user config);
#     --require-decoder-only also refuses a libmpv build with encoders;
#   - optionally, writes an inventory of the closure (origin, SONAME, SHA-256).
#
# Usage: verify-video-appdir.sh <AppDir> [--self-check <video-file>]
#            [--require-decoder-only] [--allow-optional-host-libraries] [--inventory <file>]
set -euo pipefail

usage() {
    echo 'Usage: verify-video-appdir.sh <AppDir> [--self-check <video-file>] [--require-decoder-only] [--allow-optional-host-libraries] [--inventory <file>]' >&2
    exit 2
}
(( $# >= 1 )) || usage
appdir=$(realpath "$1")
shift
self_check_file=''
self_check_options=(--require-bundled-mpv)
allow_optional=0
inventory=''
while (( $# > 0 )); do
    case "$1" in
        --self-check)
            (( $# > 1 )) || usage
            self_check_file=$(realpath "$2")
            [[ -r "$self_check_file" ]] || { echo "Self-check video not readable: $2" >&2; exit 2; }
            shift ;;
        --require-decoder-only) self_check_options+=(--require-decoder-only) ;;
        --allow-optional-host-libraries) allow_optional=1 ;;
        --inventory) (( $# > 1 )) || usage; inventory=$2; shift ;;
        *) usage ;;
    esac
    shift
done
script_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
external_list="${script_dir}/external-libraries.txt"
[[ -r "$external_list" ]] || { echo "Missing $external_list" >&2; exit 1; }
for tool in readelf ldd; do
    command -v "$tool" >/dev/null || { echo "$tool is required for the video AppDir checks" >&2; exit 1; }
done
lib_dir="${appdir}/usr/lib"
failures=0
fail() { echo "FAIL: $*" >&2; failures=$((failures + 1)); }

# Pattern classes from the shared list.
host_patterns=()
host_only_patterns=()
not_needed_patterns=()
while read -r class pattern rest; do
    [[ -z "${class:-}" || "$class" == \#* ]] && continue
    [[ -n "${pattern:-}" && -z "${rest:-}" ]] || { echo "Malformed line in $external_list: $class $pattern $rest" >&2; exit 1; }
    case "$class" in
        host) host_patterns+=("$pattern") ;;
        host-only) host_only_patterns+=("$pattern") ;;
        not-needed) host_only_patterns+=("$pattern"); not_needed_patterns+=("$pattern") ;;
        *) echo "Unknown class '$class' in $external_list" >&2; exit 1 ;;
    esac
done < "$external_list"
matches_any() {
    local name=$1 pattern
    shift
    for pattern in "$@"; do
        # shellcheck disable=SC2053 # intentional glob match
        [[ "$name" == $pattern ]] && return 0
    done
    return 1
}

mpv_library="${lib_dir}/libmpv.so.2"
if [[ ! -e "$mpv_library" ]]; then
    fail "the AppDir has no bundled libmpv: $mpv_library"
else
    soname=$(readelf -d "$mpv_library" | sed -n 's/.*(SONAME).*\[\(.*\)\].*/\1/p' | head -n 1)
    [[ "$soname" == libmpv.so.2 ]] || fail "bundled libmpv has SONAME '$soname', expected libmpv.so.2"

    # The dependency closure, resolved with only the AppDir on the library
    # path. Host libraries are allowed only when listed as host libraries.
    linkage=$(env -i LD_LIBRARY_PATH="$lib_dir" ldd "$mpv_library" 2>&1) || {
        fail "ldd could not inspect $mpv_library: $linkage"
        linkage=''
    }
    bundled=0
    host=0
    inventory_lines=()
    while read -r name arrow resolved _; do
        if [[ "$name" == /* && "$arrow" != '=>' ]]; then
            # A DT_NEEDED entry with an absolute path is always loaded from
            # that host path, whatever the AppDir contains.
            case "$name" in
                "${appdir}/"*|*/ld-linux*.so*) ;;
                *) fail "a library in the libmpv closure needs the absolute host path $name" ;;
            esac
            continue
        fi
        [[ "$arrow" == '=>' ]] || continue  # the loader and vdso lines
        if (( allow_optional == 0 )) && matches_any "$name" "${not_needed_patterns[@]}"; then
            fail "the libmpv closure requires $name, which may only be used optionally (KetupaView renders through OpenGL; many hosts lack it)"
        fi
        if [[ "$resolved" == 'not' ]]; then
            fail "libmpv dependency is missing: $name"
        elif [[ "$resolved" == "${appdir}/"* ]]; then
            if matches_any "$name" "${host_only_patterns[@]}"; then
                fail "graphics driver library is bundled: $resolved"
            fi
            bundled=$((bundled + 1))
            inventory_lines+=("bundled ${name} $(sha256sum "$resolved" | cut -d ' ' -f 1) ${resolved#"${appdir}/"}")
        elif matches_any "$name" "${host_patterns[@]}" "${host_only_patterns[@]}"; then
            host=$((host + 1))
            inventory_lines+=("host ${name} - ${resolved}")
        else
            fail "libmpv dependency resolves from the host instead of the AppDir: $name => $resolved"
        fi
    done <<< "$linkage"
    echo "libmpv closure: ${bundled} bundled, ${host} host libraries"
    if [[ -n "$inventory" ]]; then
        {
            echo '# libmpv.so.2 dependency closure: origin soname sha256 path'
            echo "bundled libmpv.so.2 $(sha256sum "$mpv_library" | cut -d ' ' -f 1) usr/lib/libmpv.so.2"
            if (( ${#inventory_lines[@]} > 0 )); then printf '%s\n' "${inventory_lines[@]}" | sort -u; fi
        } > "$inventory"
    fi
fi

# No driver-stack library anywhere in the AppDir.
while IFS= read -r -d '' file; do
    name=$(basename "$file")
    if matches_any "$name" "${host_only_patterns[@]}"; then
        fail "graphics driver library must not be bundled: ${file#"${appdir}/"}"
    fi
done < <(find "$appdir/usr" \( -type f -o -type l \) -name '*.so*' -print0)

for qt_library in libQt6OpenGL.so.6 libQt6OpenGLWidgets.so.6; do
    [[ -e "${lib_dir}/${qt_library}" ]] || fail "Qt OpenGL runtime missing: usr/lib/${qt_library}"
done
# XCB sessions need an XCB GL integration to create the OpenGL context the
# player renders into (Wayland is checked by qt-wayland.sh).
compgen -G "${appdir}/usr/plugins/xcbglintegrations/libqxcb-*-integration.so" >/dev/null ||
    fail 'Qt XCB OpenGL integration plugins are missing: usr/plugins/xcbglintegrations'

if (( failures == 0 )) && [[ -n "$self_check_file" ]]; then
    home=$(mktemp -d)
    status=0
    env -i HOME="$home" PATH=/usr/bin:/bin LD_LIBRARY_PATH="$lib_dir" \
        XDG_CONFIG_HOME="$home/config" XDG_CACHE_HOME="$home/cache" \
        "${appdir}/usr/bin/ketupaview" --video-library-check "$self_check_file" \
        "${self_check_options[@]}" || status=$?
    rmdir "$home" 2>/dev/null || true
    (( status == 0 )) || fail "packaged video self-check failed with exit code $status"
fi

if (( failures > 0 )); then
    echo "Video AppDir verification failed with ${failures} problem(s): $appdir" >&2
    exit 1
fi
echo "PASS: video runtime verified in $appdir"
