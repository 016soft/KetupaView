# Selects system libraries for native Linux development without changing the
# pinned PREFIX dependency workflow used by Windows and AppImage CI.
set(KETUPAVIEW_DEPENDENCY_PROVIDER "PREFIX" CACHE STRING
    "Library provider: PREFIX (existing release/Windows builds) or SYSTEM (native Linux)")
set_property(CACHE KETUPAVIEW_DEPENDENCY_PROVIDER PROPERTY STRINGS PREFIX SYSTEM)
if(NOT KETUPAVIEW_DEPENDENCY_PROVIDER MATCHES "^(PREFIX|SYSTEM)$")
    message(FATAL_ERROR "KETUPAVIEW_DEPENDENCY_PROVIDER must be PREFIX or SYSTEM")
endif()
if(KETUPAVIEW_DEPENDENCY_PROVIDER STREQUAL "SYSTEM" AND
   NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    message(FATAL_ERROR "SYSTEM dependency discovery is supported only for native Linux builds")
endif()
# A build tree includes downloaded/patched KDE sources. Switching the provider
# in-place could reuse artifacts built against another set of libraries.
if(DEFINED KETUPAVIEW_CONFIGURED_DEPENDENCY_PROVIDER AND
   NOT KETUPAVIEW_CONFIGURED_DEPENDENCY_PROVIDER STREQUAL KETUPAVIEW_DEPENDENCY_PROVIDER)
    message(FATAL_ERROR
        "Dependency provider changed in this build directory. Use a separate -B directory "
        "for SYSTEM and PREFIX; never reuse cached KDE ExternalProject sources.")
endif()
set(KETUPAVIEW_CONFIGURED_DEPENDENCY_PROVIDER "${KETUPAVIEW_DEPENDENCY_PROVIDER}"
    CACHE INTERNAL "Provider fixed at first configure")

set(KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX "" CACHE PATH
    "Legacy controlled prefix containing LibRaw, OpenJPEG, WebP and libzip")

if(KETUPAVIEW_DEPENDENCY_PROVIDER STREQUAL "PREFIX")
    if(NOT KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX AND
       DEFINED VCPKG_INSTALLED_DIR AND DEFINED VCPKG_TARGET_TRIPLET)
        set(KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX
            "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}")
    endif()
    if(NOT IS_DIRECTORY "${KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX}")
        message(FATAL_ERROR
            "Image format support requires LibRaw, OpenJPEG, and WebP. Set "
            "KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX to their installed package prefix.")
    endif()
    list(PREPEND CMAKE_PREFIX_PATH "${KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX}")
    find_package(WebP CONFIG REQUIRED)
else()
    # Only the native Linux preset enters this branch. Keep the imported target
    # names used elsewhere in KetupaView; Arch's libwebp uses pkg-config.
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(KV_SYSTEM_WEBP REQUIRED IMPORTED_TARGET libwebp)
    pkg_check_modules(KV_SYSTEM_WEBPDEMUX REQUIRED IMPORTED_TARGET libwebpdemux)
    pkg_check_modules(KV_SYSTEM_WEBPMUX REQUIRED IMPORTED_TARGET libwebpmux)
    pkg_check_modules(KV_SYSTEM_LIBRAW REQUIRED libraw>=0.20.2)
    pkg_check_modules(KV_SYSTEM_LCMS2 REQUIRED lcms2)
    add_library(WebP::webp INTERFACE IMPORTED)
    set_property(TARGET WebP::webp PROPERTY
        INTERFACE_LINK_LIBRARIES PkgConfig::KV_SYSTEM_WEBP)
    add_library(WebP::webpdemux INTERFACE IMPORTED)
    set_property(TARGET WebP::webpdemux PROPERTY
        INTERFACE_LINK_LIBRARIES PkgConfig::KV_SYSTEM_WEBPDEMUX)
    add_library(WebP::libwebpmux INTERFACE IMPORTED)
    set_property(TARGET WebP::libwebpmux PROPERTY
        INTERFACE_LINK_LIBRARIES PkgConfig::KV_SYSTEM_WEBPMUX)

    find_library(KETUPAVIEW_SYSTEM_LIBRAW_LIBRARY NAMES raw REQUIRED)
    find_path(KETUPAVIEW_SYSTEM_LIBRAW_INCLUDE_DIR NAMES libraw/libraw.h REQUIRED)
    # JP2 and RAW are mandatory KetupaView formats even though KDE treats them
    # as optional. Fail early if the native development packages are absent.
    find_package(OpenJPEG CONFIG REQUIRED)
    message(STATUS "KetupaView system dependencies: LibRaw ${KV_SYSTEM_LIBRAW_VERSION}, "
        "WebP ${KV_SYSTEM_WEBP_VERSION}, OpenJPEG ${OpenJPEG_VERSION}")
endif()

# KDE's HEIF Qt plugin requires libheif's pkg-config metadata. The pinned
# vcpkg libheif port includes the libde265 HEVC decoder as a core dependency;
# disable its default x265 encoder feature in vcpkg.json (read-only viewer).
# Native Linux uses distro pkg-config; Windows uses the manifest's host pkgconf.
if(WIN32)
    set(_ketupaview_pkgconf_host_triplet "${VCPKG_HOST_TRIPLET}")
    if(NOT _ketupaview_pkgconf_host_triplet)
        set(_ketupaview_pkgconf_host_triplet "x64-windows")
    endif()
    find_program(KETUPAVIEW_PKGCONF_EXECUTABLE NAMES pkgconf.exe pkgconf
        HINTS
            "${VCPKG_INSTALLED_DIR}/${_ketupaview_pkgconf_host_triplet}/tools/pkgconf"
            "${KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX}/tools/pkgconf"
            "${VCPKG_ROOT}/installed/${_ketupaview_pkgconf_host_triplet}/tools/pkgconf"
        NO_DEFAULT_PATH)
    if(NOT KETUPAVIEW_PKGCONF_EXECUTABLE)
        message(FATAL_ERROR
            "HEIC requires vcpkg's host pkgconf.exe. Restore the pinned manifest "
            "(pkgconf host dependency) and use the matching VCPKG_INSTALLED_DIR.")
    endif()
    set(PKG_CONFIG_EXECUTABLE "${KETUPAVIEW_PKGCONF_EXECUTABLE}")
endif()
find_package(PkgConfig REQUIRED)
# CMake FindPkgConfig adds CMAKE_PREFIX_PATH to pkg-config's search paths,
# including the selected vcpkg triplet's lib/pkgconfig directory.
set(PKG_CONFIG_USE_CMAKE_PREFIX_PATH TRUE)
pkg_check_modules(KETUPAVIEW_LIBHEIF REQUIRED IMPORTED_TARGET libheif>=1.17.0)
pkg_check_modules(KETUPAVIEW_LIBDE265 REQUIRED IMPORTED_TARGET libde265)
message(STATUS "KetupaView HEIC decoder: libheif ${KETUPAVIEW_LIBHEIF_VERSION}, "
    "libde265 ${KETUPAVIEW_LIBDE265_VERSION} (decoder only)")
