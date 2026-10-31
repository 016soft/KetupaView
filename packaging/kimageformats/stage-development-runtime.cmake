foreach(required_var PLUGIN_DIR RUNTIME_DIRECTORY KF_PREFIX CONFIGURATION)
    if(NOT DEFINED ${required_var} OR "${${required_var}}" STREQUAL "")
        message(FATAL_ERROR "${required_var} must be set when staging the KetupaView development runtime")
    endif()
endforeach()
if(WIN32 AND (NOT DEFINED DEPENDENCY_PREFIX OR "${DEPENDENCY_PREFIX}" STREQUAL ""))
    message(FATAL_ERROR "DEPENDENCY_PREFIX must be set for Windows staging")
endif()
if(NOT IS_DIRECTORY "${PLUGIN_DIR}")
    message(FATAL_ERROR "Image-format plugins were not staged: ${PLUGIN_DIR}")
endif()

file(MAKE_DIRECTORY "${RUNTIME_DIRECTORY}/imageformats")
file(COPY "${PLUGIN_DIR}/" DESTINATION "${RUNTIME_DIRECTORY}/imageformats")

if(WIN32)
    if(CONFIGURATION STREQUAL "Debug")
        set(dependency_runtime_dir "${DEPENDENCY_PREFIX}/debug/bin")
    else()
        set(dependency_runtime_dir "${DEPENDENCY_PREFIX}/bin")
    endif()
    file(GLOB runtime_dlls
        "${KF_PREFIX}/bin/*.dll"
        "${KF_PREFIX}/lib/*.dll"
        "${dependency_runtime_dir}/*.dll"
    )
    foreach(runtime IN LISTS runtime_dlls)
        file(COPY "${runtime}" DESTINATION "${RUNTIME_DIRECTORY}")
    endforeach()
endif()
