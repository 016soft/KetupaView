#!/usr/bin/env bash

_ketupaview_appimage_tools_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
_ketupaview_appimage_tools_manifest="${_ketupaview_appimage_tools_dir}/appimage-tools.lock"
_ketupaview_appimage_tools_lock_script="${_ketupaview_appimage_tools_dir}/appimage-tools-lock.sh"
_ketupaview_appimage_tool_names=(
    linuxdeploy-x86_64.AppImage
    linuxdeploy-plugin-qt-x86_64.AppImage
    appimagetool-x86_64.AppImage
    runtime-x86_64
)

_ketupaview_appimage_tools_valid() {
    local candidate=$1
    local tool
    [[ -d $candidate ]] || return 1
    for tool in "${_ketupaview_appimage_tool_names[@]}"; do
        [[ -x "${candidate}/${tool}" ]] || return 1
    done
    (cd "$candidate" && bash "$_ketupaview_appimage_tools_lock_script" "$_ketupaview_appimage_tools_manifest" checksums | sha256sum --check --status)
}

ketupaview_find_appimage_tools() {
    local requested=${1:-${APPIMAGE_TOOLS_DIR:-}}
    local base candidate
    local -a candidates=()
    local -a pinned_directories=()

    if [[ -n $requested ]]; then
        base=$(realpath -m "$requested")
        if [[ $(basename "$base") == ketupaview-pinned-* ]]; then
            candidates+=("$base")
        else
            mapfile -t pinned_directories < <(compgen -G "${base}/ketupaview-pinned-*" | sort -r)
            if ((${#pinned_directories[@]} > 0)); then
                mapfile -t pinned_directories < <(printf '%s\n' "${pinned_directories[@]}" | sort -r)
                candidates+=("${pinned_directories[@]}")
            fi
            candidates+=("$base")
        fi
    else
        base="${HOME:-}/tools/appimage"
        mapfile -t pinned_directories < <(compgen -G "${base}/ketupaview-pinned-*" | sort -r)
        if ((${#pinned_directories[@]} > 0)); then
            mapfile -t pinned_directories < <(printf '%s\n' "${pinned_directories[@]}" | sort -r)
            candidates+=("${pinned_directories[@]}")
        fi
        candidates+=("$base")
    fi

    for candidate in "${candidates[@]}"; do
        if _ketupaview_appimage_tools_valid "$candidate" 2>/dev/null; then
            realpath "$candidate"
            return 0
        fi
    done

    printf '%s\n' \
        'No directory with all four executable AppImage tools and matching pinned SHA-256 hashes was found.' \
        "Checked: ${candidates[*]:-<no candidate directories>}" \
        'Set APPIMAGE_TOOLS_DIR to the pinned tool directory, or place a hash-matching ketupaview-pinned-* directory under ~/tools/appimage.' >&2
    return 1
}
