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

# The normal SDK and conda-forge Qt can link image plugins differently.
# Require each JPEG/QtSvg SONAME only if the plugin needs it; do not mandate
# conda-forge's libjpeg.so.8 in a separately built official Qt SDK.
for plugin_name in libqjpeg.so libqsvg.so; do
    plugin="$plugins_dir/imageformats/$plugin_name"
    if [[ ! -s "$plugin" ]]; then
        if [[ "$plugin_name" == libqjpeg.so ]]; then
            echo "Required Qt JPEG image plugin missing: $plugin" >&2
            exit 1
        fi
        echo 'Optional Qt SVG plugin is not present in this SDK.'
        continue
    fi
    path=$(plugin_search_path "$plugin")
    case "$path" in
        *'$ORIGIN/../../lib'*) ;;
        *)
            echo "Qt image plugin does not search AppDir/usr/lib: $plugin ($path)" >&2
            exit 1
            ;;
    esac
    while IFS= read -r soname; do
        case "$soname" in
            libjpeg.so.*|libQt6Svg.so.*)
                [[ -s "$libraries_dir/$soname" ]] || {
                    echo "Bundled image dependency missing for $plugin_name: $soname" >&2
                    exit 1
                }
                ;;
        esac
    done < <(readelf -d "$plugin" |
              sed -n 's/.*Shared library: \[\(.*\)\].*/\1/p')
done
echo "PASS: checked $checked bundled image/display plugins; corrected $fixed SDK RPATHs."
