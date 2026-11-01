#!/usr/bin/env bash
# Validate and read the single authoritative lockfile for AppImage packaging tools.
# Usage: appimage-tools-lock.sh <lockfile> [check|checksums|records]
set -euo pipefail
lock=${1:?Usage: appimage-tools-lock.sh <lockfile> [check|checksums|records]}
mode=${2:-check}
[[ -r "$lock" ]] || { echo "Missing AppImage lockfile: $lock" >&2; exit 1; }
case "$mode" in check|checksums|records) ;; *) echo "Invalid lockfile mode: $mode" >&2; exit 2;; esac
awk -v mode="$mode" '
  BEGIN {
    expected["linuxdeploy-x86_64.AppImage"]=1
    expected["linuxdeploy-plugin-qt-x86_64.AppImage"]=1
    expected["appimagetool-x86_64.AppImage"]=1
    expected["runtime-x86_64"]=1
  }
  /^[[:space:]]*(#|$)/ {next}
  {
    hash=$1; name=$2; url=$3
    if (NF != 3 || hash !~ /^[a-f0-9]+$/ || length(hash)!=64 ||
        ! (name in expected) || seen[name]++ ||
        url !~ /^https:\/\/github.com\// ||
        url !~ /\/releases\/download\// ||
        url ~ /\/releases\/download\/(continuous|latest)\// ||
        url !~ ("/" name "$")) {
      print "Invalid, duplicate, or mutable AppImage tool lock entry at line " NR > "/dev/stderr"
      fail=1
    }
    if (mode=="checksums") print hash "  " name
    if (mode=="records") print hash " " name " " url
    count++
  }
  END {
    if (count!=4) {print "Expected exactly four AppImage packaging tools" > "/dev/stderr";fail=1}
    for (name in expected) if (!seen[name]) {print "Missing tool: " name > "/dev/stderr";fail=1}
    if (fail) exit 1
  }
' "$lock"
