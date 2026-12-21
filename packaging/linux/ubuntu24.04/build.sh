#!/usr/bin/env bash
# Build the main KetupaView AppImage the way releases are built: in an Ubuntu
# 24.04 container with Ubuntu's libraries and the official Qt 6.12 SDK.
# Needs Docker on a Linux x86_64 host and network access for the image and the
# pinned AppImage tools.
#
# Usage: packaging/linux/ubuntu24.04/build.sh [--output DIR] [--jobs N]
#
# The output directory (default release/linux-ubuntu24.04_<id>) and the build
# tree (build/release/linux-ubuntu24.04_<id>) must not exist yet. The pinned
# AppImage tools are cached in $APPIMAGE_TOOLS_DIR, by default
# ~/.cache/ketupaview/appimage-tools.
set -euo pipefail

script_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
source_dir=$(cd "$script_dir/../../.." && pwd -P)
image=ketupaview/appimage-builder:ubuntu24.04
jobs=$(nproc)
output=''

while (($#)); do
    case "$1" in
        --output) output=${2:?--output needs a directory}; shift 2 ;;
        --jobs) jobs=${2:?--jobs needs a number}; shift 2 ;;
        -h|--help) sed -n '2,13p' "$0"; exit 0 ;;
        *) echo "Unknown argument: $1" >&2; exit 2 ;;
    esac
done

[[ $(uname -s) == Linux && $(uname -m) == x86_64 ]] || {
    echo 'The AppImage is built on Linux x86_64.' >&2; exit 1;
}
command -v docker >/dev/null || { echo 'Docker is required.' >&2; exit 1; }

id="$(date -u +%Y%m%d-%H%M%S)"
if commit=$(git -C "$source_dir" rev-parse --short=12 HEAD 2>/dev/null); then
    id="${id}_${commit}"
fi
build_relative="build/release/linux-ubuntu24.04_$id"
output=$(realpath -m "${output:-$source_dir/release/linux-ubuntu24.04_$id}")
for destination in "$output" "$source_dir/$build_relative"; do
    if [[ -e "$destination" ]]; then
        echo "Refusing to reuse an existing directory: $destination" >&2
        exit 1
    fi
done

tools=$(realpath -m "${APPIMAGE_TOOLS_DIR:-${XDG_CACHE_HOME:-$HOME/.cache}/ketupaview/appimage-tools}")
bash "$source_dir/packaging/linux/download-appimage-tools.sh" "$tools"

docker build --target appimage-builder --build-arg "BUILD_JOBS=$jobs" \
    -t "$image" -f "$script_dir/Dockerfile" "$script_dir"

mkdir -p "$output"
docker run --rm --user "$(id -u):$(id -g)" \
    -e HOME=/tmp -e APPIMAGE_TOOLS_DIR=/workspace/appimage-tools \
    -e KV_BUILD_DIR="$build_relative" \
    -v "$source_dir:/workspace/ketupaview" \
    -v "$tools:/workspace/appimage-tools:ro" \
    -v "$output:/workspace/output" \
    "$image" bash /workspace/ketupaview/packaging/linux/ubuntu24.04/build-appimage-in-container.sh

echo "AppImage: $output/KetupaView-x86_64.AppImage"
