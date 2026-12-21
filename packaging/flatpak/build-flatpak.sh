#!/usr/bin/env bash
# Build the KetupaView Flatpak bundle from this checkout with flatpak-builder.
# Needs Linux x86_64, Flatpak 1.16+ and flatpak-builder (the command, or
# Flathub's org.flatpak.Builder app); the KDE runtime and SDK are installed
# for the current user from Flathub when missing.
#
# Usage: packaging/flatpak/build-flatpak.sh [--output DIR]
#
# The bundle goes to DIR (default release/flatpak_<id>), which must not exist;
# flatpak-builder's state and build trees go to build/flatpak/<id>. Install the
# result with: flatpak install --user DIR/KetupaView-x86_64.flatpak
set -euo pipefail

app_id=com.ketupaview.KetupaView
script_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
source_dir=$(cd "$script_dir/../.." && pwd -P)
manifest="$script_dir/$app_id.json"
package=KetupaView-x86_64.flatpak
output=''

while (($#)); do
    case "$1" in
        --output) output=${2:?--output needs a directory}; shift 2 ;;
        -h|--help) sed -n '2,11p' "$0"; exit 0 ;;
        *) echo "Unknown argument: $1" >&2; exit 2 ;;
    esac
done

[[ $(uname -s) == Linux && $(uname -m) == x86_64 ]] || {
    echo 'The Flatpak is built on Linux x86_64.' >&2; exit 1;
}
for tool in flatpak python3; do
    command -v "$tool" >/dev/null || { echo "$tool is required." >&2; exit 1; }
done
if command -v flatpak-builder >/dev/null; then
    builder=(flatpak-builder)
elif flatpak info org.flatpak.Builder >/dev/null 2>&1; then
    builder=(flatpak run org.flatpak.Builder)
else
    echo 'flatpak-builder is required: install it, or run' >&2
    echo '  flatpak install --user flathub org.flatpak.Builder' >&2
    exit 1
fi
version=$(flatpak --version | awk '{print $2}')
if [[ "$(printf '%s\n' 1.16 "$version" | sort -V | head -n 1)" != 1.16 ]]; then
    echo "Flatpak 1.16 or newer is required (found $version)." >&2
    exit 1
fi

id="$(date -u +%Y%m%d-%H%M%S)"
commit=''
if git -C "$source_dir" rev-parse --verify HEAD >/dev/null 2>&1; then
    id="${id}_$(git -C "$source_dir" rev-parse --short=12 HEAD)"
    # The build cannot see .git; it records the commit only for a clean tree.
    if [[ -z "$(git -C "$source_dir" status --porcelain --untracked-files=normal)" ]]; then
        commit=$(git -C "$source_dir" rev-parse HEAD)
    else
        echo 'Warning: uncommitted changes; the build records no source commit.' >&2
    fi
fi
work="$source_dir/build/flatpak/$id"
output=$(realpath -m "${output:-$source_dir/release/flatpak_$id}")
for destination in "$output" "$work"; do
    if [[ -e "$destination" ]]; then
        echo "Refusing to reuse an existing directory: $destination" >&2
        exit 1
    fi
done

runtime_branch=$(python3 -c \
    'import json, sys; print(json.load(open(sys.argv[1]))["runtime-version"])' "$manifest")
if [[ "$runtime_branch" == *-beta ]]; then
    remote=flathub-beta
    remote_url=https://flathub.org/beta-repo/flathub-beta.flatpakrepo
else
    remote=flathub
    remote_url=https://dl.flathub.org/repo/flathub.flatpakrepo
fi
flatpak remote-add --user --if-not-exists "$remote" "$remote_url"
flatpak install --user --noninteractive -y "$remote" \
    "org.kde.Platform//$runtime_branch" "org.kde.Sdk//$runtime_branch"

# The application names the codec extension that plays H.264/HEVC when a video
# cannot be decoded. Its branch follows the runtime's Freedesktop base.
codecs_branch=$(flatpak info --user --show-metadata "org.kde.Platform//$runtime_branch" | awk '
    /^\[/ { inside = ($0 == "[Extension org.freedesktop.Platform.codecs-extra]") }
    inside && /^versions? *=/ { sub(/^[^=]*= */, ""); split($0, list, ";"); print list[1]; exit }')
[[ "$codecs_branch" =~ ^[0-9]+\.[0-9]+-extra$ ]] || {
    echo "No codecs-extra branch in the metadata of org.kde.Platform//$runtime_branch" >&2
    exit 1
}

# The manifest names its source relative to itself; the generated copy lives
# elsewhere, so it names the source tree by its absolute path instead.
mkdir -p "$work" "$output"
python3 - "$manifest" "$work/$app_id.json" "$source_dir" "$commit" \
    "org.freedesktop.Platform.codecs-extra//$codecs_branch" <<'PY'
import json
import pathlib
import sys
source, target, source_dir, commit, codec_extension = sys.argv[1:]
data = json.loads(pathlib.Path(source).read_text())
application = data["modules"][-1]
assert application["name"] == "ketupaview"
application["sources"][0]["path"] = source_dir
environment = application.setdefault("build-options", {}).setdefault("env", {})
environment["KETUPAVIEW_FLATPAK_CODEC_EXTENSION"] = codec_extension
if commit:
    environment["KETUPAVIEW_SOURCE_COMMIT"] = commit
pathlib.Path(target).write_text(json.dumps(data, indent=2) + "\n")
PY

"${builder[@]}" --user --force-clean --state-dir="$work/state" \
    --repo="$work/repo" "$work/build" "$work/$app_id.json"
flatpak build-bundle "$work/repo" "$output/$package" "$app_id" --runtime-repo="$remote_url"
(cd "$output" && sha256sum "$package" > SHA256SUMS)
echo "Flatpak bundle: $output/$package"
echo "Install it with: flatpak install --user $output/$package"
