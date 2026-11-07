# Locates libmpv for the embedded video player and defines the imported
# target `ketupaview_mpv`. Sets KETUPAVIEW_MPV_FOUND in the caller's scope.
#
# KetupaView does not link libmpv: it opens the library at run time, the first
# time a video is played (src/video/mpv_library.cpp). The target therefore only
# carries the headers and KETUPAVIEW_MPV_LIBRARY_NAME, the file to open.
#
# Linux/macOS: pkg-config module "mpv" (headers); the shared library is opened
# by its major-version name (libmpv.so.2 / libmpv.2.dylib) and is expected in
# the pkg-config libdir.
# Windows: a libmpv development package (for example the "mpv-dev-x86_64"
# builds from shinchiro/mpv-winbuild-cmake) in KETUPAVIEW_MPV_ROOT, laid out
# as include/mpv/*.h and libmpv-2.dll. The DLL is copied next to the
# executables and only ever loaded from there.
#
# With `required`, a missing header *or* a missing runtime library is a
# configure error, so a video-required release can never silently become an
# image-only build.

set(KETUPAVIEW_MPV_ROOT "$ENV{KETUPAVIEW_MPV_ROOT}" CACHE PATH
    "Windows: folder of a libmpv development package (include/mpv, libmpv-2.dll)")

# Sets, in the caller's scope: KETUPAVIEW_MPV_FOUND, KETUPAVIEW_MPV_LIBRARY_NAME,
# KETUPAVIEW_MPV_RUNTIME (absolute path of the runtime library the build
# selected, empty when unknown), KETUPAVIEW_MPV_INCLUDE_DIR and, on Windows,
# KETUPAVIEW_MPV_DLL (the file copied beside the executables).
function(ketupaview_find_mpv required)
    set(KETUPAVIEW_MPV_FOUND FALSE PARENT_SCOPE)
    set(KETUPAVIEW_MPV_RUNTIME "" PARENT_SCOPE)
    set(KETUPAVIEW_MPV_LIBRARY_NAME "" PARENT_SCOPE)
    set(KETUPAVIEW_MPV_INCLUDE_DIR "" PARENT_SCOPE)
    if(WIN32)
        set(root "${KETUPAVIEW_MPV_ROOT}")
        set(library_name "libmpv-2.dll")
        if(NOT root OR NOT EXISTS "${root}/include/mpv/client.h" OR
           NOT EXISTS "${root}/${library_name}")
            if(required)
                message(FATAL_ERROR
                    "KETUPAVIEW_REQUIRE_MPV is ON, but KETUPAVIEW_MPV_ROOT ('${root}') is not a "
                    "libmpv package with include/mpv/client.h and ${library_name}")
            endif()
            return()
        endif()
        set(include_dir "${root}/include")
        set(runtime "${root}/${library_name}")
        set(KETUPAVIEW_MPV_DLL "${runtime}" PARENT_SCOPE)
    else()
        find_package(PkgConfig REQUIRED)
        if(required)
            pkg_check_modules(KV_MPV REQUIRED mpv)
        else()
            pkg_check_modules(KV_MPV QUIET mpv)
        endif()
        if(NOT KV_MPV_FOUND)
            return()
        endif()
        if(APPLE)
            set(library_name "libmpv.2.dylib")
        else()
            set(library_name "libmpv.so.2")
        endif()
        set(include_dir "${KV_MPV_INCLUDEDIR}")
        if(NOT include_dir)
            list(GET KV_MPV_INCLUDE_DIRS 0 include_dir)
        endif()
        set(runtime "")
        if(KV_MPV_LIBDIR AND EXISTS "${KV_MPV_LIBDIR}/${library_name}")
            set(runtime "${KV_MPV_LIBDIR}/${library_name}")
        elseif(required)
            message(FATAL_ERROR
                "KETUPAVIEW_REQUIRE_MPV is ON, but the mpv pkg-config libdir "
                "('${KV_MPV_LIBDIR}') has no ${library_name}")
        endif()
    endif()
    if(NOT EXISTS "${include_dir}/mpv/client.h")
        if(required)
            message(FATAL_ERROR "KETUPAVIEW_REQUIRE_MPV is ON, but mpv/client.h was not found")
        endif()
        return()
    endif()
    add_library(ketupaview_mpv INTERFACE IMPORTED GLOBAL)
    target_include_directories(ketupaview_mpv INTERFACE "${include_dir}")
    target_compile_definitions(ketupaview_mpv INTERFACE
        KETUPAVIEW_MPV_LIBRARY_NAME="${library_name}")
    set(KETUPAVIEW_MPV_LIBRARY_NAME "${library_name}" PARENT_SCOPE)
    set(KETUPAVIEW_MPV_RUNTIME "${runtime}" PARENT_SCOPE)
    set(KETUPAVIEW_MPV_INCLUDE_DIR "${include_dir}" PARENT_SCOPE)
    set(KETUPAVIEW_MPV_FOUND TRUE PARENT_SCOPE)
endfunction()

# The configure-time video decision shared by the application and the CMake
# feature tests (tests/cmake/mpv_feature): disabled, optional (used when
# found) or required (missing headers or runtime are errors).
macro(ketupaview_resolve_mpv_feature enabled required)
    set(KETUPAVIEW_MPV_FOUND FALSE)
    if(${enabled})
        ketupaview_find_mpv("${${required}}")
        if(NOT KETUPAVIEW_MPV_FOUND)
            message(STATUS "Video playback is disabled: libmpv was not found.")
        endif()
    elseif(${required})
        message(FATAL_ERROR "KETUPAVIEW_REQUIRE_MPV requires KETUPAVIEW_ENABLE_MPV=ON")
    endif()
endmacro()

# Writes the video feature contract of this build tree, read by the release
# packagers (packaging/windows/package-release.ps1,
# packaging/linux/build-appimage.sh). It is plain key=value text so that
# PowerShell and POSIX shell can both read it without a JSON parser. The
# content only depends on the configuration and the selected input files, so
# reconfiguring without changes rewrites it byte for byte.
function(ketupaview_write_video_build_info output enabled required found)
    set(compiled 0)
    set(library_name "")
    set(runtime "")
    set(runtime_sha256 "")
    set(api "")
    if(found)
        set(compiled 1)
        set(library_name "${KETUPAVIEW_MPV_LIBRARY_NAME}")
        set(runtime "${KETUPAVIEW_MPV_RUNTIME}")
        if(runtime AND EXISTS "${runtime}")
            file(REAL_PATH "${runtime}" runtime)
            file(SHA256 "${runtime}" runtime_sha256)
        endif()
        file(STRINGS "${KETUPAVIEW_MPV_INCLUDE_DIR}/mpv/client.h" api_line
            REGEX "^#define MPV_CLIENT_API_VERSION MPV_MAKE_VERSION\\([0-9]+, *[0-9]+\\)")
        if(api_line MATCHES "MPV_MAKE_VERSION\\(([0-9]+), *([0-9]+)\\)")
            set(api "${CMAKE_MATCH_1}.${CMAKE_MATCH_2}")
        endif()
    endif()
    foreach(flag enabled required)
        if(${flag})
            set(${flag} 1)
        else()
            set(${flag} 0)
        endif()
    endforeach()
    set(content
        "# Generated by CMake (cmake/KetupaViewMpv.cmake), do not edit.\n"
        "format=1\n"
        "video_enabled=${enabled}\n"
        "video_required=${required}\n"
        "video_compiled=${compiled}\n"
        "mpv_library_name=${library_name}\n"
        "mpv_runtime_path=${runtime}\n"
        "mpv_runtime_sha256=${runtime_sha256}\n"
        "mpv_client_api_headers=${api}\n")
    string(CONCAT content ${content})
    file(CONFIGURE OUTPUT "${output}" CONTENT "${content}" @ONLY NEWLINE_STYLE LF)
endfunction()
