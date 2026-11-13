#!/bin/sh

# linuxdeploy's original AppRun sets up the bundled Qt and library paths. Keep
# it as the delegate and only default the platform theme to Qt's portal plugin.
APPDIR=$(CDPATH= cd -- "$(dirname -- "$(readlink -f -- "$0")")" && pwd)
export APPDIR
export QT_QPA_PLATFORMTHEME="${QT_QPA_PLATFORMTHEME:-xdgdesktopportal}"
# Packages built from distribution libraries bundle libheif's decoder plugins;
# never let the bundled libheif load plugins of a host libheif instead.
if [ -d "${APPDIR}/usr/lib/libheif-plugins" ]; then
    export LIBHEIF_PLUGIN_PATH="${APPDIR}/usr/lib/libheif-plugins"
fi
exec "${APPDIR}/AppRun.ketupaview" "$@"
