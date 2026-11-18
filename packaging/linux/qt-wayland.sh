#!/usr/bin/env bash
# Shared Qt 6.12 Wayland deployment checks for the release and Bionic packagers.
# Source this file from the packager; do not run it as a standalone script.

ketupaview_require_wayland_sdk() {
    local qt_plugin_root="$1"
    local qt_library_root="$2"
    KETUPAVIEW_WAYLAND_PLUGIN_ROOT="$qt_plugin_root"
    KETUPAVIEW_WAYLAND_LIBRARY_ROOT="$qt_library_root"
    KETUPAVIEW_WAYLAND_CLIENT_LIBRARY="$qt_library_root/libQt6WaylandClient.so.6"
    [[ -r "$qt_plugin_root/platforms/libqwayland.so" ]] || {
        echo "ERROR: missing Qt 6.12 Wayland plugin: $qt_plugin_root/platforms/libqwayland.so" >&2
        echo 'Install the Qt Wayland module matching the Qt SDK version.' >&2
        return 1
    }
    [[ -r "$KETUPAVIEW_WAYLAND_CLIENT_LIBRARY" ]] || {
        echo "ERROR: missing Qt Wayland client runtime: $KETUPAVIEW_WAYLAND_CLIENT_LIBRARY" >&2
        return 1
    }
    # Qt 6.10+ uses the unified libqwayland.so platform plugin.
    # The linuxdeploy Qt plugin includes xcb by default; add Wayland.
    export EXTRA_PLATFORM_PLUGINS="libqwayland.so"
}

ketupaview_stage_wayland_integrations() {
    local appdir="$1"
    local category plugin library soname resolved
    local -a plugins=()
    for category in wayland-decoration-client wayland-graphics-integration-client \
                    wayland-shell-integration; do
        [[ -d "$KETUPAVIEW_WAYLAND_PLUGIN_ROOT/$category" ]] || continue
        mkdir -p "$appdir/usr/plugins/$category"
        cp -a "$KETUPAVIEW_WAYLAND_PLUGIN_ROOT/$category/." "$appdir/usr/plugins/$category/"
        while IFS= read -r -d '' plugin; do
            plugins+=("$plugin")
        done < <(find "$KETUPAVIEW_WAYLAND_PLUGIN_ROOT/$category" -type f -name '*.so' -print0)
    done

    # The integrations are dlopen-ed by Qt, not linked from the executable.
    # Stage their Qt SDK libraries explicitly: linuxdeploy will not always
    # discover this dependency chain from the main platform plugin alone.
    for plugin in "${plugins[@]}"; do
        while IFS= read -r library; do
            [[ "$library" == *' => '* ]] || continue
            resolved=${library#* => }
            resolved=${resolved%% (*}
            # ldd reports a library found through the plugin's own RPATH as
            # <plugin dir>/../../lib/<name>; compare its canonical location.
            [[ "$resolved" == /* ]] || continue
            resolved=$(realpath -m -- "$resolved")
            case "$resolved" in
                "$KETUPAVIEW_WAYLAND_LIBRARY_ROOT"/libQt6*.so*)
                    soname=${library%% => *}
                    # ldd indents its lines with a tab.
                    soname=${soname##*[[:space:]]}
                    [[ "$soname" == libQt6*.so.* ]] || continue
                    if [[ ! -e "$appdir/usr/lib/$soname" ]]; then
                        cp -L "$resolved" "$appdir/usr/lib/$soname"
                    fi
                    ;;
            esac
        done < <(LD_LIBRARY_PATH="$KETUPAVIEW_WAYLAND_LIBRARY_ROOT${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" ldd "$plugin")
    done
}

ketupaview_verify_wayland_appdir() {
    local appdir="$1"
    local plugin
    for plugin in libqxcb.so libqwayland.so; do
        [[ -s "$appdir/usr/plugins/platforms/$plugin" ]] || {
            echo "ERROR: AppDir missing Qt display plugin $plugin" >&2
            return 1
        }
    done
    [[ -e "$appdir/usr/lib/libQt6WaylandClient.so.6" ]] || {
        echo 'ERROR: AppDir missing Qt Wayland client runtime' >&2
        return 1
    }
}
