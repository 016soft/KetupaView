# Locates libmpv for the embedded video player and defines the imported
# target `ketupaview_mpv`. Sets KETUPAVIEW_MPV_FOUND in the caller's scope.
#
# Linux/macOS: pkg-config module "mpv".
# Windows: a libmpv development package (for example the "mpv-dev-x86_64"
# builds from shinchiro/mpv-winbuild-cmake) in KETUPAVIEW_MPV_ROOT, laid out
# as include/mpv/*.h and libmpv-2.dll. Those packages carry only a MinGW
# import library, so for MSVC an import library is generated from the DLL's
# exports at configure time. The DLL is copied next to the executables.

set(KETUPAVIEW_MPV_ROOT "$ENV{KETUPAVIEW_MPV_ROOT}" CACHE PATH
    "Windows: folder of a libmpv development package (include/mpv, libmpv-2.dll)")

function(ketupaview_generate_msvc_mpv_import_library dll output)
    get_filename_component(tool_directory "${CMAKE_LINKER}" DIRECTORY)
    find_program(KETUPAVIEW_DUMPBIN NAMES dumpbin HINTS "${tool_directory}")
    if(NOT KETUPAVIEW_DUMPBIN OR NOT CMAKE_AR)
        message(FATAL_ERROR "dumpbin and lib are needed to create an MSVC import library for ${dll}")
    endif()
    execute_process(COMMAND "${KETUPAVIEW_DUMPBIN}" /nologo /exports "${dll}"
        OUTPUT_VARIABLE exports RESULT_VARIABLE result)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "dumpbin /exports failed for ${dll}")
    endif()
    string(REGEX MATCHALL "[ \t]mpv_[A-Za-z0-9_]+" symbols "${exports}")
    list(TRANSFORM symbols STRIP)
    list(REMOVE_DUPLICATES symbols)
    get_filename_component(dll_name "${dll}" NAME)
    list(JOIN symbols "\n    " export_lines)
    get_filename_component(output_directory "${output}" DIRECTORY)
    file(MAKE_DIRECTORY "${output_directory}")
    set(def "${output_directory}/libmpv.def")
    file(WRITE "${def}" "LIBRARY ${dll_name}\nEXPORTS\n    ${export_lines}\n")
    execute_process(COMMAND "${CMAKE_AR}" /nologo "/def:${def}" "/out:${output}" /machine:x64
        RESULT_VARIABLE result)
    if(NOT result EQUAL 0 OR NOT EXISTS "${output}")
        message(FATAL_ERROR "lib /def failed to create ${output}")
    endif()
endfunction()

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
        set(dll "${root}/libmpv-2.dll")
        if(MSVC)
            set(import_library "${CMAKE_BINARY_DIR}/libmpv/mpv.lib")
            if(NOT EXISTS "${import_library}" OR "${dll}" IS_NEWER_THAN "${import_library}")
                ketupaview_generate_msvc_mpv_import_library("${dll}" "${import_library}")
            endif()
        else()
            set(import_library "${root}/libmpv.dll.a")
        endif()
        add_library(ketupaview_mpv SHARED IMPORTED GLOBAL)
        set_target_properties(ketupaview_mpv PROPERTIES
            IMPORTED_LOCATION "${dll}"
            IMPORTED_IMPLIB "${import_library}"
            INTERFACE_INCLUDE_DIRECTORIES "${root}/include")
        set(KETUPAVIEW_MPV_DLL "${dll}" PARENT_SCOPE)
    else()
        find_package(PkgConfig REQUIRED)
        if(required)
            pkg_check_modules(KV_MPV REQUIRED IMPORTED_TARGET mpv)
        else()
            pkg_check_modules(KV_MPV QUIET IMPORTED_TARGET mpv)
        endif()
        if(NOT KV_MPV_FOUND)
            return()
        endif()
        add_library(ketupaview_mpv INTERFACE IMPORTED GLOBAL)
        target_link_libraries(ketupaview_mpv INTERFACE PkgConfig::KV_MPV)
    endif()
    set(KETUPAVIEW_MPV_FOUND TRUE PARENT_SCOPE)
endfunction()
