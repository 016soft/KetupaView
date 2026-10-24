foreach(required_var BINARY_DIR INSTALL_PREFIX CONFIGURATIONS)
    if(NOT DEFINED ${required_var} OR "${${required_var}}" STREQUAL "")
        message(FATAL_ERROR "${required_var} must be set for the pinned KDE build")
    endif()
endforeach()

string(REPLACE "|" ";" build_configurations "${CONFIGURATIONS}")
foreach(configuration IN LISTS build_configurations)
    execute_process(
        COMMAND "${CMAKE_COMMAND}" --build "${BINARY_DIR}"
            --config "${configuration}" --parallel
        RESULT_VARIABLE build_result
    )
    if(NOT build_result EQUAL 0)
        message(FATAL_ERROR "KDE dependency build failed for ${configuration} (${build_result})")
    endif()

    execute_process(
        COMMAND "${CMAKE_COMMAND}" --install "${BINARY_DIR}"
            --config "${configuration}" --prefix "${INSTALL_PREFIX}"
        RESULT_VARIABLE install_result
    )
    if(NOT install_result EQUAL 0)
        message(FATAL_ERROR "KDE dependency install failed for ${configuration} (${install_result})")
    endif()
endforeach()
