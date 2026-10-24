#!/bin/sh

# linuxdeploy's original AppRun sets up the bundled Qt and library paths. Keep
# it as the delegate and only default the platform theme to Qt's portal plugin.
APPDIR=$(CDPATH= cd -- "$(dirname -- "$(readlink -f -- "$0")")" && pwd)
export APPDIR
export QT_QPA_PLATFORMTHEME="${QT_QPA_PLATFORMTHEME:-xdgdesktopportal}"
exec "${APPDIR}/AppRun.ketupaview" "$@"
