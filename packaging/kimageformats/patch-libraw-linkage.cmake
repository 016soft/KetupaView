if(NOT DEFINED KIF_SOURCE)
    message(FATAL_ERROR "KIF_SOURCE is required to apply the LibRaw link fix")
endif()

set(source_file "${KIF_SOURCE}/src/imageformats/CMakeLists.txt")
file(READ "${source_file}" contents)

set(original "target_link_libraries(kimg_raw PRIVATE LibRaw::LibRaw)")
set(codec_link "target_link_libraries(kimg_raw PRIVATE lcms2::lcms2 ZLIB::ZLIB)")
string(FIND "${contents}" "${original}" link_position)
string(FIND "${contents}" "KETUPAVIEW_LIBRAW_DEBUG_LIBRARY" config_fix_position)
string(FIND "${contents}" "find_package(lcms2 CONFIG REQUIRED)" lcms_position)

if(link_position EQUAL -1 AND config_fix_position EQUAL -1)
    message(FATAL_ERROR "Could not locate KImageFormats' LibRaw plugin link line")
endif()

# Keep the vcpkg Debug LibRaw import library paired with a Debug Qt/KIF plugin.
set(debug_fix "\n    if(WIN32 AND KETUPAVIEW_LIBRAW_DEBUG_LIBRARY AND\n       EXISTS \"\${KETUPAVIEW_LIBRAW_DEBUG_LIBRARY}\")\n        set_target_properties(LibRaw::LibRaw PROPERTIES\n            IMPORTED_CONFIGURATIONS \"DEBUG;RELEASE\"\n            IMPORTED_LOCATION_DEBUG \"\${KETUPAVIEW_LIBRAW_DEBUG_LIBRARY}\"\n            IMPORTED_LOCATION_RELEASE \"\${LibRaw_LIBRARIES}\"\n            MAP_IMPORTED_CONFIG_RELWITHDEBINFO RELEASE\n            MAP_IMPORTED_CONFIG_MINSIZEREL RELEASE)\n    endif()")

# Native Linux uses shared LibRaw and system lcms2; the static vcpkg
# linkage workaround requires lcms2's CMake config, absent on Arch.
if(config_fix_position EQUAL -1 AND NOT KETUPAVIEW_SYSTEM_LIBRARIES)
    if(lcms_position EQUAL -1)
        set(codec_fix
            "\n    find_package(lcms2 CONFIG REQUIRED)\n    find_package(ZLIB REQUIRED)\n    ${codec_link}")
        string(REPLACE "${original}" "${original}${codec_fix}${debug_fix}"
            contents "${contents}")
    else()
        string(FIND "${contents}" "${codec_link}" codec_position)
        if(codec_position EQUAL -1)
            message(FATAL_ERROR "KImageFormats LibRaw codec links changed; review the pinned-source patch")
        endif()
        string(REPLACE "${codec_link}" "${codec_link}${debug_fix}"
            contents "${contents}")
    endif()
endif()

# Repair source trees patched by an earlier invocation of this script version.
string(REPLACE "ZLIB::ZLIB)    if(WIN32" "ZLIB::ZLIB)\n    if(WIN32"
    contents "${contents}")

# Keep installed plugins relocatable when copied beside KetupaView or into an
# AppImage. Qt's plugin helper otherwise adds absolute Qt/KDE link directories.
set(plugin_anchor [=[target_link_libraries(${plugin} PRIVATE Qt6::Gui)]=])
string(FIND "${contents}" "KETUPAVIEW_KIF_INSTALL_RPATH" runtime_fix_position)
if(runtime_fix_position EQUAL -1)
    string(FIND "${contents}" "${plugin_anchor}" plugin_anchor_position)
    if(plugin_anchor_position EQUAL -1)
        message(FATAL_ERROR "Could not locate KImageFormats' common image plugin setup")
    endif()
    set(runtime_fix "\n    if(DEFINED KETUPAVIEW_KIF_INSTALL_RPATH)\n        set_target_properties(\${plugin} PROPERTIES\n            INSTALL_RPATH \"\${KETUPAVIEW_KIF_INSTALL_RPATH}\"\n            INSTALL_RPATH_USE_LINK_PATH FALSE)\n    endif()")
    string(REPLACE "${plugin_anchor}" "${plugin_anchor}${runtime_fix}"
        contents "${contents}")
endif()

# The pinned vcpkg x64-linux libheif is a static archive that calls
# dlopen/dlsym/dlclose. KImageFormats' PkgConfig::LibHeif target does not
# propagate -ldl, and the executable's link flags cannot fix a Qt plugin.
# Link the platform loader library AFTER libheif on the actual plugin target.
set(heif_plugin_anchor [=[target_link_libraries(kimg_heif PRIVATE PkgConfig::LibHeif)]=])
set(heif_dl_link [=[target_link_libraries(kimg_heif PRIVATE ${CMAKE_DL_LIBS})]=])
string(FIND "${contents}" "${heif_plugin_anchor}" heif_plugin_position)
if(heif_plugin_position EQUAL -1)
    message(FATAL_ERROR "Could not locate KImageFormats HEIF plugin link line")
endif()
string(FIND "${contents}" "${heif_dl_link}" heif_dl_position)
if(heif_dl_position EQUAL -1)
    set(heif_link_fix [=[
    # Static libheif needs libdl on the Ubuntu 18.04 / glibc 2.27 toolchain.
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_DL_LIBS)
        target_link_libraries(kimg_heif PRIVATE ${CMAKE_DL_LIBS})
    endif()
]=])
    string(REPLACE "${heif_plugin_anchor}" "${heif_plugin_anchor}\n${heif_link_fix}"
        contents "${contents}")
endif()

file(WRITE "${source_file}" "${contents}")
