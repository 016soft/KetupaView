# CMake feature-state tests for the optional libmpv dependency: disabled,
# optional and missing, required and present, required but missing (headers
# or, on Windows, a missing DLL), and an impossible combination. Each case configures
# tests/cmake/mpv_feature in its own build directory with a fake libmpv
# package, isolated from any libmpv installed on the machine.
#
# cmake -DSOURCE_DIR=<repo> -DWORK_DIR=<dir> -DGENERATOR=<gen>
#       [-DMAKE_PROGRAM=<ninja>] -P mpv_feature_tests.cmake
foreach(variable SOURCE_DIR WORK_DIR GENERATOR)
    if(NOT DEFINED ${variable})
        message(FATAL_ERROR "${variable} is required")
    endif()
endforeach()
# A fixed folder inside the caller's build tree, recreated on every run.
set(work "${WORK_DIR}/mpv-feature")
file(REMOVE_RECURSE "${work}")
file(MAKE_DIRECTORY "${work}")

# A fake libmpv development package: headers plus a runtime file.
set(fake "${work}/fake-mpv")
file(WRITE "${fake}/include/mpv/client.h"
    "#define MPV_CLIENT_API_VERSION MPV_MAKE_VERSION(2, 5)\n")
if(WIN32)
    set(runtime "${fake}/libmpv-2.dll")
else()
    set(runtime "${fake}/lib/libmpv.so.2")
    # Standard pkg-config installation layout: conda pkg-config 0.29.x
    # auto-relocates prefix relative to the parent of lib/pkgconfig.
    file(MAKE_DIRECTORY "${fake}/lib/pkgconfig")
    file(WRITE "${fake}/lib/pkgconfig/mpv.pc"
        "prefix=${fake}\nlibdir=\${prefix}/lib\nincludedir=\${prefix}/include\n"
        "Name: mpv\nDescription: fake\nVersion: 0.41.0\n"
        "Libs: -L\${libdir} -lmpv\nCflags: -I\${includedir}\n")
endif()
file(WRITE "${runtime}" "fake libmpv runtime\n")
file(SHA256 "${runtime}" runtime_sha256)
file(MAKE_DIRECTORY "${work}/empty-pkgconfig")

set(failures 0)
# configure(<name> <expect: success|failure> <with-fake: yes|no> <cmake args...>)
function(configure name expect with_fake)
    set(build "${work}/${name}")
    # Isolate this fake development-header fixture from the host machine.
    # CMake's FindPkgConfig adds those prefixes to PKG_CONFIG_PATH by default,
    # even when we set PKG_CONFIG_LIBDIR to a fake/empty fixture below.
    # Limit this nested test project to its explicit fixture without changing
    # dependency discovery in the real application configuration.
    set(arguments -S "${SOURCE_DIR}/tests/cmake/mpv_feature" -B "${build}" -G "${GENERATOR}"
        -DPKG_CONFIG_USE_CMAKE_PREFIX_PATH=FALSE)
    if(MAKE_PROGRAM)
        list(APPEND arguments "-DCMAKE_MAKE_PROGRAM=${MAKE_PROGRAM}")
    endif()
    if(with_fake)
        set(pkg_dir "${fake}/lib/pkgconfig")
        list(APPEND arguments "-DKETUPAVIEW_MPV_ROOT=${fake}"
            "-DKETUPAVIEW_MPV_HEADER_ROOT=${fake}/include")
    else()
        set(pkg_dir "${work}/empty-pkgconfig")
        list(APPEND arguments "-DKETUPAVIEW_MPV_ROOT=${work}/no-such-mpv"
            "-DKETUPAVIEW_MPV_HEADER_ROOT=${work}/no-such-mpv")
    endif()
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -E env --unset=KETUPAVIEW_MPV_ROOT
            "PKG_CONFIG_LIBDIR=${pkg_dir}" "PKG_CONFIG_PATH="
            "${CMAKE_COMMAND}" ${arguments} ${ARGN}
        RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
    set(configure_output "${output}" PARENT_SCOPE)
    set(info "")
    if(EXISTS "${build}/ketupaview-video-build.txt")
        file(READ "${build}/ketupaview-video-build.txt" info)
    endif()
    set(video_info "${info}" PARENT_SCOPE)
    if((expect STREQUAL "success" AND NOT result EQUAL 0) OR
       (expect STREQUAL "failure" AND result EQUAL 0))
        message(SEND_ERROR "FAIL: ${name}: expected configure ${expect}\n${output}")
        set(case_ok FALSE PARENT_SCOPE)
    else()
        set(case_ok TRUE PARENT_SCOPE)
    endif()
endfunction()

macro(expect_info name)
    foreach(line ${ARGN})
        string(FIND "${video_info}" "${line}\n" position)
        if(position EQUAL -1)
            message(SEND_ERROR "FAIL: ${name}: build info lacks '${line}':\n${video_info}")
            set(case_ok FALSE)
        endif()
    endforeach()
endmacro()
macro(expect_output name text)
    string(FIND "${configure_output}" "${text}" position)
    if(position EQUAL -1)
        message(SEND_ERROR "FAIL: ${name}: configure output lacks '${text}':\n${configure_output}")
        set(case_ok FALSE)
    endif()
endmacro()
macro(report name)
    if(case_ok)
        message(STATUS "PASS: ${name}")
    endif()
endmacro()

configure(disabled success yes -DKETUPAVIEW_ENABLE_MPV=OFF)
expect_info(disabled "video_enabled=0" "video_required=0" "video_compiled=0" "mpv_runtime_path=")
report("disabled: no video even when libmpv is present")

configure(optional-missing success no)
expect_info(optional-missing "video_enabled=1" "video_compiled=0")
expect_output(optional-missing "Video playback is disabled: mpv headers were not found.")
report("optional and missing: an image-only build that says so")

configure(optional-present success yes)
expect_info(optional-present "video_required=0" "video_compiled=1")
report("optional and present: video compiled, not required")

configure(required-present success yes -DKETUPAVIEW_REQUIRE_MPV=ON)
if(WIN32)
    file(REAL_PATH "${runtime}" real_runtime)
    expect_info(required-present "video_enabled=1" "video_required=1" "video_compiled=1"
        "mpv_runtime_path=${real_runtime}" "mpv_runtime_sha256=${runtime_sha256}"
        "mpv_client_api_headers=2.5")
else()
    # Linux compiles video support from headers *without* shipping libmpv.
    expect_info(required-present "video_enabled=1" "video_required=1" "video_compiled=1"
        "mpv_library_name=libmpv.so.2" "mpv_runtime_path=" "mpv_runtime_sha256="
        "mpv_client_api_headers=2.5")
endif()
report("required and present: compile-time headers are enough on Linux")

configure(required-missing failure no -DKETUPAVIEW_REQUIRE_MPV=ON)
report("required and missing: configure error")

file(RENAME "${runtime}" "${runtime}.moved")
if(WIN32)
    configure(required-no-runtime failure yes -DKETUPAVIEW_REQUIRE_MPV=ON)
    report("Windows requires the staged prebuilt DLL")
else()
    configure(required-no-runtime success yes -DKETUPAVIEW_REQUIRE_MPV=ON)
    expect_info(required-no-runtime "video_compiled=1" "mpv_runtime_path=")
    report("Linux compiles video support with headers alone")
endif()
file(RENAME "${runtime}.moved" "${runtime}")

configure(required-not-enabled failure yes -DKETUPAVIEW_ENABLE_MPV=OFF -DKETUPAVIEW_REQUIRE_MPV=ON)
expect_output(required-not-enabled "KETUPAVIEW_REQUIRE_MPV requires KETUPAVIEW_ENABLE_MPV=ON")
report("required but disabled: configure error")

# Reconfiguring an unchanged tree must not rewrite the build info, so the
# packagers see a deterministic contract.
file(SHA256 "${work}/required-present/ketupaview-video-build.txt" digest_before)
configure(required-present success yes -DKETUPAVIEW_REQUIRE_MPV=ON)
file(SHA256 "${work}/required-present/ketupaview-video-build.txt" digest_after)
if(NOT digest_before STREQUAL digest_after)
    message(SEND_ERROR "FAIL: reconfigure changed the build info")
else()
    message(STATUS "PASS: reconfigure keeps the build info byte for byte")
endif()
