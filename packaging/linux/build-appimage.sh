#!/usr/bin/env bash
set -euo pipefail

usage() {
    echo "Usage: $0 [--require-video] [--update-package ID] <release-build-dir> <output-dir> [appimage-tools-dir]" >&2
    echo "--require-video refuses a build configured with KETUPAVIEW_ENABLE_VIDEO=OFF." >&2
    echo "--update-package names the release file the AppImage updates itself from:" >&2
    echo "  linux-appimage (default), linux-appimage-legacy, or none (no self-update)." >&2
    exit 2
}
require_video=0
update_package=linux-appimage
positional=()
while (( $# > 0 )); do
    case "$1" in
        --require-video) require_video=1 ;;
        --update-package)
            (( $# > 1 )) || usage
            update_package=$2
            shift
            ;;
        --) shift; positional+=("$@"); break ;;
        -*) usage ;;
        *) positional+=("$1") ;;
    esac
    shift
done
set -- "${positional[@]}"
[[ $# -ge 2 && $# -le 3 ]] || usage
case "$update_package" in
    linux-appimage|linux-appimage-legacy|none) ;;
    *) echo "Unknown --update-package: $update_package" >&2; usage ;;
esac
build_dir=$(realpath "$1")
output_dir=$(realpath -m "$2")
source_dir=$(cd "$(dirname "$0")/../.." && pwd)
source "${source_dir}/packaging/linux/appimage-tools.sh"
source "${source_dir}/packaging/linux/qt-wayland.sh"
source "${source_dir}/packaging/linux/system-libraries.sh"
requested_tools_dir=${3:-${APPIMAGE_TOOLS_DIR:-}}
if ! tools_dir=$(ketupaview_find_appimage_tools "$requested_tools_dir"); then
    exit 1
fi
appdir="${output_dir}/KetupaView.AppDir"
output_appimage="${output_dir}/KetupaView-x86_64.AppImage"

[[ -r "${build_dir}/CMakeCache.txt" ]] || {
    echo "CMake cache not found in requested build tree: ${build_dir}" >&2
    exit 1
}
[[ -s "${build_dir}/ketupaview-version.json" ]] || {
    echo "Version metadata not found; reconfigure and build KetupaView first: ${build_dir}" >&2
    exit 1
}

build_type=$(sed -n 's/^CMAKE_BUILD_TYPE:STRING=//p' "${build_dir}/CMakeCache.txt" | tail -n 1)
configurations=$(sed -n 's/^CMAKE_CONFIGURATION_TYPES:STRING=//p' "${build_dir}/CMakeCache.txt" | tail -n 1)
if [[ -n "$build_type" && "$build_type" != Release ]]; then
    echo "AppImage packaging requires a Release build, found CMAKE_BUILD_TYPE=$build_type" >&2
    exit 1
fi
if [[ -x "${build_dir}/ketupaview" ]]; then
    app_executable="${build_dir}/ketupaview"
elif [[ ";${configurations};" == *';Release;'* && -x "${build_dir}/Release/ketupaview" ]]; then
    app_executable="${build_dir}/Release/ketupaview"
else
    echo "Missing Release executable in the requested build tree: ${build_dir}" >&2
    exit 1
fi
# Video playback is Qt Multimedia: its FFmpeg media plugin and the FFmpeg
# libraries it links are bundled like any other Qt plugin dependency.
video_enabled=$(sed -n 's/^KETUPAVIEW_ENABLE_VIDEO:BOOL=//p' "${build_dir}/CMakeCache.txt" | tail -n 1)
video_mode=image-only
case "${video_enabled^^}" in
    ON|TRUE|YES|1) video_mode=bundled ;;
esac
if [[ "$video_mode" == image-only && $require_video == 1 ]]; then
    echo "--require-video: the build was configured with KETUPAVIEW_ENABLE_VIDEO=OFF" >&2; exit 1
fi
echo "Video playback in this package: ${video_mode}"

# PREFIX builds take the codec libraries from a controlled vcpkg prefix. SYSTEM
# builds use the build distribution's packages; linuxdeploy then follows the
# real link dependencies instead of the fixed Ubuntu paths below.
dependency_provider=$(sed -n 's/^KETUPAVIEW_DEPENDENCY_PROVIDER:STRING=//p' \
    "${build_dir}/CMakeCache.txt" | tail -n 1)
dependency_provider=${dependency_provider:-PREFIX}
[[ "$dependency_provider" == PREFIX || "$dependency_provider" == SYSTEM ]] || {
    echo "Unsupported KETUPAVIEW_DEPENDENCY_PROVIDER in the build tree: $dependency_provider" >&2
    exit 1
}
echo "Library provider of this package: ${dependency_provider}"

plugin_dir="$(dirname "$app_executable")/imageformats"
if [[ "$dependency_provider" == PREFIX ]]; then
    [[ -r /usr/lib/x86_64-linux-gnu/libarchive.so.13 ]] || { echo "libarchive runtime not found" >&2; exit 1; }
fi
[[ -d "$plugin_dir" ]] || { echo "KImageFormats plugins were not staged beside the Release executable: $plugin_dir" >&2; exit 1; }
[[ -d "${build_dir}/kimageformats-prefix/lib" ]] || { echo "KArchive runtime was not built" >&2; exit 1; }
dependency_prefix=
if [[ "$dependency_provider" == PREFIX ]]; then
    dependency_prefix=$(sed -n 's/^KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX:PATH=//p' \
        "${build_dir}/CMakeCache.txt" | tail -n 1)
    [[ -d "${dependency_prefix}/lib" ]] || {
        echo "LibRaw/OpenJPEG runtime prefix is missing: ${dependency_prefix}" >&2
        exit 1
    }
fi
qt_core_dir=$(sed -n 's/^Qt6Core_DIR:PATH=//p' "${build_dir}/CMakeCache.txt" | tail -n 1)
[[ -n "$qt_core_dir" ]] || { echo 'Qt6Core_DIR is missing from CMakeCache.txt' >&2; exit 1; }
qt_root=$(realpath "${qt_core_dir}/../../..")
qmake="${qt_root}/bin/qmake"
[[ -x "$qmake" ]] || { echo "Qt 6.12 qmake not found: $qmake" >&2; exit 1; }
portal_theme_plugin="${qt_root}/plugins/platformthemes/libqxdgdesktopportal.so"
openssl_tls_plugin="${qt_root}/plugins/tls/libqopensslbackend.so"
qt_dbus_library="${qt_root}/lib/libQt6DBus.so.6"
[[ -r "$portal_theme_plugin" ]] || {
    echo "Qt XDG desktop portal platform-theme plugin not found: $portal_theme_plugin" >&2
    exit 1
}
[[ -r "$qt_dbus_library" ]] || {
    echo "Qt DBus runtime library not found: $qt_dbus_library" >&2
    exit 1
}
ketupaview_require_wayland_sdk "${qt_root}/plugins" "${qt_root}/lib"

for plugin in ani ff hdr iff jp2 pfm psd pxr ras sct tim tga xcf raw kra heif; do
    compgen -G "${plugin_dir}/*kimg_${plugin}*" >/dev/null || {
        echo "Required KImageFormats plugin is missing: kimg_${plugin}" >&2
        exit 1
    }
done

mkdir -p "$output_dir"
if [[ -e "$appdir" ]]; then
    echo "Refusing to overwrite existing AppDir: $appdir" >&2
    exit 1
fi
if [[ -e "$output_appimage" ]]; then
    echo "Refusing to overwrite existing AppImage: $output_appimage" >&2
    exit 1
fi
mkdir -p "${appdir}/usr/bin" \
         "${appdir}/usr/share/ketupaview" \
         "${appdir}/usr/share/applications" \
         "${appdir}/usr/share/icons/hicolor" \
         "${appdir}/usr/share/metainfo" \
         "${appdir}/usr/share/doc/ketupaview/licenses"
cp "$app_executable" "${appdir}/usr/bin/ketupaview"
cp "${build_dir}/ketupaview-version.json" "${appdir}/usr/share/ketupaview/"
# The marker that lets this AppImage replace itself with the release file of
# the same package (src/update/installed_package.h).
if [[ "$update_package" != none ]]; then
    printf '{"schema_version": 1, "package": "%s"}\n' "$update_package" \
        > "${appdir}/usr/share/ketupaview/self-update.json"
fi
# The desktop entry CMake generates from ketupaview.desktop.in and the shared
# file-type list (packaging/integration/file-types.json).
generated_desktop="${build_dir}/generated/ketupaview.desktop"
[[ -s "$generated_desktop" ]] || { echo "Generated desktop entry not found: $generated_desktop" >&2; exit 1; }
cp "$generated_desktop" "${appdir}/usr/share/applications/"
cp -R "${source_dir}/packaging/linux/hicolor/." "${appdir}/usr/share/icons/hicolor/"
# AppStream metadata under its component ID, like a native install. appimagetool
# only looks for ketupaview.appdata.xml (the desktop file's name); under that
# name it would validate the file online and fail the build on any unreachable
# URL, so the build does not depend on the network.
cp "${source_dir}/packaging/linux/com.ketupaview.KetupaView.metainfo.xml" \
    "${appdir}/usr/share/metainfo/"
cp "${source_dir}/README.md" "${appdir}/usr/share/doc/ketupaview/"
cp "${source_dir}/LICENSE" "${appdir}/usr/share/doc/ketupaview/"
cp "${source_dir}/NOTICE" "${appdir}/usr/share/doc/ketupaview/"
cp "${source_dir}/THIRD_PARTY.md" "${appdir}/usr/share/doc/ketupaview/"
cp "${source_dir}/packaging/linux/README.txt" "${appdir}/usr/share/doc/ketupaview/"
cp -R "${build_dir}/kimageformats-licenses/." \
    "${appdir}/usr/share/doc/ketupaview/licenses/"
# SYSTEM packages are mapped to their copyright files after linuxdeploy has
# decided which libraries are bundled (ketupaview_copy_distro_copyrights).
if [[ "$dependency_provider" == PREFIX ]]; then
    for copyright_file in \
        /usr/share/doc/libarchive13t64/copyright \
        /usr/share/doc/qt6-base-dev/copyright \
        /usr/share/doc/qt6-base-dev-tools/copyright \
        /usr/share/doc/qt6-qpa-plugins/copyright \
        /usr/share/doc/qt6-image-formats-plugins/copyright \
        /usr/share/doc/zlib1g/copyright \
        /usr/share/doc/libbz2-1.0/copyright \
        /usr/share/doc/liblzma5/copyright \
        /usr/share/doc/liblz4-1/copyright \
        /usr/share/doc/libzstd1/copyright \
        /usr/share/doc/libxml2/copyright \
        /usr/share/doc/libnettle8t64/copyright; do
        if [[ -r "$copyright_file" ]]; then
            cp "$copyright_file" "${appdir}/usr/share/doc/ketupaview/licenses/$(basename "$(dirname "$copyright_file")").copyright"
        fi
    done
    while IFS= read -r copyright_file; do
        package_name=$(basename "$(dirname "$copyright_file")")
        cp "$copyright_file" \
           "${appdir}/usr/share/doc/ketupaview/licenses/vcpkg-${package_name}.copyright"
    done < <(find "${dependency_prefix}/share" -maxdepth 2 -type f -name copyright -print)

    if [[ -n ${LIBZIP_COPYRIGHT_FILE:-} ]]; then
        libzip_copyright=$LIBZIP_COPYRIGHT_FILE
    else
        libzip_copyright="${dependency_prefix}/share/libzip/copyright"
        tools_dir_libzip_copyright="${tools_dir}/libzip-v1.11.4-LICENSE"
        if [[ ! -r "$libzip_copyright" && -r "$tools_dir_libzip_copyright" ]]; then
            libzip_copyright=$tools_dir_libzip_copyright
        fi
    fi
    cp "$libzip_copyright" \
       "${appdir}/usr/share/doc/ketupaview/licenses/libzip-copyright.txt"
fi

for license_file in AppImage-runtime-LICENSE.txt musl-COPYRIGHT.txt squashfuse-LICENSE.txt; do
    cp "${source_dir}/packaging/licenses/${license_file}" \
       "${appdir}/usr/share/doc/ketupaview/licenses/${license_file}"
done
# Debian and Ubuntu provide the text; other build distributions use the
# identical tracked copy.
libfuse_license=/usr/share/common-licenses/LGPL-2.1
if [[ ! -r "$libfuse_license" ]]; then
    libfuse_license="${source_dir}/packaging/licenses/libfuse-LGPL-2.1.txt"
fi
if [[ ! -r "$libfuse_license" ]]; then
    echo 'Missing LGPL-2.1 text needed for the embedded libfuse runtime notice' >&2
    exit 1
fi
cp "$libfuse_license" \
   "${appdir}/usr/share/doc/ketupaview/licenses/libfuse-LGPL-2.1.txt"

export APPIMAGE_EXTRACT_AND_RUN=1
export QMAKE="$qmake"
export LINUXDEPLOY_PLUGIN_QT="${tools_dir}/linuxdeploy-plugin-qt-x86_64.AppImage"
runtime_libraries=()
if [[ "$dependency_provider" == PREFIX ]]; then
    plugin_library_path="${build_dir}/kimageformats-prefix/lib:${dependency_prefix}/lib"

    for plugin_file in "${plugin_dir}"/*kimg_*.so; do
        [[ -f "$plugin_file" ]] || continue
        while IFS= read -r line; do
            [[ "$line" == *"=>"* ]] || continue
            library=${line#*=> }
            [[ "$library" == /* ]] || continue
            library=${library%% (*}
            case "$library" in
                "${build_dir}/kimageformats-prefix/"*|"${build_dir}/lib/"*|"${dependency_prefix}/"*)
                    runtime_libraries+=("$(realpath "$library")")
                    ;;
            esac
        done < <(LD_LIBRARY_PATH="$plugin_library_path${LD_LIBRARY_PATH:+:${LD_LIBRARY_PATH}}" ldd "$plugin_file")
    done
    if ((${#runtime_libraries[@]} > 0)); then
        mapfile -t runtime_libraries < <(printf '%s\n' "${runtime_libraries[@]}" | sort -u)
    fi
fi

deploy_args=(
    --appdir "$appdir"
    --executable "${appdir}/usr/bin/ketupaview"
    --desktop-file "${appdir}/usr/share/applications/ketupaview.desktop"
    --icon-file "${appdir}/usr/share/icons/hicolor/512x512/apps/ketupaview.png"
    --library "$qt_dbus_library"
    --library "$KETUPAVIEW_WAYLAND_CLIENT_LIBRARY"
)
if [[ "$dependency_provider" == PREFIX ]]; then
    deploy_args+=(
        --library /usr/lib/x86_64-linux-gnu/libarchive.so.13
        --library /usr/lib/x86_64-linux-gnu/libfontconfig.so.1
        --library /usr/lib/x86_64-linux-gnu/libfreetype.so.6
        --library /usr/lib/x86_64-linux-gnu/libharfbuzz.so.0
        --library /usr/lib/x86_64-linux-gnu/libz.so.1
        --library /usr/lib/x86_64-linux-gnu/libexpat.so.1
        --library /usr/lib/x86_64-linux-gnu/libbrotlidec.so.1
        --library /usr/lib/x86_64-linux-gnu/libgraphite2.so.3
        --library /usr/lib/x86_64-linux-gnu/libgpg-error.so.0
    )
else
    # Stage the KDE image plugins first (linuxdeploy only follows files inside
    # the AppDir) and let it deploy what they link: LibRaw, OpenJPEG, libheif,
    # KArchive and Qt modules the application itself does not use. Its usual
    # rules apply, so host desktop libraries such as glibc, fontconfig and
    # zlib stay excluded.
    mkdir -p "${appdir}/usr/plugins/imageformats"
    cp -a "${plugin_dir}"/*kimg_*.so "${appdir}/usr/plugins/imageformats/"
    kimg_heif_plugin=$(find "$plugin_dir" -maxdepth 1 -type f -name '*kimg_heif*.so' -print -quit)
    heif_decoder_plugin=$(ketupaview_stage_libheif_decoder_plugin "$kimg_heif_plugin" "$appdir")
    deploy_args+=(--deploy-deps-only "${appdir}/usr/plugins/imageformats")
    if [[ -n "$heif_decoder_plugin" ]]; then
        deploy_args+=(--deploy-deps-only "$heif_decoder_plugin")
    fi
    # These plugins carry only their AppDir-relative search path.
    export LD_LIBRARY_PATH="${build_dir}/kimageformats-prefix/lib:${qt_root}/lib${LD_LIBRARY_PATH:+:${LD_LIBRARY_PATH}}"
fi
for library in "${runtime_libraries[@]}"; do
    deploy_args+=(--library "$library")
done
if [[ "$video_mode" == bundled ]]; then
    # Qt Multimedia is linked only by the video module, which KetupaView loads
    # on the first video (it needs the host's OpenGL libraries). linuxdeploy
    # puts the module in usr/lib, where the application looks for it, and
    # deploys Qt Multimedia and its plugins as the module's dependencies; the
    # packaged result is verified below.
    video_module="$(dirname "$app_executable")/ketupaview_video.so"
    [[ -r "$video_module" ]] || { echo "Missing video module: $video_module" >&2; exit 1; }
    deploy_args+=(--library "$video_module")
    ffmpeg_plugin="${qt_root}/plugins/multimedia/libffmpegmediaplugin.so"
    [[ -r "$ffmpeg_plugin" ]] || { echo "Missing Qt Multimedia FFmpeg plugin: $ffmpeg_plugin" >&2; exit 1; }
fi
deploy_args+=(--plugin qt)
"${tools_dir}/linuxdeploy-x86_64.AppImage" "${deploy_args[@]}"
ketupaview_stage_wayland_integrations "$appdir"
ketupaview_verify_wayland_appdir "$appdir"
if [[ "$dependency_provider" == SYSTEM ]]; then
    ketupaview_finish_libheif_decoder_plugin "$appdir"
    ketupaview_bundle_excluded_companions "$appdir"
    ketupaview_copy_distro_copyrights "$appdir" "${appdir}/usr/share/doc/ketupaview/licenses"
fi

# linuxdeploy can copy a shared library by its fully resolved filename while
# omitting the SONAME name required by ELF DT_NEEDED entries (notably KArchive).
# Restore missing links so bundled plugins never fall back to a build-tree copy.
while IFS= read -r -d '' library_file; do
    soname=$(readelf -d "$library_file" 2>/dev/null |
        sed -n 's/.*SONAME.*\[\(.*\)\].*/\1/p' | head -n 1)
    if [[ -n "$soname" && ! -e "${appdir}/usr/lib/${soname}" &&
          ! -L "${appdir}/usr/lib/${soname}" ]]; then
        ln -s "$(basename "$library_file")" "${appdir}/usr/lib/${soname}"
    fi
done < <(find "${appdir}/usr/lib" -maxdepth 1 -type f -name '*.so*' -print0)

# Prefer the desktop chooser through Qt's XDG portal theme. If no FileChooser
# portal is available, Qt's portal theme delegates to the base theme/dialog.
mkdir -p "${appdir}/usr/plugins/platformthemes"
cp "$portal_theme_plugin" "${appdir}/usr/plugins/platformthemes/"
# The updater's HTTPS needs Qt's OpenSSL TLS plugin; it loads the host's
# libssl.so.3 at run time. linuxdeploy does not always deploy it.
if ! compgen -G "${appdir}/usr/plugins/tls/libqopensslbackend.so" >/dev/null; then
    [[ -r "$openssl_tls_plugin" ]] || {
        echo "Qt OpenSSL TLS plugin not found: $openssl_tls_plugin" >&2
        exit 1
    }
    mkdir -p "${appdir}/usr/plugins/tls"
    cp "$openssl_tls_plugin" "${appdir}/usr/plugins/tls/"
fi
if [[ ! -e "${appdir}/AppRun" && ! -L "${appdir}/AppRun" ]]; then
    echo 'linuxdeploy did not create the AppRun launcher' >&2
    exit 1
fi
mv "${appdir}/AppRun" "${appdir}/AppRun.ketupaview"
tr -d '\r' < "${source_dir}/packaging/linux/AppRun-wrapper.sh" > "${appdir}/AppRun"
chmod 755 "${appdir}/AppRun"

# KIF supplies the only TGA plugin in the AppImage. Keep Qt's TIFF plugin but
# remove its duplicate TGA handler before adding the built KIF plugins.
find "${appdir}/usr/plugins/imageformats" -maxdepth 1 -type f \
    -name 'libqtga.so*' -delete
find "${appdir}/usr/plugins/imageformats" -maxdepth 1 -type f \
    -name 'libqwebp.so*' -delete
cp -a "${plugin_dir}/." "${appdir}/usr/plugins/imageformats/"
for plugin in kimg_ani kimg_jp2 kimg_kra kimg_raw kimg_tga kimg_heif; do
    compgen -G "${appdir}/usr/plugins/imageformats/*${plugin}*" >/dev/null || {
        echo "AppDir is missing required plugin ${plugin}" >&2
        exit 1
    }
done

# Qt SDK plugins can retain RPATHs pointing to the wrong AppDir location.
# Fix plugin-local search paths without overriding the host loader globally.
bash "$source_dir/packaging/linux/normalize-plugin-rpaths.sh" "$appdir"

# The default pinned vcpkg x64-linux triplet builds libheif and libde265
# statically. Their code is linked into the KDE HEIF Qt plugin, so no separate
# libheif.so / libde265.so is needed in that case. Other Linux dependency
# providers may use shared libraries. Require such dependencies, when used,
# to resolve from the AppDir rather than falling back to a host codec.
heif_plugin=$(find "${appdir}/usr/plugins/imageformats" -maxdepth 1 -type f \
    -name '*kimg_heif*.so' -print -quit)
[[ -s "$heif_plugin" ]] || {
    echo 'AppDir is missing required KDE HEIF image plugin' >&2
    exit 1
}
heif_linkage=$(LD_LIBRARY_PATH="${appdir}/usr/lib" ldd "$heif_plugin" 2>&1) || {
    echo "Could not inspect HEIF plugin runtime dependencies: $heif_linkage" >&2
    exit 1
}
while read -r library arrow resolved remaining; do
    case "$library" in
        libheif.so*|libde265.so*)
            [[ "$arrow" == "=>" && "$resolved" == "${appdir}/usr/lib/"* &&
               -s "$resolved" ]] || {
                echo "HEIC codec dependency is not bundled inside AppDir: $library $arrow $resolved" >&2
                exit 1
            }
            ;;
    esac
done <<< "$heif_linkage"

video_doc="${appdir}/usr/share/doc/ketupaview/VIDEO-RUNTIME.txt"
if [[ "$video_mode" == bundled ]]; then
    [[ -s "${appdir}/usr/lib/ketupaview_video.so" ]] || {
        echo "Video-enabled AppImage is missing the video module usr/lib/ketupaview_video.so" >&2; exit 1;
    }
    packaged_ffmpeg_plugin="${appdir}/usr/plugins/multimedia/libffmpegmediaplugin.so"
    [[ -s "$packaged_ffmpeg_plugin" ]] || {
        echo "Video-enabled AppImage is missing the Qt Multimedia FFmpeg plugin" >&2; exit 1;
    }
    # FFmpeg must come from the AppDir, never from a host installation.
    ffmpeg_linkage=$(LD_LIBRARY_PATH="${appdir}/usr/lib" ldd "$packaged_ffmpeg_plugin" 2>&1) || {
        echo "Could not inspect the FFmpeg plugin: $ffmpeg_linkage" >&2; exit 1;
    }
    while read -r library arrow resolved remaining; do
        case "$library" in
            libavcodec.so*|libavformat.so*|libavutil.so*|libswresample.so*|libswscale.so*)
                [[ "$arrow" == "=>" && "$resolved" == "${appdir}/usr/lib/"* && -s "$resolved" ]] || {
                    echo "FFmpeg library is not bundled inside AppDir: $library $arrow $resolved" >&2
                    exit 1
                }
                ;;
        esac
    done <<< "$ffmpeg_linkage"
    echo "Video playback: Qt Multimedia with its bundled FFmpeg backend" > "$video_doc"
else
    echo "Video playback: not included (built with KETUPAVIEW_ENABLE_VIDEO=OFF)" > "$video_doc"
fi

ARCH=x86_64 APPIMAGE_EXTRACT_AND_RUN=1 \
    "${tools_dir}/appimagetool-x86_64.AppImage" \
    --runtime-file "${tools_dir}/runtime-x86_64" "$appdir" "$output_appimage"
chmod +x "$output_appimage"
echo "Created $output_appimage"
