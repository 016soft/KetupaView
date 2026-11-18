# Shared by CMake configure and the build-time metadata refresh target. Keep
# source archives buildable: the version never depends on Git being present.
function(ketupaview_write_version_metadata source_dir output_file version)
    if(NOT version MATCHES "^(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)$")
        message(FATAL_ERROR "KetupaView version must be canonical MAJOR.MINOR.PATCH: ${version}")
    endif()
    string(REPLACE "." ";" version_components "${version}")
    foreach(component IN LISTS version_components)
        string(LENGTH "${component}" component_length)
        if(component_length GREATER 5 OR component GREATER 65535)
            message(FATAL_ERROR "KetupaView version components must fit Windows VERSIONINFO (0..65535)")
        endif()
    endforeach()

    set(source_commit "")
    set(source_dirty false)
    # A Flatpak builder receives an archive without .git. CI may supply the
    # verified checkout SHA explicitly; never guess it from the CI repository.
    if(DEFINED ENV{KETUPAVIEW_SOURCE_COMMIT} AND
       NOT "$ENV{KETUPAVIEW_SOURCE_COMMIT}" STREQUAL "")
        set(source_commit "$ENV{KETUPAVIEW_SOURCE_COMMIT}")
        string(LENGTH "${source_commit}" flatpak_sha_length)
        if(NOT flatpak_sha_length EQUAL 40 OR
           NOT source_commit MATCHES "^[0-9a-f]+$")
            message(FATAL_ERROR "KETUPAVIEW_SOURCE_COMMIT must be a full 40-character Git SHA")
        endif()
    endif()
    # Check this source root, not a parent repository containing an extracted
    # archive. .git may be a directory or a worktree's indirection file.
    if(EXISTS "${source_dir}/.git")
        find_package(Git QUIET)
        if(NOT GIT_FOUND)
            message(FATAL_ERROR "Git is required to identify this KetupaView checkout")
        endif()
        execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${source_dir}" rev-parse --verify HEAD
            RESULT_VARIABLE commit_result OUTPUT_VARIABLE source_commit
            OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_VARIABLE git_error)
        string(LENGTH "${source_commit}" commit_length)
        if(NOT commit_result EQUAL 0 OR NOT commit_length EQUAL 40 OR
           NOT source_commit MATCHES "^[0-9a-f]+$")
            message(FATAL_ERROR "Cannot identify KetupaView source commit: ${git_error}")
        endif()
        execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${source_dir}"
            status --porcelain --untracked-files=normal
            RESULT_VARIABLE status_result OUTPUT_VARIABLE source_status
            OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_VARIABLE git_error)
        if(NOT status_result EQUAL 0)
            message(FATAL_ERROR "Cannot inspect KetupaView source state: ${git_error}")
        endif()
        if(NOT source_status STREQUAL "")
            set(source_dirty true)
        endif()
        if(DEFINED ENV{KETUPAVIEW_SOURCE_COMMIT} AND
           NOT "$ENV{KETUPAVIEW_SOURCE_COMMIT}" STREQUAL "${source_commit}")
            message(FATAL_ERROR "Specified KetupaView source SHA disagrees with Git checkout")
        endif()
    endif()

    set(metadata "{\n  \"schema_version\": 1,\n  \"version\": \"${version}\",\n  \"source_commit\": \"${source_commit}\",\n  \"source_dirty\": ${source_dirty}\n}\n")
    get_filename_component(output_dir "${output_file}" DIRECTORY)
    file(MAKE_DIRECTORY "${output_dir}")
    # Preserve timestamps when nothing changed, including incremental builds.
    if(EXISTS "${output_file}")
        file(READ "${output_file}" previous_metadata)
        if(previous_metadata STREQUAL metadata)
            return()
        endif()
    endif()
    file(WRITE "${output_file}" "${metadata}")
endfunction()

if(CMAKE_SCRIPT_MODE_FILE STREQUAL CMAKE_CURRENT_LIST_FILE)
    foreach(required KETUPAVIEW_VERSION_SOURCE_DIR KETUPAVIEW_VERSION_OUTPUT KETUPAVIEW_VERSION_VALUE)
        if(NOT DEFINED ${required} OR "${${required}}" STREQUAL "")
            message(FATAL_ERROR "${required} is required")
        endif()
    endforeach()
    ketupaview_write_version_metadata("${KETUPAVIEW_VERSION_SOURCE_DIR}"
        "${KETUPAVIEW_VERSION_OUTPUT}" "${KETUPAVIEW_VERSION_VALUE}")
endif()
