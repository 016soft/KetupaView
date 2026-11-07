#!/usr/bin/env bash
set -euo pipefail

usage() {
    cat >&2 <<USAGE
Usage: $0 [video options] <release-build-dir> <output-dir> [appimage-tools-dir]

Video options (see packaging/README.md, "Video playback in release packages"):
  --require-video                  refuse a build that was not configured with
                                   KETUPAVIEW_REQUIRE_MPV=ON (such a build is
                                   always packaged with video)
  --allow-unpinned-video-runtime   local test packages only: accept a libmpv
                                   that packaging/video-runtime.lock does not pin
  --allow-optional-host-libraries  local test packages only: accept a libmpv
                                   that requires libvulkan, VA-API, JACK, ...
  --video-notices <dir>            license notices of the libmpv/FFmpeg input
  --video-self-check-file <file>   video for the packaged self-check
                                   (default: tests/fixtures/video_clip.mp4)
  --skip-video-self-check          do not run the packaged self-check
USAGE
    exit 2
}
require_video=0
allow_unpinned_video=0
allow_optional_host_libraries=0
video_notices=''
video_check_file=''
skip_video_check=0
positional=()
while (( $# > 0 )); do
    case "$1" in
        --require-video) require_video=1 ;;
        --allow-unpinned-video-runtime) allow_unpinned_video=1 ;;
        --allow-optional-host-libraries) allow_optional_host_libraries=1 ;;
        --video-notices) (( $# > 1 )) || usage; video_notices=$2; shift ;;
        --video-self-check-file) (( $# > 1 )) || usage; video_check_file=$2; shift ;;
        --skip-video-self-check) skip_video_check=1 ;;
        --) shift; positional+=("$@"); break ;;
        -*) usage ;;
        *) positional+=("$1") ;;
    esac
    shift
done
set -- ${positional[@]+"${positional[@]}"}
if [[ $# -lt 2 || $# -gt 3 ]]; then
    usage
fi

build_dir=$(realpath "$1")
output_dir=$(realpath -m "$2")
source_dir=$(cd "$(dirname "$0")/../.." && pwd)
source "${source_dir}/packaging/linux/appimage-tools.sh"
source "${source_dir}/packaging/linux/qt-wayland.sh"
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

# Hashes are shared with the read-only preflight in appimage-tools.sha256.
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
# Video playback: image-only or video-required, decided by the build's
# CMake metadata, never by what this machine has installed.
video_info_file="${build_dir}/ketupaview-video-build.txt"
[[ -r "$video_info_file" ]] || {
    echo "Video build metadata not found; reconfigure the build tree: $video_info_file" >&2
    exit 1
}
video_info() { sed -n "s/^$1=//p" "$video_info_file" | tail -n 1; }
[[ "$(video_info format)" == 1 ]] || { echo "Unsupported $video_info_file" >&2; exit 1; }
video_mode=image-only
if [[ "$(video_info video_compiled)" == 1 ]]; then
    if [[ "$(video_info video_required)" != 1 && $require_video != 1 ]]; then
        echo 'This build compiled libmpv in because it was found, but KETUPAVIEW_REQUIRE_MPV is OFF,' >&2
        echo 'so the package contents would depend on the build machine. Reconfigure with' >&2
        echo '-DKETUPAVIEW_REQUIRE_MPV=ON (video package) or -DKETUPAVIEW_ENABLE_MPV=OFF' >&2
        echo '(image-only package), or pass --require-video.' >&2
        exit 1
    fi
    video_mode=required
elif [[ "$(video_info video_required)" == 1 || $require_video == 1 ]]; then
    echo 'Video playback is required, but this build was compiled without libmpv.' >&2
    exit 1
fi
mpv_runtime=''
mpv_runtime_sha256=''
video_lock_line=''
video_pinned=0
if [[ "$video_mode" == required ]]; then
    [[ "$(video_info mpv_library_name)" == libmpv.so.2 ]] || {
        echo "The build loads '$(video_info mpv_library_name)', expected libmpv.so.2" >&2
        exit 1
    }
    mpv_runtime=$(video_info mpv_runtime_path)
    [[ -n "$mpv_runtime" && -r "$mpv_runtime" ]] || {
        echo "The libmpv runtime CMake selected is missing: '${mpv_runtime}'" >&2
        exit 1
    }
    mpv_runtime_sha256=$(sha256sum "$mpv_runtime" | cut -d ' ' -f 1)
    [[ "$mpv_runtime_sha256" == "$(video_info mpv_runtime_sha256)" ]] || {
        echo "$mpv_runtime changed since configure (SHA-256 $mpv_runtime_sha256); reconfigure" >&2
        exit 1
    }
    video_lock="${source_dir}/packaging/video-runtime.lock"
    video_lock_value() { sed -n "s/^linux-x86_64\.$1=//p" "$video_lock" | tail -n 1; }
    case "$(video_lock_value status)" in
        pinned)
            [[ "$(video_lock_value library_sha256)" == "$mpv_runtime_sha256" ]] || {
                echo "libmpv (SHA-256 $mpv_runtime_sha256) does not match the pinned input in $video_lock" >&2
                exit 1
            }
            video_lock_line="libmpv input: $(video_lock_value build_identity) (mpv $(video_lock_value mpv_version), FFmpeg $(video_lock_value ffmpeg_version)); build recipe $(video_lock_value build_recipe); license $(video_lock_value license); corresponding source $(video_lock_value corresponding_source)"
            (( allow_optional_host_libraries == 0 )) || {
                echo '--allow-optional-host-libraries is only for unpinned local test packages; a pinned release input must not require them.' >&2
                exit 1
            }
            video_pinned=1
            ;;
        unresolved)
            (( allow_unpinned_video == 1 )) || {
                echo "The Linux video runtime is not pinned in $video_lock yet; pass" >&2
                echo '--allow-unpinned-video-runtime only for a local test package.' >&2
                exit 1
            }
            video_lock_line='libmpv input: UNPINNED local test input; packaging/video-runtime.lock is unresolved, so this package is not a release candidate'
            ;;
        *) echo "Invalid linux-x86_64.status in $video_lock" >&2; exit 1 ;;
    esac
    source "${source_dir}/packaging/linux/video-package-policy.sh"
    ketupaview_check_video_package_policy "$video_pinned" "$skip_video_check" "$video_notices" || exit 1
    video_check_file=${video_check_file:-"${source_dir}/tests/fixtures/video_clip.mp4"}
fi
echo "Video playback in this package: ${video_mode}"

plugin_dir="$(dirname "$app_executable")/imageformats"
[[ -r /usr/lib/x86_64-linux-gnu/libarchive.so.13 ]] || { echo "libarchive runtime not found" >&2; exit 1; }
[[ -d "$plugin_dir" ]] || { echo "KImageFormats plugins were not staged beside the Release executable: $plugin_dir" >&2; exit 1; }
[[ -d "${build_dir}/kimageformats-prefix/lib" ]] || { echo "KArchive runtime was not built" >&2; exit 1; }
dependency_prefix=$(sed -n 's/^KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX:PATH=//p' \
    "${build_dir}/CMakeCache.txt" | tail -n 1)
[[ -d "${dependency_prefix}/lib" ]] || {
    echo "LibRaw/OpenJPEG runtime prefix is missing: ${dependency_prefix}" >&2
    exit 1
}
qt_core_dir=$(sed -n 's/^Qt6Core_DIR:PATH=//p' "${build_dir}/CMakeCache.txt" | tail -n 1)
[[ -n "$qt_core_dir" ]] || { echo 'Qt6Core_DIR is missing from CMakeCache.txt' >&2; exit 1; }
qt_root=$(realpath "${qt_core_dir}/../../..")
qmake="${qt_root}/bin/qmake"
[[ -x "$qmake" ]] || { echo "Qt 6.12 qmake not found: $qmake" >&2; exit 1; }
portal_theme_plugin="${qt_root}/plugins/platformthemes/libqxdgdesktopportal.so"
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
         "${appdir}/usr/share/doc/ketupaview/licenses"
cp "$app_executable" "${appdir}/usr/bin/ketupaview"
cp "${build_dir}/ketupaview-version.json" "${appdir}/usr/share/ketupaview/"
cp "${source_dir}/packaging/linux/ketupaview.desktop" "${appdir}/usr/share/applications/"
cp -R "${source_dir}/packaging/linux/hicolor/." "${appdir}/usr/share/icons/hicolor/"
cp "${source_dir}/README.md" "${appdir}/usr/share/doc/ketupaview/"
cp "${source_dir}/LICENSE" "${appdir}/usr/share/doc/ketupaview/"
cp "${source_dir}/NOTICE" "${appdir}/usr/share/doc/ketupaview/"
cp "${source_dir}/THIRD_PARTY.md" "${appdir}/usr/share/doc/ketupaview/"
cp "${source_dir}/packaging/linux/README.txt" "${appdir}/usr/share/doc/ketupaview/"
cp -R "${build_dir}/kimageformats-licenses/." \
    "${appdir}/usr/share/doc/ketupaview/licenses/"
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

for license_file in AppImage-runtime-LICENSE.txt musl-COPYRIGHT.txt squashfuse-LICENSE.txt; do
    cp "${source_dir}/packaging/licenses/${license_file}" \
       "${appdir}/usr/share/doc/ketupaview/licenses/${license_file}"
done
if [[ ! -r /usr/share/common-licenses/LGPL-2.1 ]]; then
    echo 'Missing system LGPL-2.1 text needed for the embedded libfuse runtime notice' >&2
    exit 1
fi
cp /usr/share/common-licenses/LGPL-2.1 \
   "${appdir}/usr/share/doc/ketupaview/licenses/libfuse-LGPL-2.1.txt"

export APPIMAGE_EXTRACT_AND_RUN=1
export QMAKE="$qmake"
export LINUXDEPLOY_PLUGIN_QT="${tools_dir}/linuxdeploy-plugin-qt-x86_64.AppImage"
plugin_library_path="${build_dir}/kimageformats-prefix/lib:${dependency_prefix}/lib"

runtime_libraries=()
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

deploy_args=(
    --appdir "$appdir"
    --executable "${appdir}/usr/bin/ketupaview"
    --desktop-file "${appdir}/usr/share/applications/ketupaview.desktop"
    --icon-file "${appdir}/usr/share/icons/hicolor/512x512/apps/ketupaview.png"
    --library /usr/lib/x86_64-linux-gnu/libarchive.so.13
    --library /usr/lib/x86_64-linux-gnu/libfontconfig.so.1
    --library /usr/lib/x86_64-linux-gnu/libfreetype.so.6
    --library /usr/lib/x86_64-linux-gnu/libharfbuzz.so.0
    --library /usr/lib/x86_64-linux-gnu/libz.so.1
    --library /usr/lib/x86_64-linux-gnu/libexpat.so.1
    --library /usr/lib/x86_64-linux-gnu/libbrotlidec.so.1
    --library /usr/lib/x86_64-linux-gnu/libgraphite2.so.3
    --library /usr/lib/x86_64-linux-gnu/libgpg-error.so.0
    --library "$qt_dbus_library"
    --library "$KETUPAVIEW_WAYLAND_CLIENT_LIBRARY"
)
for library in "${runtime_libraries[@]}"; do
    deploy_args+=(--library "$library")
done
if [[ "$video_mode" == required ]]; then
    # libmpv is opened at run time, so linuxdeploy cannot find it from the
    # executable; name it, and keep the graphics driver stack out (linuxdeploy
    # does not exclude libvulkan, libva or libvdpau by default).
    deploy_args+=(--library "$mpv_runtime")
    while read -r class pattern _; do
        [[ "$class" == host-only || "$class" == not-needed ]] &&
            deploy_args+=(--exclude-library "$pattern")
    done < "${source_dir}/packaging/linux/external-libraries.txt"
fi
deploy_args+=(--plugin qt)
"${tools_dir}/linuxdeploy-x86_64.AppImage" "${deploy_args[@]}"
ketupaview_stage_wayland_integrations "$appdir"
ketupaview_verify_wayland_appdir "$appdir"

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
if [[ "$video_mode" == required ]]; then
    if [[ -n "$video_notices" ]]; then
        mkdir -p "${appdir}/usr/share/doc/ketupaview/licenses/mpv"
        cp -R "${video_notices}/." "${appdir}/usr/share/doc/ketupaview/licenses/mpv/"
        notice_line='mpv/FFmpeg notices: copied from the supplied input to licenses/mpv (completeness not verified automatically)'
    else
        notice_line='mpv/FFmpeg notices: NOT STAGED (no --video-notices); release blocker'
    fi
    verify_options=(--inventory "${appdir}/usr/share/doc/ketupaview/VIDEO-LIBRARIES.txt")
    optional_line='Optional host libraries (Vulkan loader, VA-API, VDPAU, CUDA, JACK, PipeWire): not required by the libmpv closure'
    if (( allow_optional_host_libraries == 1 )); then
        verify_options+=(--allow-optional-host-libraries)
        optional_line='Optional host libraries: the libmpv closure may require them (--allow-optional-host-libraries; local test only)'
    fi
    if (( skip_video_check == 1 )); then
        bash "${source_dir}/packaging/linux/verify-video-appdir.sh" "$appdir" "${verify_options[@]}"
        check_line='Packaged video self-check: NOT RUN (--skip-video-self-check)'
    else
        # Pinned release inputs must also be decoder-only builds.
        check_flags='--require-bundled-mpv'
        if (( video_pinned == 1 )); then
            verify_options+=(--require-decoder-only)
            check_flags+=' --require-decoder-only'
        fi
        bash "${source_dir}/packaging/linux/verify-video-appdir.sh" "$appdir" "${verify_options[@]}" \
            --self-check "$video_check_file"
        check_line="Packaged video self-check: passed (ketupaview --video-library-check $(basename "$video_check_file") ${check_flags})"
    fi
    printf '%s\n' \
        'Video playback: included; libmpv.so.2 is opened at run time from usr/lib' \
        "libmpv runtime: libmpv.so.2 from $(basename "$mpv_runtime"), SHA-256 ${mpv_runtime_sha256}, client API headers $(video_info mpv_client_api_headers)" \
        "$video_lock_line" "$optional_line" "$notice_line" "$check_line" \
        'Dependency closure with digests: VIDEO-LIBRARIES.txt' > "$video_doc"
else
    if compgen -G "${appdir}/usr/lib/libmpv.so*" >/dev/null; then
        echo 'An image-only AppDir must not contain libmpv' >&2
        exit 1
    fi
    echo 'Video playback: not included (built without libmpv; KETUPAVIEW_ENABLE_MPV=OFF or not found)' > "$video_doc"
fi

ARCH=x86_64 APPIMAGE_EXTRACT_AND_RUN=1 \
    "${tools_dir}/appimagetool-x86_64.AppImage" \
    --runtime-file "${tools_dir}/runtime-x86_64" "$appdir" "$output_appimage"
chmod +x "$output_appimage"
echo "Created $output_appimage"
