#!/usr/bin/env bash
# AppImage packaging helpers for builds configured with
# KETUPAVIEW_DEPENDENCY_PROVIDER=SYSTEM: the codec and archive libraries come
# from the build distribution's packages instead of a vcpkg/conda prefix.
# Source this file from the packager; do not run it as a standalone script.

# Directory inside the AppDir that the launcher hands to libheif as
# LIBHEIF_PLUGIN_PATH. It always exists in a SYSTEM AppImage, even when empty,
# so the bundled libheif never loads a host's decoder plugins built for
# another libheif version.
KETUPAVIEW_LIBHEIF_PLUGIN_SUBDIR=usr/lib/libheif-plugins

# Debian and Ubuntu ship libheif's HEVC decoder as a separately loaded plugin
# (libheif-plugin-libde265) below an absolute build-time path, so linuxdeploy
# cannot discover it from the KDE HEIF plugin. Copy it into the AppDir and
# print its bundled path; print nothing when libheif links libde265 itself.
ketupaview_stage_libheif_decoder_plugin() {
    local kimg_heif_plugin="$1" appdir="$2"
    local linkage libheif plugin_root decoder_plugin target_dir
    target_dir="$appdir/$KETUPAVIEW_LIBHEIF_PLUGIN_SUBDIR"
    mkdir -p "$target_dir"
    linkage=$(ldd "$kimg_heif_plugin") || {
        echo "Could not inspect the KDE HEIF plugin: $kimg_heif_plugin" >&2
        return 1
    }
    libheif=$(awk '$1 ~ /^libheif\.so/ && $2 == "=>" && $3 ~ /^\// { print $3; exit }' <<< "$linkage")
    [[ -n "$libheif" ]] || {
        echo "The KDE HEIF plugin does not link a shared libheif: $kimg_heif_plugin" >&2
        return 1
    }
    if grep -q 'libde265\.so' < <(ldd "$libheif"); then
        return 0
    fi
    plugin_root="$(dirname "$(realpath "$libheif")")/libheif"
    decoder_plugin=
    if [[ -d "$plugin_root" ]]; then
        decoder_plugin=$(find "$plugin_root" -type f -name 'libheif-libde265.so' -print -quit)
    fi
    [[ -n "$decoder_plugin" ]] || {
        echo "libheif has no HEVC decoder: it neither links libde265 nor provides" >&2
        echo "libheif-libde265.so below $plugin_root (Ubuntu: libheif-plugin-libde265)." >&2
        return 1
    }
    cp -L "$decoder_plugin" "$target_dir/"
    printf '%s\n' "$target_dir/$(basename "$decoder_plugin")"
}

# The decoder plugin is dlopen-ed by the bundled libheif; without a search
# path of its own it would take libde265 from the host.
ketupaview_finish_libheif_decoder_plugin() {
    local appdir="$1" plugin
    while IFS= read -r -d '' plugin; do
        # shellcheck disable=SC2016 # $ORIGIN is expanded by the dynamic loader
        patchelf --set-rpath '$ORIGIN/..' "$plugin"
        if LD_LIBRARY_PATH='' ldd "$plugin" | grep -E 'libde265\.so' |
            grep -vF "$appdir/usr/lib/" >/dev/null; then
            echo "Bundled libheif decoder plugin does not use the AppDir's libde265: $plugin" >&2
            return 1
        fi
    done < <(find "$appdir/$KETUPAVIEW_LIBHEIF_PLUGIN_SUBDIR" -type f -name '*.so' -print0)
}

# linuxdeploy leaves these two libraries to the host although it bundles the
# libraries that need them (libgcrypt through libsystemd, MIT Kerberos through
# CUPS). Minimal Debian and Rocky Linux installations lack libgpg-error, and
# the application then fails to start. Bundle each one next to its user.
ketupaview_bundle_excluded_companions() {
    local appdir="$1" pair user companion resolved
    for pair in 'libgcrypt.so.20:libgpg-error.so.0' 'libkrb5.so.3:libcom_err.so.2'; do
        user="$appdir/usr/lib/${pair%%:*}"
        companion=${pair##*:}
        [[ -e "$user" && ! -e "$appdir/usr/lib/$companion" ]] || continue
        resolved=$(LD_LIBRARY_PATH='' ldd "$user" |
            awk -v name="$companion" '$1 == name && $2 == "=>" && $3 ~ /^\// { print $3; exit }')
        [[ -n "$resolved" ]] || {
            echo "Cannot locate $companion, needed by the bundled ${pair%%:*}" >&2
            return 1
        }
        cp -L "$resolved" "$appdir/usr/lib/$companion"
        echo "Bundled $companion for the bundled ${pair%%:*}"
    done
}

# Record which distribution package every bundled library came from and ship
# that package's copyright file. Libraries from the Qt SDK and the build tree
# have no owning package and are skipped. Without dpkg (a developer build on
# another distribution) only the inventory header is written.
ketupaview_copy_distro_copyrights() {
    local appdir="$1" license_dir="$2"
    local inventory="$appdir/usr/share/doc/ketupaview/BUNDLED-DISTRIBUTION-PACKAGES.txt"
    local library name package version copyright
    local -A seen_packages=()
    {
        echo 'Shared libraries taken from the build distribution packages'
        if [[ -r /etc/os-release ]]; then
            ( . /etc/os-release && echo "Build distribution: ${PRETTY_NAME:-unknown}" )
        fi
    } > "$inventory"
    if ! command -v dpkg-query >/dev/null 2>&1; then
        echo 'dpkg is unavailable: bundled libraries were not mapped to packages.' | tee -a "$inventory"
        return 0
    fi
    while IFS= read -r -d '' library; do
        name=$(basename "$library")
        package=$(dpkg-query -S "*/$name" 2>/dev/null | head -n 1 | cut -d: -f1) || true
        [[ -n "$package" ]] || continue
        version=$(dpkg-query -W -f '${Version}' "$package" 2>/dev/null) || version=unknown
        printf '%s\t%s\t%s\n' "$name" "$package" "$version" >> "$inventory"
        [[ -z "${seen_packages[$package]+set}" ]] || continue
        seen_packages["$package"]=1
        copyright="/usr/share/doc/$package/copyright"
        [[ -r "$copyright" ]] || {
            echo "Missing copyright file of bundled package $package: $copyright" >&2
            return 1
        }
        cp -L "$copyright" "$license_dir/$package.copyright"
    done < <(find "$appdir/usr/lib" -type f -name '*.so*' -print0 | sort -z)
    echo "Recorded ${#seen_packages[@]} bundled distribution packages in $(basename "$inventory")."
}
