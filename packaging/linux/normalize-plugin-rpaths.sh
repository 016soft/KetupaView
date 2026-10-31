#!/usr/bin/env bash
# Normalize Qt plugins that retained the conda/SDK RPATH after linuxdeploy.
# In the AppDir layout, plugins are below usr/plugins/<type>/, while matching
# Qt and codec shared libraries are below usr/lib/.
set -euo pipefail
if (( $# != 1 )); then
    echo 'Usage: normalize-plugin-rpaths.sh <AppDir>' >&2
    exit 2
fi
appdir=$(realpath "$1")
plugins_dir="$appdir/usr/plugins"
libraries_dir="$appdir/usr/lib"
[[ -d "$plugins_dir" && -d "$libraries_dir" ]] || {
    echo "Missing AppDir plugin or library directory: $appdir" >&2
    exit 1
}
command -v readelf >/dev/null || { echo 'readelf is required for AppImage RPATH checks.' >&2; exit 1; }
command -v patchelf >/dev/null || { echo 'patchelf is required for AppImage RPATH fixes.' >&2; exit 1; }

plugin_search_path() {
    readelf -d "$1" | sed -n '/(RPATH)\|(RUNPATH)/s/.*\[\(.*\)\].*/\1/p' | head -n 1
}

fixed=0
checked=0
while IFS= read -r -d '' plugin; do
    checked=$((checked + 1))
    old_path=$(plugin_search_path "$plugin")
    case "$old_path" in
        '$ORIGIN/../../..')
            # Upstream Qt/conda's original RPATH resolves to AppDir/, not
            # AppDir/usr/lib. On Fedora, libqjpeg cannot locate bundled
            # libjpeg.so.8 and libqsvg loads an incompatible host QtSvg.
            patchelf --set-rpath '$ORIGIN/../../lib:$ORIGIN' "$plugin"
            fixed=$((fixed + 1))
            echo "Fixed bundled Qt plugin RPATH: $(realpath --relative-to="$appdir" "$plugin")"
            ;;
        *'$ORIGIN/../../..'*)
            echo "Unexpected Qt plugin RPATH; refusing a destructive rewrite: $plugin ($old_path)" >&2
            exit 1
            ;;
    esac
done < <(find "$plugins_dir" -type f -name '*.so' -print0)

# Ubuntu 18.04's host libjpeg may mask a broken AppImage, so check the bundle.
for soname in libjpeg.so.8 libQt6Svg.so.6; do
    [[ -s "$libraries_dir/$soname" ]] || {
        echo "Required bundled Qt image dependency missing: $libraries_dir/$soname" >&2
        exit 1
    }
done
for plugin_name in libqjpeg.so libqsvg.so; do
    plugin="$plugins_dir/imageformats/$plugin_name"
    [[ -s "$plugin" ]] || {
        echo "Required bundled Qt image plugin missing: $plugin" >&2
        exit 1
    }
    path=$(plugin_search_path "$plugin")
    case "$path" in
        *'$ORIGIN/../../lib'*) ;;
        *)
            echo "Qt image plugin does not search AppDir/usr/lib: $plugin ($path)" >&2
            exit 1
            ;;
    esac
done
echo "PASS: checked $checked bundled image/display plugins; corrected $fixed SDK RPATHs."
