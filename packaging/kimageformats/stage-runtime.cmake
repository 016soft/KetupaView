foreach(required_var PLUGIN_PREFIX OUTPUT_DIR QT_IMAGEFORMATS_PLUGIN_DIR
                    KIF_SOURCE KARCHIVE_SOURCE ECM_SOURCE)
    if(NOT DEFINED ${required_var} OR "${${required_var}}" STREQUAL "")
        message(FATAL_ERROR "${required_var} must be set when staging image-format plugins")
    endif()
endforeach()

if(NOT KETUPAVIEW_DEPENDENCY_PROVIDER STREQUAL "SYSTEM" AND
   (NOT DEFINED DEPENDENCY_PREFIX OR "${DEPENDENCY_PREFIX}" STREQUAL ""))
    message(FATAL_ERROR "DEPENDENCY_PREFIX is required for controlled runtime staging")
endif()

set(plugin_dir "${OUTPUT_DIR}/imageformats")
file(GLOB duplicate_qt_handlers
    "${plugin_dir}/qtga.*" "${plugin_dir}/qtgad.*"
    "${plugin_dir}/libqtga.*" "${plugin_dir}/qwebp.*"
    "${plugin_dir}/qwebpd.*" "${plugin_dir}/libqwebp.*")
if(duplicate_qt_handlers)
    file(REMOVE ${duplicate_qt_handlers})
endif()
if(WIN32)
    file(GLOB qt_image_plugins "${QT_IMAGEFORMATS_PLUGIN_DIR}/*.dll")
    set(tiff_plugin_name "qtiff.dll")
elseif(APPLE)
    file(GLOB qt_image_plugins "${QT_IMAGEFORMATS_PLUGIN_DIR}/lib*.dylib")
    set(tiff_plugin_name "libqtiff.dylib")
else()
    file(GLOB qt_image_plugins "${QT_IMAGEFORMATS_PLUGIN_DIR}/lib*.so*")
    set(tiff_plugin_name "libqtiff.so")
endif()
set(has_tiff_plugin FALSE)
foreach(plugin IN LISTS qt_image_plugins)
    get_filename_component(plugin_name "${plugin}" NAME)
    if(plugin_name STREQUAL tiff_plugin_name)
        set(has_tiff_plugin TRUE)
    endif()
endforeach()
if(NOT has_tiff_plugin)
    message(FATAL_ERROR
        "Qt's TIFF plugin was not found under ${QT_IMAGEFORMATS_PLUGIN_DIR}. "
        "Install the Qt Image Formats module matching the selected Qt SDK.")
endif()
foreach(plugin IN LISTS qt_image_plugins)
    get_filename_component(plugin_name "${plugin}" NAME)
    if(plugin_name MATCHES "^(qtga|libqtga|qwebp|libqwebp)")
        continue()
    endif()
    file(COPY "${plugin}" DESTINATION "${plugin_dir}")
endforeach()

if(WIN32)
    # Stage the shared KArchive and codec DLLs beside the development build.
    file(GLOB runtime_dlls
        "${PLUGIN_PREFIX}/bin/*.dll"
        "${PLUGIN_PREFIX}/lib/*.dll"
        "${DEPENDENCY_PREFIX}/bin/*.dll"
        "${DEPENDENCY_PREFIX}/debug/bin/*.dll")
    foreach(runtime IN LISTS runtime_dlls)
        get_filename_component(name "${runtime}" NAME)
        if(name MATCHES "^(dxcompiler|dxil|libwebpmux)\\.dll$")
            continue()
        endif()
        file(COPY "${runtime}" DESTINATION "${OUTPUT_DIR}")
    endforeach()
elseif(APPLE)
    file(GLOB runtime_libraries
        "${PLUGIN_PREFIX}/lib/*.dylib"
        "${DEPENDENCY_PREFIX}/lib/*.dylib"
        "${DEPENDENCY_PREFIX}/debug/lib/*.dylib")
    file(MAKE_DIRECTORY "${OUTPUT_DIR}/lib")
    foreach(runtime IN LISTS runtime_libraries)
        file(COPY "${runtime}" DESTINATION "${OUTPUT_DIR}/lib")
    endforeach()
else()
    # Native Linux links distro libraries dynamically; copy only the KDE
    # libraries built inside this tree. Keep controlled CI staging unchanged.
    if(KETUPAVIEW_DEPENDENCY_PROVIDER STREQUAL "SYSTEM")
        file(GLOB runtime_libraries "${PLUGIN_PREFIX}/lib/*.so*")
    else()
        file(GLOB runtime_libraries
            "${PLUGIN_PREFIX}/lib/*.so*"
            "${DEPENDENCY_PREFIX}/lib/*.so*")
    endif()
    file(MAKE_DIRECTORY "${OUTPUT_DIR}/lib")
    foreach(runtime IN LISTS runtime_libraries)
        file(COPY "${runtime}" DESTINATION "${OUTPUT_DIR}/lib")
    endforeach()
endif()

file(MAKE_DIRECTORY "${OUTPUT_DIR}/kimageformats-licenses")
foreach(license_pair
        "KImageFormats|${KIF_SOURCE}"
        "KArchive|${KARCHIVE_SOURCE}"
        "Extra-CMake-Modules|${ECM_SOURCE}")
    string(REPLACE "|" ";" license_fields "${license_pair}")
    list(GET license_fields 0 license_name)
    list(GET license_fields 1 license_root)
    set(license_destination "${OUTPUT_DIR}/kimageformats-licenses/${license_name}")
    file(MAKE_DIRECTORY "${license_destination}")
    foreach(license_file COPYING COPYING-CMAKE-SCRIPTS)
        if(EXISTS "${license_root}/${license_file}")
            file(COPY "${license_root}/${license_file}" DESTINATION "${license_destination}")
        endif()
    endforeach()
    if(IS_DIRECTORY "${license_root}/LICENSES")
        file(COPY "${license_root}/LICENSES" DESTINATION "${license_destination}")
    endif()
endforeach()
