#!/usr/bin/env bash
# Download the four AppImage packaging tools pinned in appimage-tools.lock and
# verify each against its SHA-256 before it is kept.
# Usage: download-appimage-tools.sh <tools-dir>
#
# Files that already match the lock are reused, so the directory can serve as
# a cache across builds. Only the versioned release URLs in the lock are used;
# a file whose hash does not match is never kept.
set -euo pipefail

directory=${1:?Usage: download-appimage-tools.sh <tools-dir>}
script_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
lock="$script_dir/appimage-tools.lock"
lock_script="$script_dir/appimage-tools-lock.sh"

# Validate the whole lock before downloading anything.
bash "$lock_script" "$lock" check
mkdir -p "$directory"
directory=$(realpath "$directory")

partial=''
trap '[[ -z "$partial" ]] || rm -f -- "$partial"' EXIT
while read -r hash name url; do
    target="$directory/$name"
    if [[ -f "$target" && ! -L "$target" ]] &&
        printf '%s  %s\n' "$hash" "$target" | sha256sum --check --status; then
        echo "Reuse verified AppImage tool: $name"
        chmod 755 "$target"
        continue
    fi
    partial=$(mktemp "$directory/.$name.XXXXXXXX")
    echo "Download pinned AppImage tool: $name"
    curl --fail --location --show-error --silent --retry 3 --retry-all-errors \
        --retry-delay 2 --connect-timeout 20 --max-time 180 \
        --output "$partial" "$url"
    printf '%s  %s\n' "$hash" "$partial" | sha256sum --check --status || {
        echo "SHA-256 mismatch for $name; the download is not kept" >&2
        exit 1
    }
    chmod 755 "$partial"
    mv -f -- "$partial" "$target"
    partial=''
done < <(bash "$lock_script" "$lock" records)

(cd "$directory" && bash "$lock_script" "$lock" checksums | sha256sum --check --status)
echo "PASS: the four AppImage tools in $directory match appimage-tools.lock"
