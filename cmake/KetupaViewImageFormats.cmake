# Coordinates KDE KImageFormats plugins and their IDE/development runtime.
set(_ketupaview_source_root "${CMAKE_CURRENT_LIST_DIR}/..")

# Build KImageFormats as Qt image plugins rather than linking KDE libraries
# into KetupaView. ECM/KArchive and KImageFormats are pinned to Frameworks 6.31.
include(ExternalProject)
set(KETUPAVIEW_QT_IMAGEFORMATS_PLUGIN_DIR "" CACHE PATH
    "Qt imageformats plugin directory containing qtiff")
if(NOT KETUPAVIEW_QT_IMAGEFORMATS_PLUGIN_DIR)
    if(KETUPAVIEW_DEPENDENCY_PROVIDER STREQUAL "SYSTEM")
        # Distro Qt layouts use e.g. /usr/lib/qt6/plugins rather than /usr/plugins.
        # Query the qmake belonging to the selected Qt installation, not PATH.
        get_filename_component(_ketupaview_qt_root "${Qt6Core_DIR}/../../.." ABSOLUTE)
        find_program(_ketupaview_native_qmake NAMES qmake6 qmake
            HINTS "${_ketupaview_qt_root}/bin" "${_ketupaview_qt_root}/lib/qt6/bin"
            NO_DEFAULT_PATH)
        if(NOT _ketupaview_native_qmake)
            message(FATAL_ERROR "Qt qmake not found under ${_ketupaview_qt_root}. "
                "Install matching Qt development tools, or set KETUPAVIEW_QT_IMAGEFORMATS_PLUGIN_DIR.")
        endif()
        execute_process(COMMAND "${_ketupaview_native_qmake}" -query QT_INSTALL_PLUGINS
            OUTPUT_VARIABLE _ketupaview_native_qt_plugins
            OUTPUT_STRIP_TRAILING_WHITESPACE
            RESULT_VARIABLE _ketupaview_native_qmake_result)
        if(NOT _ketupaview_native_qmake_result EQUAL 0 OR
           NOT IS_DIRECTORY "${_ketupaview_native_qt_plugins}")
            message(FATAL_ERROR "Cannot determine the selected Qt SDK's plugin path from "
                "${_ketupaview_native_qmake}; set KETUPAVIEW_QT_IMAGEFORMATS_PLUGIN_DIR.")
        endif()
        set(KETUPAVIEW_QT_IMAGEFORMATS_PLUGIN_DIR
            "${_ketupaview_native_qt_plugins}/imageformats")
    elseif(DEFINED QT6_INSTALL_PREFIX AND DEFINED QT6_INSTALL_PLUGINS)
        set(KETUPAVIEW_QT_IMAGEFORMATS_PLUGIN_DIR
            "${QT6_INSTALL_PREFIX}/${QT6_INSTALL_PLUGINS}/imageformats")
    else()
        get_filename_component(_ketupaview_qt_root "${Qt6Core_DIR}/../../.." ABSOLUTE)
        set(KETUPAVIEW_QT_IMAGEFORMATS_PLUGIN_DIR "${_ketupaview_qt_root}/plugins/imageformats")
    endif()
endif()
if(WIN32)
    set(_ketupaview_qt_tiff_plugin "${KETUPAVIEW_QT_IMAGEFORMATS_PLUGIN_DIR}/qtiff.dll")
    set(_ketupaview_qt_tiff_debug_plugin "${KETUPAVIEW_QT_IMAGEFORMATS_PLUGIN_DIR}/qtiffd.dll")
elseif(APPLE)
    set(_ketupaview_qt_tiff_plugin "${KETUPAVIEW_QT_IMAGEFORMATS_PLUGIN_DIR}/libqtiff.dylib")
else()
    set(_ketupaview_qt_tiff_plugin "${KETUPAVIEW_QT_IMAGEFORMATS_PLUGIN_DIR}/libqtiff.so")
endif()
if(NOT EXISTS "${_ketupaview_qt_tiff_plugin}")
    message(FATAL_ERROR
        "Qt's TIFF plugin was not found at ${_ketupaview_qt_tiff_plugin}. "
        "Install the Qt Image Formats module matching the selected Qt SDK.")
endif()
if(WIN32 AND (CMAKE_BUILD_TYPE STREQUAL "Debug" OR
   (CMAKE_CONFIGURATION_TYPES AND "Debug" IN_LIST CMAKE_CONFIGURATION_TYPES)) AND
   NOT EXISTS "${_ketupaview_qt_tiff_debug_plugin}")
    message(FATAL_ERROR
        "Qt's Debug TIFF plugin was not found at ${_ketupaview_qt_tiff_debug_plugin}. "
        "Install the Qt Image Formats module including Debug plugins for this Qt/MSVC kit.")
endif()

set(KETUPAVIEW_KF_INSTALL_PREFIX "${CMAKE_BINARY_DIR}/kimageformats-prefix")
set(KETUPAVIEW_KDE_SOURCE_ROOT "${CMAKE_BINARY_DIR}/kfsrc" CACHE PATH
    "Directory for the pinned ECM, KArchive, and KImageFormats source checkouts")
set(KETUPAVIEW_KDE_BUILD_ROOT "${CMAKE_BINARY_DIR}/kfbuild" CACHE PATH
    "Directory for the ECM, KArchive, and KImageFormats build trees")
set(KETUPAVIEW_KIF_PLUGIN_SOURCE "${KETUPAVIEW_KF_INSTALL_PREFIX}/plugins/imageformats")
set(KETUPAVIEW_KIF_PLUGIN_DESTINATION "${CMAKE_BINARY_DIR}/imageformats")
set(_ketupaview_kif_cmake_prefixes "${KETUPAVIEW_KF_INSTALL_PREFIX}")
set(_ketupaview_kif_system_cmake_args "")
set(_ketupaview_uses_system_libraries OFF)
if(KETUPAVIEW_DEPENDENCY_PROVIDER STREQUAL "SYSTEM")
    set(_ketupaview_uses_system_libraries ON)
    # Do not pass an empty prefix: KDE should use the distro's libraries.
    set(_ketupaview_libraw_release_library "${KETUPAVIEW_SYSTEM_LIBRAW_LIBRARY}")
    list(APPEND _ketupaview_kif_system_cmake_args
        "-DOpenJPEG_DIR:PATH=${OpenJPEG_DIR}"
        "-DLibRaw_INCLUDE_DIR:PATH=${KETUPAVIEW_SYSTEM_LIBRAW_INCLUDE_DIR}")
else()
    list(APPEND _ketupaview_kif_cmake_prefixes
        "${KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX}")
    find_library(_ketupaview_libraw_release_library
        NAMES raw
        PATHS
            "${KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX}/lib/manual-link"
            "${KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX}/lib"
        NO_DEFAULT_PATH
    )
    if(NOT _ketupaview_libraw_release_library)
        message(FATAL_ERROR
            "LibRaw's release library was not found under ${KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX}. "
            "Restore the vcpkg libraw package for the selected triplet.")
    endif()
endif()
list(APPEND _ketupaview_kif_cmake_prefixes ${CMAKE_PREFIX_PATH})
string(REPLACE ";" "|" _ketupaview_kif_cmake_prefix
    "${_ketupaview_kif_cmake_prefixes}")
if(WIN32)
    find_library(_ketupaview_libraw_debug_library
        NAMES rawd
        PATHS
            "${KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX}/debug/lib/manual-link"
            "${KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX}/debug/lib"
        NO_DEFAULT_PATH
    )
    if((CMAKE_BUILD_TYPE STREQUAL "Debug" OR
        (CMAKE_CONFIGURATION_TYPES AND "Debug" IN_LIST CMAKE_CONFIGURATION_TYPES)) AND
       NOT _ketupaview_libraw_debug_library)
        message(FATAL_ERROR
            "LibRaw's Debug library was not found under ${KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX}/debug. "
            "Restore the vcpkg debug package for the selected triplet.")
    endif()
else()
    set(_ketupaview_libraw_debug_library "${_ketupaview_libraw_release_library}")
endif()

if(CMAKE_CONFIGURATION_TYPES)
    set(_ketupaview_kde_configurations "Debug|Release")
else()
    if(CMAKE_BUILD_TYPE)
        set(_ketupaview_kde_configurations "${CMAKE_BUILD_TYPE}")
    else()
        set(_ketupaview_kde_configurations "Release")
    endif()
endif()
if(WIN32)
    # Qt's Windows loader expects separate Debug plugin DLL names. Applying the
    # same postfix to KDE libraries prevents Debug/Release ExternalProject
    # installs from replacing each other's runtime files in a shared prefix.
    set(_ketupaview_kde_postfix_cmake_arg "-DCMAKE_DEBUG_POSTFIX:STRING=d")
else()
    set(_ketupaview_kde_postfix_cmake_arg "")
endif()
if(WIN32)
    set(_ketupaview_karchive_install_rpath "")
    set(_ketupaview_kif_install_rpath "")
elseif(APPLE)
    set(_ketupaview_karchive_install_rpath "@loader_path")
    set(_ketupaview_kif_install_rpath "@loader_path/../../lib;@loader_path/../lib")
else()
    set(_ketupaview_karchive_install_rpath "$ORIGIN")
    set(_ketupaview_kif_install_rpath "$ORIGIN/../../lib;$ORIGIN/../lib")
endif()
string(REPLACE ";" "|" _ketupaview_kif_install_rpath_arg
    "${_ketupaview_kif_install_rpath}")
# The image plugins link Qt6::Gui; as in the application they must not require
# the host's libOpenGL.so.0 (see OpenGL_GL_PREFERENCE in the top CMakeLists.txt).
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(_ketupaview_kif_opengl_cmake_arg "-DOpenGL_GL_PREFERENCE:STRING=LEGACY")
else()
    set(_ketupaview_kif_opengl_cmake_arg "")
endif()

ExternalProject_Add(ketupaview_ecm
    GIT_REPOSITORY https://github.com/KDE/extra-cmake-modules.git
    GIT_TAG v6.31.0
    GIT_SHALLOW TRUE
    UPDATE_DISCONNECTED TRUE
    SOURCE_DIR "${KETUPAVIEW_KDE_SOURCE_ROOT}/ecm"
    BINARY_DIR "${KETUPAVIEW_KDE_BUILD_ROOT}/ecm"
    CMAKE_ARGS
        -DCMAKE_INSTALL_PREFIX:PATH=<INSTALL_DIR>
        -DBUILD_DOC:BOOL=OFF
        -DBUILD_TESTING:BOOL=OFF
    BUILD_COMMAND "${CMAKE_COMMAND}" --build <BINARY_DIR> --config Release --parallel
    INSTALL_COMMAND "${CMAKE_COMMAND}" --install <BINARY_DIR> --config Release
    INSTALL_DIR "${KETUPAVIEW_KF_INSTALL_PREFIX}"
)

ExternalProject_Add(ketupaview_karchive
    GIT_REPOSITORY https://github.com/KDE/karchive.git
    GIT_TAG v6.31.0
    GIT_SHALLOW TRUE
    UPDATE_DISCONNECTED TRUE
    SOURCE_DIR "${KETUPAVIEW_KDE_SOURCE_ROOT}/karchive"
    BINARY_DIR "${KETUPAVIEW_KDE_BUILD_ROOT}/karchive"
    INSTALL_DIR "${KETUPAVIEW_KF_INSTALL_PREFIX}"
    LIST_SEPARATOR "|"
    CMAKE_ARGS
        -DCMAKE_INSTALL_PREFIX:PATH=<INSTALL_DIR>
        -DCMAKE_BUILD_TYPE:STRING=${CMAKE_BUILD_TYPE}
        ${_ketupaview_kde_postfix_cmake_arg}
        -DCMAKE_PREFIX_PATH:STRING=${_ketupaview_kif_cmake_prefix}
        -DCMAKE_INSTALL_RPATH:STRING=${_ketupaview_karchive_install_rpath}
        -DKDE_INSTALL_LIBDIR:PATH=lib
        -DECM_DIR:PATH=<INSTALL_DIR>/share/ECM/cmake
        -DQt6Core_DIR:PATH=${Qt6Core_DIR}
        # KArchive's WITH_* options only mean "required"; OFF still links a
        # library that find_package finds. KRA/ORA are plain ZIP containers,
        # so OpenSSL (7z AES decryption) is never needed: keep it out, or the
        # packages ship a 5 MB libcrypto for KArchive alone.
        -DWITH_BZIP2:BOOL=OFF
        -DWITH_LIBLZMA:BOOL=OFF
        -DWITH_OPENSSL:BOOL=OFF
        -DCMAKE_DISABLE_FIND_PACKAGE_OpenSSL:BOOL=ON
        -DWITH_LIBZSTD:BOOL=OFF
        -DBUILD_TESTING:BOOL=OFF
    BUILD_COMMAND "${CMAKE_COMMAND}"
        "-DBINARY_DIR=<BINARY_DIR>"
        "-DINSTALL_PREFIX=<INSTALL_DIR>"
        "-DCONFIGURATIONS=${_ketupaview_kde_configurations}"
        -P "${_ketupaview_source_root}/packaging/kimageformats/build-and-install.cmake"
    INSTALL_COMMAND ""
    DEPENDS ketupaview_ecm
)

ExternalProject_Add(ketupaview_kimageformats
    GIT_REPOSITORY https://github.com/KDE/kimageformats.git
    GIT_TAG v6.31.0
    GIT_SHALLOW TRUE
    UPDATE_DISCONNECTED TRUE
    SOURCE_DIR "${KETUPAVIEW_KDE_SOURCE_ROOT}/kimageformats"
    BINARY_DIR "${KETUPAVIEW_KDE_BUILD_ROOT}/kimageformats"
    INSTALL_DIR "${KETUPAVIEW_KF_INSTALL_PREFIX}"
    LIST_SEPARATOR "|"
    PATCH_COMMAND "${CMAKE_COMMAND}"
        "-DKIF_SOURCE=${KETUPAVIEW_KDE_SOURCE_ROOT}/kimageformats"
        "-DKETUPAVIEW_SYSTEM_LIBRARIES:BOOL=${_ketupaview_uses_system_libraries}"
        -P "${_ketupaview_source_root}/packaging/kimageformats/patch-libraw-linkage.cmake"
        COMMAND "${CMAKE_COMMAND}"
        "-DKIF_SOURCE=${KETUPAVIEW_KDE_SOURCE_ROOT}/kimageformats"
        -P "${_ketupaview_source_root}/packaging/kimageformats/patch-libheif-reader.cmake"
    CMAKE_ARGS
        -DCMAKE_INSTALL_PREFIX:PATH=<INSTALL_DIR>
        -DCMAKE_BUILD_TYPE:STRING=${CMAKE_BUILD_TYPE}
        ${_ketupaview_kde_postfix_cmake_arg}
        -DCMAKE_PREFIX_PATH:STRING=${_ketupaview_kif_cmake_prefix}
        -DCMAKE_INSTALL_RPATH:STRING=${_ketupaview_kif_install_rpath_arg}
        -DKETUPAVIEW_KIF_INSTALL_RPATH:STRING=${_ketupaview_kif_install_rpath_arg}
        ${_ketupaview_kif_opengl_cmake_arg}
        -DKDE_INSTALL_LIBDIR:PATH=lib
        -DECM_DIR:PATH=<INSTALL_DIR>/share/ECM/cmake
        -DKF6Archive_DIR:PATH=<INSTALL_DIR>/lib/cmake/KF6Archive
        ${_ketupaview_kif_system_cmake_args}
        -DLibRaw_LIBRARIES:FILEPATH=${_ketupaview_libraw_release_library}
        -DKETUPAVIEW_LIBRAW_DEBUG_LIBRARY:FILEPATH=${_ketupaview_libraw_debug_library}
        -DQt6Gui_DIR:PATH=${Qt6Gui_DIR}
        -DKDE_INSTALL_QTPLUGINDIR:PATH=plugins
        -DKIMAGEFORMATS_HEIF:BOOL=ON
        -DPKG_CONFIG_EXECUTABLE:FILEPATH=${PKG_CONFIG_EXECUTABLE}
        -DPKG_CONFIG_USE_CMAKE_PREFIX_PATH:BOOL=TRUE
        -DKIMAGEFORMATS_JXL:BOOL=OFF
        -DCMAKE_DISABLE_FIND_PACKAGE_OpenEXR:BOOL=TRUE
        -DCMAKE_DISABLE_FIND_PACKAGE_libavif:BOOL=TRUE
        -DBUILD_TESTING:BOOL=OFF
    BUILD_COMMAND "${CMAKE_COMMAND}"
        "-DBINARY_DIR=<BINARY_DIR>"
        "-DINSTALL_PREFIX=<INSTALL_DIR>"
        "-DCONFIGURATIONS=${_ketupaview_kde_configurations}"
        -P "${_ketupaview_source_root}/packaging/kimageformats/build-and-install.cmake"
    INSTALL_COMMAND ""
    DEPENDS ketupaview_karchive
)

add_custom_target(ketupaview_image_format_plugins ALL
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${KETUPAVIEW_KIF_PLUGIN_DESTINATION}"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
        "${KETUPAVIEW_KIF_PLUGIN_SOURCE}" "${KETUPAVIEW_KIF_PLUGIN_DESTINATION}"
    COMMAND "${CMAKE_COMMAND}"
        "-DPLUGIN_DIR=${KETUPAVIEW_KIF_PLUGIN_DESTINATION}"
        -P "${_ketupaview_source_root}/packaging/kimageformats/verify-plugins.cmake"
    COMMAND "${CMAKE_COMMAND}"
        "-DPLUGIN_PREFIX=${KETUPAVIEW_KF_INSTALL_PREFIX}"
        "-DDEPENDENCY_PREFIX=${KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX}"
        "-DKETUPAVIEW_DEPENDENCY_PROVIDER=${KETUPAVIEW_DEPENDENCY_PROVIDER}"
        "-DQT_IMAGEFORMATS_PLUGIN_DIR=${KETUPAVIEW_QT_IMAGEFORMATS_PLUGIN_DIR}"
        "-DKIF_SOURCE=${KETUPAVIEW_KDE_SOURCE_ROOT}/kimageformats"
        "-DKARCHIVE_SOURCE=${KETUPAVIEW_KDE_SOURCE_ROOT}/karchive"
        "-DECM_SOURCE=${KETUPAVIEW_KDE_SOURCE_ROOT}/ecm"
        "-DOUTPUT_DIR=${CMAKE_BINARY_DIR}"
        -P "${_ketupaview_source_root}/packaging/kimageformats/stage-runtime.cmake"
    DEPENDS ketupaview_kimageformats
    VERBATIM
)

# Qt looks for image plugins below the executable's directory. This extra
# staging step is required for Visual Studio/Ninja Multi-Config output folders
# (Debug/, Release/) and makes a target-only KetupaView build IDE-launchable.
add_dependencies(ketupaview ketupaview_image_format_plugins)
set(_ketupaview_plugin_runtime_dir "$<TARGET_FILE_DIR:ketupaview>")
if(CMAKE_CONFIGURATION_TYPES)
    set(_ketupaview_runtime_configuration "$<CONFIG>")
elseif(CMAKE_BUILD_TYPE)
    set(_ketupaview_runtime_configuration "${CMAKE_BUILD_TYPE}")
else()
    # The external KDE stack uses Release when a single-config build type is unset.
    set(_ketupaview_runtime_configuration "Release")
endif()
add_custom_command(TARGET ketupaview POST_BUILD
    COMMAND "${CMAKE_COMMAND}"
        "-DPLUGIN_DIR=${KETUPAVIEW_KIF_PLUGIN_DESTINATION}"
        "-DRUNTIME_DIRECTORY=${_ketupaview_plugin_runtime_dir}"
        "-DKF_PREFIX=${KETUPAVIEW_KF_INSTALL_PREFIX}"
        "-DDEPENDENCY_PREFIX=${KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX}"
        "-DCONFIGURATION=${_ketupaview_runtime_configuration}"
        -P "${_ketupaview_source_root}/packaging/kimageformats/stage-development-runtime.cmake"
    COMMENT "Staging image-format plugins and runtime dependencies next to KetupaView"
    VERBATIM
)
