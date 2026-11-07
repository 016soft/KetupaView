# Locates libmpv for the embedded video player and defines the imported
# target `ketupaview_mpv`. Sets KETUPAVIEW_MPV_FOUND in the caller's scope.
#
# KetupaView does not link libmpv: it opens the library at run time, the first
# time a video is played (src/video/mpv_library.cpp). The target therefore only
# carries the headers and KETUPAVIEW_MPV_LIBRARY_NAME, the file to open.
#
# Linux/macOS: pkg-config module "mpv" (headers); the shared library is opened
# by its major-version name (libmpv.so.2 / libmpv.2.dylib).
# Windows: a libmpv development package (for example the "mpv-dev-x86_64"
# builds from shinchiro/mpv-winbuild-cmake) in KETUPAVIEW_MPV_ROOT, laid out
# as include/mpv/*.h and libmpv-2.dll. The DLL is copied next to the
# executables and only ever loaded from there.

set(KETUPAVIEW_MPV_ROOT "$ENV{KETUPAVIEW_MPV_ROOT}" CACHE PATH
    "Windows: folder of a libmpv development package (include/mpv, libmpv-2.dll)")

function(ketupaview_find_mpv required)
    set(KETUPAVIEW_MPV_FOUND FALSE PARENT_SCOPE)
    if(WIN32)
        set(root "${KETUPAVIEW_MPV_ROOT}")
        if(NOT root OR NOT EXISTS "${root}/include/mpv/client.h" OR
           NOT EXISTS "${root}/libmpv-2.dll")
            if(required)
                message(FATAL_ERROR
                    "KETUPAVIEW_MPV_ROOT must name a libmpv package with include/mpv and libmpv-2.dll")
            endif()
            return()
        endif()
        add_library(ketupaview_mpv INTERFACE IMPORTED GLOBAL)
        target_include_directories(ketupaview_mpv INTERFACE "${root}/include")
        target_compile_definitions(ketupaview_mpv INTERFACE
            KETUPAVIEW_MPV_LIBRARY_NAME="libmpv-2.dll")
        set(KETUPAVIEW_MPV_DLL "${root}/libmpv-2.dll" PARENT_SCOPE)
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
        add_library(ketupaview_mpv INTERFACE IMPORTED GLOBAL)
        target_include_directories(ketupaview_mpv INTERFACE ${KV_MPV_INCLUDE_DIRS})
        target_compile_definitions(ketupaview_mpv INTERFACE
            KETUPAVIEW_MPV_LIBRARY_NAME="${library_name}")
    endif()
    set(KETUPAVIEW_MPV_FOUND TRUE PARENT_SCOPE)
endfunction()
