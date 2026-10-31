if(NOT DEFINED PLUGIN_DIR OR NOT IS_DIRECTORY "${PLUGIN_DIR}")
    message(FATAL_ERROR "KImageFormats plugin directory does not exist: ${PLUGIN_DIR}")
endif()

set(required_plugins
    ani ff hdr iff jp2 pfm psd pxr ras sct tim tga xcf raw kra heif
)
foreach(plugin IN LISTS required_plugins)
    file(GLOB matches "${PLUGIN_DIR}/*kimg_${plugin}*")
    if(NOT matches)
        message(FATAL_ERROR
            "Required KImageFormats plugin kimg_${plugin} was not built in ${PLUGIN_DIR}")
    endif()
endforeach()
