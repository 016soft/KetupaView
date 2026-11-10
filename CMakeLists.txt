cmake_minimum_required(VERSION 3.30)

project(KetupaView VERSION 0.1.0 LANGUAGES CXX)

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/KetupaViewVersion.cmake")
set(KETUPAVIEW_VERSION_METADATA "${CMAKE_CURRENT_BINARY_DIR}/ketupaview-version.json")
ketupaview_write_version_metadata("${CMAKE_CURRENT_SOURCE_DIR}"
    "${KETUPAVIEW_VERSION_METADATA}" "${PROJECT_VERSION}")
configure_file(include/ketupaview/version.h.in
    "${CMAKE_CURRENT_BINARY_DIR}/generated/ketupaview/version.h" @ONLY)
add_custom_target(ketupaview_version_metadata ALL
    COMMAND "${CMAKE_COMMAND}"
        "-DKETUPAVIEW_VERSION_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}"
        "-DKETUPAVIEW_VERSION_OUTPUT=${KETUPAVIEW_VERSION_METADATA}"
        "-DKETUPAVIEW_VERSION_VALUE=${PROJECT_VERSION}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/KetupaViewVersion.cmake"
    COMMENT "Refreshing KetupaView version metadata"
    VERBATIM)

if(WIN32)
    enable_language(RC)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 6.12 REQUIRED COMPONENTS Core Widgets Concurrent LinguistTools)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(Qt6 6.12 REQUIRED COMPONENTS DBus)
endif()
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/KetupaViewDependencies.cmake")

option(KETUPAVIEW_ENABLE_ARCHIVES "Enable archive browsing when archive libraries are available" ON)
option(KETUPAVIEW_REQUIRE_ARCHIVES "Fail unless libarchive and libzip are available" ON)
option(KETUPAVIEW_ENABLE_MPV "Play video files with an embedded libmpv player when available" ON)
option(KETUPAVIEW_REQUIRE_MPV "Fail unless libmpv development headers are available at build time" OFF)
option(KETUPAVIEW_BUILD_ARCHIVE_BENCHMARKS
    "Build opt-in generated-fixture archive listing and member-read benchmarks" OFF)
if(KETUPAVIEW_REQUIRE_ARCHIVES AND NOT KETUPAVIEW_ENABLE_ARCHIVES)
    message(FATAL_ERROR "KETUPAVIEW_REQUIRE_ARCHIVES requires KETUPAVIEW_ENABLE_ARCHIVES=ON")
endif()
if(KETUPAVIEW_ENABLE_ARCHIVES)
    if(KETUPAVIEW_REQUIRE_ARCHIVES)
        find_package(LibArchive REQUIRED)
        find_package(libzip CONFIG REQUIRED)
    else()
        find_package(LibArchive QUIET)
        find_package(libzip CONFIG QUIET)
    endif()
else()
    set(LibArchive_FOUND FALSE)
    set(libzip_FOUND FALSE)
endif()
set(KETUPAVIEW_ARCHIVES_FOUND FALSE)
if(LibArchive_FOUND AND libzip_FOUND)
    set(KETUPAVIEW_ARCHIVES_FOUND TRUE)
elseif(KETUPAVIEW_ENABLE_ARCHIVES)
    message(STATUS
        "Archive browsing is explicitly feature-reduced: libarchive and/or libzip was not found. "
        "Set KETUPAVIEW_REQUIRE_ARCHIVES=ON for a full-feature build.")
endif()
# Must match include/ketupaview/core/supported_languages.h (checked by
# ketupaview_i18n_tests through KETUPAVIEW_TRANSLATED_LANGUAGES).
set(KETUPAVIEW_TRANSLATED_LANGUAGES hu ja de it)
qt_standard_project_setup(
    I18N_SOURCE_LANGUAGE en
    I18N_TRANSLATED_LANGUAGES ${KETUPAVIEW_TRANSLATED_LANGUAGES}
)

add_library(ketupaview_core
    src/i18n/application_language_manager.cpp
    src/platform/os_integration/integration_manager.cpp
    src/platform/os_integration/integration_catalog.cpp
    src/platform/os_integration/linux_desktop_entries.cpp
    src/platform/os_integration/linux_integration.cpp
    src/platform/os_integration/linux_managed_icons.cpp
    src/platform/os_integration/linux_owned_files.cpp
    src/platform/os_integration/windows_integration.cpp
    src/platform/os_integration/windows_registry.cpp
    resources/os_integration.qrc
    src/core/cancellation.cpp
    src/core/collection_navigator.cpp
    src/core/collection_path.cpp
    src/core/image_sequence.cpp
    src/core/natural_order.cpp
    src/core/slideshow_sequence.cpp
    src/performance/navigation_performance.cpp
    src/performance/navigation_trace_writer.cpp
    src/performance/navigation_trace_session.cpp
    src/core/view_transform.cpp
    src/core/keyboard_commands.cpp
    src/core/viewer_display_names.cpp
    src/core/viewer_preferences.cpp
    src/core/logging_settings.cpp
    src/core/application_log.cpp
    src/core/log_categories.cpp
)
target_include_directories(ketupaview_core PUBLIC include "${CMAKE_CURRENT_BINARY_DIR}/generated")
set_target_properties(ketupaview_core PROPERTIES AUTORCC ON)
target_compile_features(ketupaview_core PUBLIC cxx_std_20)
target_link_libraries(ketupaview_core PUBLIC Qt6::Core)
target_compile_definitions(ketupaview_core PRIVATE KETUPAVIEW_BUILD_ID="${PROJECT_VERSION}")
if(WIN32)
    target_link_libraries(ketupaview_core PRIVATE advapi32)
endif()

if(KETUPAVIEW_ARCHIVES_FOUND)
    message(STATUS "KetupaView archive backend: libarchive ${LibArchive_VERSION} and libzip ${libzip_VERSION}")
    set(KETUPAVIEW_ARCHIVE_BACKEND
        src/archive/libarchive_backend.cpp
        src/archive/libarchive_file_reader.cpp
        src/archive/rar5_metadata_scanner.cpp
        src/archive/zip_archive_utils.cpp
        src/archive/zip_listing_backend.cpp
        src/archive/zip_member_reader.cpp)
else()
    set(KETUPAVIEW_ARCHIVE_BACKEND src/archive/archive_backend_stub.cpp)
endif()
add_library(ketupaview_archive ${KETUPAVIEW_ARCHIVE_BACKEND}
    src/archive/archive_password_session.cpp)
target_include_directories(ketupaview_archive PUBLIC include)
target_link_libraries(ketupaview_archive PUBLIC Qt6::Core ketupaview_core)
if(KETUPAVIEW_ARCHIVES_FOUND)
    target_link_libraries(ketupaview_archive PRIVATE LibArchive::LibArchive)
    target_link_libraries(ketupaview_archive PRIVATE libzip::zip)
endif()

add_library(ketupaview_ui
    src/ui/application_theme.cpp
    src/window/frameless_window_controller.cpp
    src/window/title_bar_button.cpp
    src/window/chrome_style_sheets.cpp
    src/window/window_chrome.cpp
    src/window/viewer_actions.cpp
    src/window/viewer_context_menu.cpp
    src/window/about_dialog.cpp
    src/window/archive_password_dialog.h
    src/platform/file_manager_reveal.cpp
    src/window/media_control_panel.cpp
    src/window/media_control_style.cpp
    src/theme/notification_style.cpp
    src/theme/theme_file.cpp
    src/theme/theme_store.cpp
    src/theme/viewer_theme.cpp
    src/window/toast_notification.cpp
    src/window/loading_indicator.cpp
    src/image/background_task.cpp
    src/image/decoded_image_cache.cpp
    src/image/image_loading_controller.cpp
    src/image/loading_activity.cpp
    src/image/image_prefetcher.cpp
    src/image/image_drop_controller.cpp
    src/image/collection_listing_cache.cpp
    src/image/collection_position_store.cpp
    src/navigation/image_page_sequence_controller.cpp
    src/navigation/archive_open_target.cpp
    src/navigation/collection_catalog.cpp
    src/navigation/collection_navigation_attempt.cpp
    src/navigation/image_navigation_controller.cpp
    src/navigation/slideshow_controller.cpp
    src/image/image_animation.cpp
    src/image/image_collection_state.cpp
    src/image/image_decoder.cpp
    src/image/cancellable_read_device.cpp
    src/image/cancelled_decode_log_filter.cpp
    src/image/image_information_overlay.cpp
    src/image/image_source_catalog.cpp
    src/main_window.cpp
    src/platform/new_instance_launcher.cpp
    src/platform/startup_diagnostics.cpp
    src/window/open_source_dialogs.cpp
    src/window/viewer_command_trace.cpp
    src/window/viewer_dialogs.cpp
    src/window/viewer_settings_store.cpp
    src/window/viewer_text.cpp
    tests/smoke/animation_playback_smoke_tests.cpp
    tests/smoke/archive_navigation_smoke_tests.cpp
    tests/smoke/rar_archive_smoke_tests.cpp
    tests/smoke/preferences_smoke_tests.cpp
    tests/smoke/preferences_dialog_smoke_support.cpp
    tests/smoke/startup_smoke_tests.cpp
    tests/smoke/viewer_behavior_smoke_tests.cpp
    tests/smoke/viewer_canvas_transform_smoke_support.cpp
    src/image/image_canvas.cpp
    src/image/canvas_mouse_mapping.cpp
    src/image/image_warning_overlay.cpp
    src/image/scaled_image_provider.cpp
    src/preferences/preferences_dialog.cpp
    src/preferences/image_processing_page.cpp
    src/preferences/keyboard_bindings_page.cpp
    src/preferences/media_controls_preferences_page.cpp
    src/preferences/mouse_bindings_page.cpp
    src/preferences/os_integration_page.cpp
    src/preferences/preferences_page_navigator.cpp
    src/preferences/slideshow_preferences_page.cpp
    src/preferences/theme_selector.cpp
    src/preferences/wrapped_note.cpp
    src/preferences/video_preferences_page.cpp
    src/preferences/diagnostics_preferences_page.cpp
    src/video/mpv_config_location.cpp
    src/video/mpv_default_config.cpp
    src/video/mpv_input_filter.cpp
    src/video/video_formats.cpp
    src/video/video_playback_controller.cpp
    src/window/video_transport_bar.cpp
    src/window/window_status_display.cpp
    resources/mpv/mpv_defaults.qrc
)
set_target_properties(ketupaview_ui PROPERTIES AUTORCC ON)
target_include_directories(ketupaview_ui PRIVATE src)
target_link_libraries(ketupaview_ui PUBLIC Qt6::Widgets Qt6::Concurrent ketupaview_core ketupaview_archive)
target_link_libraries(ketupaview_ui PRIVATE WebP::webp WebP::webpdemux)
target_compile_definitions(ketupaview_ui PRIVATE KETUPAVIEW_HAS_WEBP=1)
# Embedded video player: libmpv rendered through Qt's OpenGL widget.
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/KetupaViewMpv.cmake")
ketupaview_resolve_mpv_feature(KETUPAVIEW_ENABLE_MPV KETUPAVIEW_REQUIRE_MPV)
if(KETUPAVIEW_MPV_FOUND)
    find_package(Qt6 6.12 REQUIRED COMPONENTS OpenGL OpenGLWidgets)
endif()
# Packagers distinguish compiled video support from shipped runtime libraries.
# Linux installs NO libmpv shared library in the AppImage.
set(KETUPAVIEW_VIDEO_BUILD_INFO "${CMAKE_CURRENT_BINARY_DIR}/ketupaview-video-build.txt")
ketupaview_write_video_build_info("${KETUPAVIEW_VIDEO_BUILD_INFO}"
    "${KETUPAVIEW_ENABLE_MPV}" "${KETUPAVIEW_REQUIRE_MPV}" "${KETUPAVIEW_MPV_FOUND}")
if(KETUPAVIEW_MPV_FOUND)
    target_sources(ketupaview_ui PRIVATE src/video/mpv_library.cpp src/video/mpv_video_widget.cpp
        src/video/mpv_memory_streams.cpp src/video/mpv_diagnostics.cpp
        src/video/opengl_availability.cpp)
    target_link_libraries(ketupaview_ui PRIVATE ketupaview_mpv Qt6::OpenGL Qt6::OpenGLWidgets)
    target_compile_definitions(ketupaview_ui PRIVATE KETUPAVIEW_HAS_MPV=1)
endif()
# The packaged self-check (--video-library-check) is always compiled; without
# libmpv it reports that the build has no video support.
target_sources(ketupaview_ui PRIVATE src/video/video_library_check.cpp
    resources/video_library_check.qrc)
set_property(TARGET ketupaview_ui PROPERTY QT_EXCLUDE_SOURCES_FROM_TRANSLATION
    "tests/smoke/*")
if(WIN32)
    target_sources(ketupaview_ui PRIVATE src/window/windows_snap_controller.cpp)
    target_link_libraries(ketupaview_ui PRIVATE dwmapi shell32 ole32)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_libraries(ketupaview_ui PRIVATE Qt6::DBus)
endif()
if(KETUPAVIEW_BUILD_ARCHIVE_BENCHMARKS AND NOT KETUPAVIEW_ARCHIVES_FOUND)
    message(FATAL_ERROR "KETUPAVIEW_BUILD_ARCHIVE_BENCHMARKS requires libarchive and libzip")
endif()

qt_add_executable(ketupaview WIN32
    src/main.cpp
    resources/icons/ketupaview.qrc
)
set_target_properties(ketupaview PROPERTIES AUTORCC ON)
target_link_libraries(ketupaview PRIVATE ketupaview_ui)
add_dependencies(ketupaview ketupaview_version_metadata)
if(KETUPAVIEW_MPV_DLL)
    # Every executable linking ketupaview_ui shares this output directory.
    add_custom_command(TARGET ketupaview POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${KETUPAVIEW_MPV_DLL}"
            "$<TARGET_FILE_DIR:ketupaview>"
        COMMENT "Copying libmpv next to KetupaView"
        VERBATIM)
endif()

if(WIN32)
    set(KETUPAVIEW_ICON_FILE "${CMAKE_CURRENT_SOURCE_DIR}/resources/icons/windows/ketupaview.ico")
    configure_file(resources/icons/windows/ketupaview.rc.in
        "${CMAKE_CURRENT_BINARY_DIR}/ketupaview-icon.rc" @ONLY)
    target_sources(ketupaview PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/ketupaview-icon.rc")

    get_filename_component(KETUPAVIEW_QT_PREFIX "${Qt6Core_DIR}/../../.." ABSOLUTE)
    find_program(KETUPAVIEW_WINDEPLOYQT
        NAMES windeployqt.exe windeployqt
        HINTS "${KETUPAVIEW_QT_PREFIX}/bin"
    )
    if(NOT KETUPAVIEW_WINDEPLOYQT)
        message(FATAL_ERROR
            "windeployqt was not found under ${KETUPAVIEW_QT_PREFIX}/bin. "
            "The Windows development executable needs Qt runtime deployment to launch from an IDE.")
    endif()
    add_custom_command(TARGET ketupaview POST_BUILD
        COMMAND "${KETUPAVIEW_WINDEPLOYQT}" --no-translations --no-system-dxc-compiler
            "$<TARGET_FILE:ketupaview>"
        COMMENT "Deploying Qt runtime next to KetupaView"
        VERBATIM
    )
endif()

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/KetupaViewImageFormats.cmake")

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    include(GNUInstallDirs)
    set(KETUPAVIEW_FILE_TYPES_CATALOG
        "${CMAKE_CURRENT_SOURCE_DIR}/packaging/integration/file-types.json")
    file(READ "${KETUPAVIEW_FILE_TYPES_CATALOG}" KETUPAVIEW_FILE_TYPES_JSON)
    string(JSON KETUPAVIEW_HANDLER_MIME_COUNT LENGTH "${KETUPAVIEW_FILE_TYPES_JSON}"
        fileHandlerMimeTypes)
    set(KETUPAVIEW_HANDLER_MIME_LIST "")
    if(KETUPAVIEW_HANDLER_MIME_COUNT GREATER 0)
        math(EXPR KETUPAVIEW_HANDLER_MIME_LAST "${KETUPAVIEW_HANDLER_MIME_COUNT} - 1")
        foreach(index RANGE 0 ${KETUPAVIEW_HANDLER_MIME_LAST})
            string(JSON mime GET "${KETUPAVIEW_FILE_TYPES_JSON}" fileHandlerMimeTypes ${index})
            if(index GREATER 0)
                string(APPEND KETUPAVIEW_HANDLER_MIME_LIST ";")
            endif()
            string(APPEND KETUPAVIEW_HANDLER_MIME_LIST "${mime}")
        endforeach()
    endif()
    set(KETUPAVIEW_DESKTOP_MIME_TYPES "${KETUPAVIEW_HANDLER_MIME_LIST}")
    set(KETUPAVIEW_GENERATED_DESKTOP
        "${CMAKE_CURRENT_BINARY_DIR}/generated/ketupaview.desktop")
    get_filename_component(KETUPAVIEW_GENERATED_DESKTOP_DIR
        "${KETUPAVIEW_GENERATED_DESKTOP}" DIRECTORY)
    file(MAKE_DIRECTORY "${KETUPAVIEW_GENERATED_DESKTOP_DIR}")
    configure_file(packaging/linux/ketupaview.desktop.in
        "${KETUPAVIEW_GENERATED_DESKTOP}" @ONLY)
    install(TARGETS ketupaview RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
    install(FILES "${KETUPAVIEW_VERSION_METADATA}"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/ketupaview")
    install(FILES "${KETUPAVIEW_GENERATED_DESKTOP}"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")
    install(DIRECTORY packaging/linux/hicolor/
        DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor")
endif()

enable_testing()
set(KETUPAVIEW_TEST_STATE_DIR "${CMAKE_BINARY_DIR}/test-state")
file(MAKE_DIRECTORY "${KETUPAVIEW_TEST_STATE_DIR}/settings"
                    "${KETUPAVIEW_TEST_STATE_DIR}/config"
                    "${KETUPAVIEW_TEST_STATE_DIR}/cache"
                    "${KETUPAVIEW_TEST_STATE_DIR}/data")
set(KETUPAVIEW_TEST_ENVIRONMENT
    "KETUPAVIEW_TEST_SETTINGS_ROOT=${KETUPAVIEW_TEST_STATE_DIR}/settings"
    "KETUPAVIEW_TEST_LANGUAGE=en"
    "XDG_CONFIG_HOME=${KETUPAVIEW_TEST_STATE_DIR}/config"
    "XDG_CACHE_HOME=${KETUPAVIEW_TEST_STATE_DIR}/cache"
    "XDG_DATA_HOME=${KETUPAVIEW_TEST_STATE_DIR}/data"
    "APPDATA=${KETUPAVIEW_TEST_STATE_DIR}/config"
    "LOCALAPPDATA=${KETUPAVIEW_TEST_STATE_DIR}/cache"
    "KETUPAVIEW_PERF_DISABLE_SCALED_IMAGE_CACHE=0"
)
if(UNIX AND NOT APPLE)
    list(APPEND KETUPAVIEW_TEST_ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()
add_test(NAME ketupaview_widgets_smoke COMMAND ketupaview --smoke-test)
add_test(NAME ketupaview_preferences_smoke COMMAND ketupaview --preferences-smoke-test)
add_test(NAME ketupaview_viewer_smoke COMMAND ketupaview --viewer-smoke-test)
add_executable(ketupaview_startup_integration_tests tests/startup_integration_tests.cpp)
target_link_libraries(ketupaview_startup_integration_tests PRIVATE Qt6::Gui)
add_test(NAME ketupaview_startup_integration_tests
    COMMAND ketupaview_startup_integration_tests $<TARGET_FILE:ketupaview>)
add_executable(ketupaview_logging_integration_tests tests/logging_integration_tests.cpp)
target_link_libraries(ketupaview_logging_integration_tests PRIVATE Qt6::Gui)
add_test(NAME ketupaview_logging_integration_tests
    COMMAND ketupaview_logging_integration_tests $<TARGET_FILE:ketupaview>
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/video_clip.mp4"
        $<BOOL:${KETUPAVIEW_MPV_FOUND}>)
add_executable(ketupaview_image_format_tests tests/image_format_tests.cpp)
target_include_directories(ketupaview_image_format_tests PRIVATE src)
target_link_libraries(ketupaview_image_format_tests PRIVATE ketupaview_ui)
add_test(NAME ketupaview_image_format_tests COMMAND ketupaview_image_format_tests)
# Small upstream KDE HEIC test image: exercise the decoder, not merely plugin discovery.
configure_file(tests/fixtures/rgb.heic "${CMAKE_CURRENT_BINARY_DIR}/rgb.heic" COPYONLY)
add_dependencies(ketupaview_image_format_tests ketupaview_image_format_plugins)
set(_ketupaview_image_test_environment
    "KETUPAVIEW_TEST_PLUGIN_ROOT=set:${CMAKE_BINARY_DIR}"
    "QT_PLUGIN_PATH=path_list_prepend:${CMAKE_BINARY_DIR}"
    "PATH=path_list_prepend:${CMAKE_BINARY_DIR}"
    "PATH=path_list_prepend:${KETUPAVIEW_KF_INSTALL_PREFIX}/bin"
    "LD_LIBRARY_PATH=path_list_prepend:${KETUPAVIEW_KF_INSTALL_PREFIX}/lib")
if(KETUPAVIEW_DEPENDENCY_PROVIDER STREQUAL "PREFIX")
    list(APPEND _ketupaview_image_test_environment
        "PATH=path_list_prepend:${KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX}/bin"
        "LD_LIBRARY_PATH=path_list_prepend:${KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX}/lib")
endif()
set_tests_properties(ketupaview_image_format_tests PROPERTIES
    ENVIRONMENT_MODIFICATION "${_ketupaview_image_test_environment}")
if(CMAKE_CONFIGURATION_TYPES)
    add_custom_command(TARGET ketupaview_image_format_tests POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/still.webp"
            "$<TARGET_FILE_DIR:ketupaview_image_format_tests>/still.webp"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/rgb.heic"
            "$<TARGET_FILE_DIR:ketupaview_image_format_tests>/rgb.heic"
        VERBATIM
    )
endif()
add_executable(ketupaview_core_tests tests/core_tests.cpp)
target_link_libraries(ketupaview_core_tests PRIVATE ketupaview_core)
add_test(NAME ketupaview_core_tests COMMAND ketupaview_core_tests)
add_executable(ketupaview_os_integration_tests
    tests/os_integration_tests.cpp
    resources/icons/ketupaview.qrc)
target_include_directories(ketupaview_os_integration_tests PRIVATE src)
set_target_properties(ketupaview_os_integration_tests PROPERTIES AUTORCC ON)
target_link_libraries(ketupaview_os_integration_tests PRIVATE ketupaview_core)
add_test(NAME ketupaview_os_integration_tests COMMAND ketupaview_os_integration_tests)
add_executable(ketupaview_collection_navigation_tests tests/collection_navigation_tests.cpp)
target_include_directories(ketupaview_collection_navigation_tests PRIVATE src)
target_link_libraries(ketupaview_collection_navigation_tests PRIVATE ketupaview_ui)
add_test(NAME ketupaview_collection_navigation_tests COMMAND ketupaview_collection_navigation_tests)
add_executable(ketupaview_image_loading_generation_tests
    tests/image_loading_generation_tests.cpp)
target_include_directories(ketupaview_image_loading_generation_tests PRIVATE src)
target_link_libraries(ketupaview_image_loading_generation_tests PRIVATE ketupaview_ui)
add_test(NAME ketupaview_image_loading_generation_tests
    COMMAND ketupaview_image_loading_generation_tests)
add_executable(ketupaview_navigation_trace_tests tests/navigation_trace_tests.cpp)
target_include_directories(ketupaview_navigation_trace_tests PRIVATE src)
target_link_libraries(ketupaview_navigation_trace_tests PRIVATE ketupaview_ui)
add_test(NAME ketupaview_navigation_trace_tests COMMAND ketupaview_navigation_trace_tests)
add_executable(ketupaview_navigation_trace_overhead_benchmark
    tests/navigation_trace_overhead_benchmark.cpp)
target_include_directories(ketupaview_navigation_trace_overhead_benchmark PRIVATE src)
target_link_libraries(ketupaview_navigation_trace_overhead_benchmark PRIVATE ketupaview_ui)
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
    add_test(NAME ketupaview_version_metadata_tests
        COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/version_metadata_tests.py"
            --cmake "${CMAKE_COMMAND}"
            --module "${CMAKE_CURRENT_SOURCE_DIR}/cmake/KetupaViewVersion.cmake"
            --work-dir "${CMAKE_CURRENT_BINARY_DIR}/version-metadata-tests")
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        add_test(NAME ketupaview_os_integration_metadata_tests
            COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/scripts/check-os-integration-metadata.py"
                "${CMAKE_CURRENT_SOURCE_DIR}/packaging/integration/file-types.json"
                "${KETUPAVIEW_GENERATED_DESKTOP}"
                --appimage-desktop "${CMAKE_CURRENT_SOURCE_DIR}/packaging/linux/ketupaview.desktop"
                --installer "${CMAKE_CURRENT_SOURCE_DIR}/packaging/windows/inno/ketupaview.iss")
        find_program(KETUPAVIEW_DESKTOP_FILE_VALIDATE desktop-file-validate)
        if(KETUPAVIEW_DESKTOP_FILE_VALIDATE)
            add_test(NAME ketupaview_desktop_file_validate
                COMMAND "${KETUPAVIEW_DESKTOP_FILE_VALIDATE}"
                    "${KETUPAVIEW_GENERATED_DESKTOP}")
        endif()
    endif()
    add_test(NAME ketupaview_navigation_trace_summarizer_tests
        COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/navigation_trace_summarizer_tests.py"
            "${CMAKE_CURRENT_SOURCE_DIR}/tools/summarize_navigation_trace.py")
    add_test(NAME ketupaview_translation_catalog_tests
        COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/scripts/check-translations.py"
            "${CMAKE_CURRENT_SOURCE_DIR}/translations")
    set_tests_properties(ketupaview_translation_catalog_tests PROPERTIES
        ENVIRONMENT "${KETUPAVIEW_TEST_ENVIRONMENT}")
endif()
add_executable(ketupaview_preferences_tests tests/preferences_tests.cpp)
target_link_libraries(ketupaview_preferences_tests PRIVATE ketupaview_core)
add_test(NAME ketupaview_preferences_tests COMMAND ketupaview_preferences_tests)
add_executable(ketupaview_logging_tests tests/logging_tests.cpp
    src/image/cancelled_decode_log_filter.cpp)
target_include_directories(ketupaview_logging_tests PRIVATE src)
target_link_libraries(ketupaview_logging_tests PRIVATE ketupaview_core)
add_test(NAME ketupaview_logging_tests COMMAND ketupaview_logging_tests)
add_executable(ketupaview_i18n_tests
    tests/i18n_tests.cpp
    resources/icons/ketupaview.qrc)
target_include_directories(ketupaview_i18n_tests PRIVATE src)
set_target_properties(ketupaview_i18n_tests PROPERTIES AUTORCC ON)
list(JOIN KETUPAVIEW_TRANSLATED_LANGUAGES "," _ketupaview_translated_languages_csv)
target_compile_definitions(ketupaview_i18n_tests PRIVATE
    KETUPAVIEW_TRANSLATED_LANGUAGES="${_ketupaview_translated_languages_csv}")
target_link_libraries(ketupaview_i18n_tests PRIVATE ketupaview_ui)
add_test(NAME ketupaview_i18n_tests COMMAND ketupaview_i18n_tests)
add_executable(ketupaview_preferences_dialog_tests
    tests/preferences_dialog_tests.cpp
    src/preferences/preferences_dialog.cpp
    src/preferences/image_processing_page.cpp
    src/preferences/keyboard_bindings_page.cpp
    src/preferences/media_controls_preferences_page.cpp
    src/preferences/mouse_bindings_page.cpp
    src/preferences/os_integration_page.cpp
    src/preferences/preferences_page_navigator.cpp
    src/preferences/slideshow_preferences_page.cpp
    src/preferences/theme_selector.cpp
    src/preferences/wrapped_note.cpp
    src/preferences/video_preferences_page.cpp
    src/preferences/diagnostics_preferences_page.cpp
    src/video/mpv_config_location.cpp
    src/video/video_formats.cpp
    src/theme/theme_file.cpp
    src/theme/viewer_theme.cpp
    src/ui/application_theme.cpp
)
target_include_directories(ketupaview_preferences_dialog_tests PRIVATE src)
target_link_libraries(ketupaview_preferences_dialog_tests PRIVATE Qt6::Widgets ketupaview_core)
add_test(NAME ketupaview_preferences_dialog_tests COMMAND ketupaview_preferences_dialog_tests)
add_executable(ketupaview_preferences_theme_parity_tests
    tests/preferences_dialog_theme_parity_tests.cpp
    tests/preferences_dialog_theme_diagnostics.cpp
    src/preferences/preferences_dialog.cpp
    src/preferences/image_processing_page.cpp
    src/preferences/keyboard_bindings_page.cpp
    src/preferences/media_controls_preferences_page.cpp
    src/preferences/mouse_bindings_page.cpp
    src/preferences/os_integration_page.cpp
    src/preferences/preferences_page_navigator.cpp
    src/preferences/slideshow_preferences_page.cpp
    src/preferences/theme_selector.cpp
    src/preferences/wrapped_note.cpp
    src/preferences/video_preferences_page.cpp
    src/preferences/diagnostics_preferences_page.cpp
    src/video/mpv_config_location.cpp
    src/video/video_formats.cpp
    src/theme/theme_file.cpp
    src/theme/viewer_theme.cpp
    src/ui/application_theme.cpp
)
target_include_directories(ketupaview_preferences_theme_parity_tests PRIVATE src)
target_link_libraries(ketupaview_preferences_theme_parity_tests PRIVATE Qt6::Widgets ketupaview_core)
if(KETUPAVIEW_MPV_FOUND)
    # The Video page reports playback as available, matching the application.
    target_compile_definitions(ketupaview_preferences_dialog_tests PRIVATE KETUPAVIEW_HAS_MPV=1)
    target_compile_definitions(ketupaview_preferences_theme_parity_tests PRIVATE KETUPAVIEW_HAS_MPV=1)
endif()
add_test(NAME ketupaview_preferences_theme_parity_tests
    COMMAND ketupaview_preferences_theme_parity_tests)

qt_add_translations(
    TARGETS ketupaview ketupaview_i18n_tests
    SOURCE_TARGETS ketupaview ketupaview_core ketupaview_archive ketupaview_ui
    TS_FILE_BASE ketupaview
    TS_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/translations"
    LUPDATE_OPTIONS -no-obsolete
    MERGE_QT_TRANSLATIONS
)
add_executable(ketupaview_theme_tests tests/theme_tests.cpp)
target_include_directories(ketupaview_theme_tests PRIVATE src)
target_link_libraries(ketupaview_theme_tests PRIVATE ketupaview_ui)
add_test(NAME ketupaview_theme_tests COMMAND ketupaview_theme_tests)
set_tests_properties(ketupaview_theme_tests PROPERTIES
    ENVIRONMENT "${KETUPAVIEW_TEST_ENVIRONMENT}")
add_executable(ketupaview_window_helpers_tests tests/window_helpers_tests.cpp)
target_include_directories(ketupaview_window_helpers_tests PRIVATE src)
target_link_libraries(ketupaview_window_helpers_tests PRIVATE ketupaview_ui)
add_test(NAME ketupaview_window_helpers_tests COMMAND ketupaview_window_helpers_tests)
set_tests_properties(ketupaview_window_helpers_tests PROPERTIES
    ENVIRONMENT "${KETUPAVIEW_TEST_ENVIRONMENT}")
add_executable(ketupaview_video_input_tests tests/video_input_tests.cpp)
target_include_directories(ketupaview_video_input_tests PRIVATE src)
target_link_libraries(ketupaview_video_input_tests PRIVATE ketupaview_ui)
add_test(NAME ketupaview_video_input_tests COMMAND ketupaview_video_input_tests)
set_tests_properties(ketupaview_video_input_tests PROPERTIES
    ENVIRONMENT "${KETUPAVIEW_TEST_ENVIRONMENT}")
add_executable(ketupaview_video_transport_tests tests/video_transport_tests.cpp)
target_include_directories(ketupaview_video_transport_tests PRIVATE src)
target_link_libraries(ketupaview_video_transport_tests PRIVATE ketupaview_ui)
add_test(NAME ketupaview_video_transport_tests COMMAND ketupaview_video_transport_tests)
set_tests_properties(ketupaview_video_transport_tests PROPERTIES
    ENVIRONMENT "${KETUPAVIEW_TEST_ENVIRONMENT}")
if(KETUPAVIEW_MPV_FOUND)
    # Needs a real OpenGL display, so it is a manual check, not a CTest test.
    add_executable(ketupaview_video_library_tests tests/video_library_tests.cpp)
    target_include_directories(ketupaview_video_library_tests PRIVATE src)
    target_link_libraries(ketupaview_video_library_tests PRIVATE ketupaview_ui ketupaview_mpv)
    add_test(NAME ketupaview_video_library_tests COMMAND ketupaview_video_library_tests)
    set_tests_properties(ketupaview_video_library_tests PROPERTIES
        ENVIRONMENT "${KETUPAVIEW_TEST_ENVIRONMENT}")
    add_executable(ketupaview_video_diagnostics_tests tests/video_diagnostics_tests.cpp)
    target_include_directories(ketupaview_video_diagnostics_tests PRIVATE src)
    target_link_libraries(ketupaview_video_diagnostics_tests PRIVATE ketupaview_ui ketupaview_mpv
        Qt6::OpenGLWidgets)
    add_test(NAME ketupaview_video_diagnostics_tests COMMAND ketupaview_video_diagnostics_tests)
    set_tests_properties(ketupaview_video_diagnostics_tests PROPERTIES
        ENVIRONMENT "${KETUPAVIEW_TEST_ENVIRONMENT}")
    add_executable(ketupaview_video_playback_check tests/video_playback_check.cpp)
    target_include_directories(ketupaview_video_playback_check PRIVATE src)
    target_link_libraries(ketupaview_video_playback_check PRIVATE ketupaview_ui Qt6::OpenGLWidgets)
    # Skipped (77) without an OpenGL display, e.g. offscreen; run it in a
    # desktop session (the Windows VM's --gui mode) for real coverage.
    add_test(NAME ketupaview_video_playback_check
        COMMAND ketupaview_video_playback_check
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/video_clip.mp4")
    set_tests_properties(ketupaview_video_playback_check PROPERTIES
        ENVIRONMENT "${KETUPAVIEW_TEST_ENVIRONMENT}" SKIP_RETURN_CODE 77)
endif()
# Packaged video self-check (ketupaview --video-library-check); see
# src/video/video_library_check.h for the exit codes checked here.
set(KETUPAVIEW_VIDEO_FIXTURE "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/video_clip.mp4")
set(KETUPAVIEW_EXPECT_EXIT "${CMAKE_CURRENT_SOURCE_DIR}/tests/cmake/expect_exit_code.cmake")
add_test(NAME ketupaview_video_check_usage
    COMMAND "${CMAKE_COMMAND}" -DEXPECTED=2 -P "${KETUPAVIEW_EXPECT_EXIT}" --
        $<TARGET_FILE:ketupaview> --video-library-check
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/no-such-video.mp4")
if(KETUPAVIEW_MPV_FOUND AND WIN32)
    add_test(NAME ketupaview_video_check
        COMMAND ketupaview --video-library-check "${KETUPAVIEW_VIDEO_FIXTURE}")
    # The codecs a video-enabled package must decode (tests/fixtures/README.md).
    foreach(clip hevc_aac.mkv vp9_opus.webm av1_opus.mp4)
        string(REGEX REPLACE "\\.[a-z0-9]+$" "" clip_name "${clip}")
        add_test(NAME ketupaview_video_check_formats_${clip_name}
            COMMAND ketupaview --video-library-check
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/video_clip_${clip}")
    endforeach()
    add_test(NAME ketupaview_video_check_rejects_non_video
        COMMAND "${CMAKE_COMMAND}" -DEXPECTED=9 -P "${KETUPAVIEW_EXPECT_EXIT}" --
            $<TARGET_FILE:ketupaview> --video-library-check
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/README.md")
    # The Windows build tree contains the verified prebuilt DLL.
    add_test(NAME ketupaview_video_check_bundled
        COMMAND ketupaview --video-library-check "${KETUPAVIEW_VIDEO_FIXTURE}"
            --require-bundled-mpv)
elseif(KETUPAVIEW_MPV_FOUND AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # No bundled libmpv is allowed on Linux. The host library is optional;
    # it is tested separately inside a supported distro with libmpv2 installed.
    add_test(NAME ketupaview_video_check_no_system_fallback
        COMMAND "${CMAKE_COMMAND}" -DEXPECTED=4 -P "${KETUPAVIEW_EXPECT_EXIT}" --
            $<TARGET_FILE:ketupaview> --video-library-check "${KETUPAVIEW_VIDEO_FIXTURE}"
            --require-bundled-mpv)
else()
    add_test(NAME ketupaview_video_check_without_mpv
        COMMAND "${CMAKE_COMMAND}" -DEXPECTED=3 -P "${KETUPAVIEW_EXPECT_EXIT}" --
            $<TARGET_FILE:ketupaview> --video-library-check "${KETUPAVIEW_VIDEO_FIXTURE}")
endif()
if(WIN32)
    # Pruning and package rules for libmpv-2.dll; needs the Visual Studio
    # developer environment (cl, lib, dumpbin) that the packager also needs.
    add_test(NAME ketupaview_windows_video_package_tests
        COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass -File
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/packaging/windows_video_package_tests.ps1"
            -WorkDirectory "${CMAKE_CURRENT_BINARY_DIR}/test-state/windows-video-package")
endif()
add_test(NAME ketupaview_mpv_feature_tests
    COMMAND "${CMAKE_COMMAND}" "-DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}"
        "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/test-state" "-DGENERATOR=${CMAKE_GENERATOR}"
        "-DMAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/cmake/mpv_feature_tests.cmake")
add_executable(ketupaview_fast_navigation_tests tests/fast_navigation_tests.cpp)
target_include_directories(ketupaview_fast_navigation_tests PRIVATE src)
target_link_libraries(ketupaview_fast_navigation_tests PRIVATE ketupaview_ui)
add_test(NAME ketupaview_fast_navigation_tests COMMAND ketupaview_fast_navigation_tests)
set_tests_properties(ketupaview_fast_navigation_tests PROPERTIES
    ENVIRONMENT "${KETUPAVIEW_TEST_ENVIRONMENT}")
add_executable(ketupaview_loading_indicator_tests tests/loading_indicator_tests.cpp)
target_include_directories(ketupaview_loading_indicator_tests PRIVATE src)
target_link_libraries(ketupaview_loading_indicator_tests PRIVATE ketupaview_ui)
add_test(NAME ketupaview_loading_indicator_tests COMMAND ketupaview_loading_indicator_tests)
set_tests_properties(ketupaview_loading_indicator_tests PROPERTIES
    ENVIRONMENT "${KETUPAVIEW_TEST_ENVIRONMENT}")
add_executable(ketupaview_title_bar_button_tests tests/title_bar_button_tests.cpp)
target_include_directories(ketupaview_title_bar_button_tests PRIVATE src)
target_link_libraries(ketupaview_title_bar_button_tests PRIVATE ketupaview_ui)
add_test(NAME ketupaview_title_bar_button_tests COMMAND ketupaview_title_bar_button_tests)
add_executable(ketupaview_image_canvas_tests
    tests/image_canvas_tests.cpp
    src/ui/application_theme.cpp
    src/image/image_animation.cpp
    src/image/image_canvas.cpp
    src/image/canvas_mouse_mapping.cpp
    src/image/image_information_overlay.cpp
    src/image/image_warning_overlay.cpp
    src/image/scaled_image_provider.cpp
)
target_include_directories(ketupaview_image_canvas_tests PRIVATE src)
target_link_libraries(ketupaview_image_canvas_tests PRIVATE Qt6::Widgets ketupaview_core)
add_test(NAME ketupaview_image_canvas_tests COMMAND ketupaview_image_canvas_tests)
add_test(NAME ketupaview_image_canvas_hidpi_tests
    COMMAND ketupaview_image_canvas_tests --hidpi)
set_tests_properties(ketupaview_image_canvas_hidpi_tests PROPERTIES
    ENVIRONMENT "${KETUPAVIEW_TEST_ENVIRONMENT};QT_SCALE_FACTOR=2")
if(KETUPAVIEW_ARCHIVES_FOUND)
    add_executable(ketupaview_archive_tests
        tests/archive_tests.cpp
        tests/archive_test_fixtures.cpp)
    target_include_directories(ketupaview_archive_tests PRIVATE src)
    target_link_libraries(ketupaview_archive_tests PRIVATE
        Qt6::Widgets ketupaview_ui LibArchive::LibArchive libzip::zip)
    target_link_libraries(ketupaview_archive_tests PRIVATE WebP::webp WebP::libwebpmux)
    target_compile_definitions(ketupaview_archive_tests PRIVATE KETUPAVIEW_HAS_WEBP=1)
    configure_file(tests/fixtures/test_read_format_rar.rar
        ${CMAKE_CURRENT_BINARY_DIR}/test_read_format_rar.rar COPYONLY)
    foreach(_rar_fixture rar3_images.rar rar5_images.rar rar5_solid_images.rar
                         cbr_navigation.cbr rar5_encrypted.rar rar5_media.cbr
                         rar5_many_headers.rar)
        configure_file(tests/fixtures/${_rar_fixture}
            ${CMAKE_CURRENT_BINARY_DIR}/${_rar_fixture} COPYONLY)
    endforeach()
    configure_file(tests/fixtures/animated.webp
        ${CMAKE_CURRENT_BINARY_DIR}/animated.webp COPYONLY)
    configure_file(tests/fixtures/still.webp
        ${CMAKE_CURRENT_BINARY_DIR}/still.webp COPYONLY)
    configure_file(tests/fixtures/animated.gif
        ${CMAKE_CURRENT_BINARY_DIR}/animated.gif COPYONLY)
    add_test(NAME ketupaview_archive_tests COMMAND ketupaview_archive_tests)
    add_executable(ketupaview_rar_archive_tests tests/rar_archive_tests.cpp)
    target_include_directories(ketupaview_rar_archive_tests PRIVATE src)
    target_link_libraries(ketupaview_rar_archive_tests PRIVATE
        Qt6::Widgets ketupaview_ui LibArchive::LibArchive libzip::zip)
    add_test(NAME ketupaview_rar_archive_tests COMMAND ketupaview_rar_archive_tests)
    add_executable(ketupaview_navigation_performance_benchmark
        tests/navigation_performance_benchmark.cpp)
    target_include_directories(ketupaview_navigation_performance_benchmark PRIVATE src)
    target_link_libraries(ketupaview_navigation_performance_benchmark
        PRIVATE ketupaview_ui LibArchive::LibArchive)
    if(KETUPAVIEW_BUILD_ARCHIVE_BENCHMARKS)
        add_executable(ketupaview_archive_listing_benchmark
            tests/archive_listing_benchmark.cpp)
        target_include_directories(ketupaview_archive_listing_benchmark PRIVATE src)
        target_link_libraries(ketupaview_archive_listing_benchmark
            PRIVATE ketupaview_archive LibArchive::LibArchive)
        add_executable(ketupaview_archive_member_read_benchmark
            tests/archive_member_read_benchmark.cpp)
        target_include_directories(ketupaview_archive_member_read_benchmark PRIVATE src)
        target_link_libraries(ketupaview_archive_member_read_benchmark
            PRIVATE Qt6::Widgets ketupaview_archive ketupaview_core libzip::zip)
        add_executable(ketupaview_archive_member_reuse_benchmark
            tests/archive_member_reuse_benchmark.cpp)
        target_include_directories(ketupaview_archive_member_reuse_benchmark PRIVATE src)
        target_link_libraries(ketupaview_archive_member_reuse_benchmark
            PRIVATE Qt6::Core ketupaview_archive libzip::zip)
    endif()
    if(CMAKE_CONFIGURATION_TYPES)
        add_custom_command(TARGET ketupaview_archive_tests POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/test_read_format_rar.rar"
                "$<TARGET_FILE_DIR:ketupaview_archive_tests>/test_read_format_rar.rar"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/still.webp"
                "$<TARGET_FILE_DIR:ketupaview_archive_tests>/still.webp"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/animated.webp"
                "$<TARGET_FILE_DIR:ketupaview_archive_tests>/animated.webp"
            VERBATIM
        )
        add_custom_command(TARGET ketupaview_rar_archive_tests POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/rar3_images.rar"
                "$<TARGET_FILE_DIR:ketupaview_rar_archive_tests>/rar3_images.rar"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/rar5_images.rar"
                "$<TARGET_FILE_DIR:ketupaview_rar_archive_tests>/rar5_images.rar"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/rar5_solid_images.rar"
                "$<TARGET_FILE_DIR:ketupaview_rar_archive_tests>/rar5_solid_images.rar"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/cbr_navigation.cbr"
                "$<TARGET_FILE_DIR:ketupaview_rar_archive_tests>/cbr_navigation.cbr"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/rar5_encrypted.rar"
                "$<TARGET_FILE_DIR:ketupaview_rar_archive_tests>/rar5_encrypted.rar"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/rar5_many_headers.rar"
                "$<TARGET_FILE_DIR:ketupaview_rar_archive_tests>/rar5_many_headers.rar"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/rar5_media.cbr"
                "$<TARGET_FILE_DIR:ketupaview_rar_archive_tests>/rar5_media.cbr"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/rar5_many_headers.rar"
                "$<TARGET_FILE_DIR:ketupaview_rar_archive_tests>/rar5_many_headers.rar"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/animated.gif"
                "$<TARGET_FILE_DIR:ketupaview_rar_archive_tests>/animated.gif"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/animated.webp"
                "$<TARGET_FILE_DIR:ketupaview_rar_archive_tests>/animated.webp"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/still.webp"
                "$<TARGET_FILE_DIR:ketupaview_rar_archive_tests>/still.webp"
            VERBATIM
        )
    endif()
endif()

if(UNIX AND NOT APPLE)
    set_tests_properties(ketupaview_widgets_smoke ketupaview_preferences_smoke ketupaview_viewer_smoke
        ketupaview_preferences_dialog_tests ketupaview_image_canvas_tests ketupaview_image_format_tests
        ketupaview_startup_integration_tests ketupaview_i18n_tests PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    )
    if(KETUPAVIEW_ARCHIVES_FOUND)
        set_tests_properties(ketupaview_archive_tests ketupaview_rar_archive_tests PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
        )
    endif()
    set_tests_properties(ketupaview_title_bar_button_tests PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    )
    set_tests_properties(ketupaview_collection_navigation_tests PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    )
endif()
set_tests_properties(
    ketupaview_widgets_smoke ketupaview_preferences_smoke ketupaview_viewer_smoke
    ketupaview_startup_integration_tests ketupaview_image_format_tests
    ketupaview_core_tests ketupaview_collection_navigation_tests
    ketupaview_os_integration_tests
    ketupaview_image_loading_generation_tests
    ketupaview_navigation_trace_tests
    ketupaview_preferences_tests ketupaview_preferences_dialog_tests ketupaview_i18n_tests
    ketupaview_preferences_theme_parity_tests ketupaview_title_bar_button_tests
    ketupaview_image_canvas_tests ketupaview_logging_tests
    ketupaview_logging_integration_tests
    PROPERTIES ENVIRONMENT "${KETUPAVIEW_TEST_ENVIRONMENT}"
)
if(KETUPAVIEW_ARCHIVES_FOUND)
    set_tests_properties(ketupaview_archive_tests ketupaview_rar_archive_tests PROPERTIES
        ENVIRONMENT "${KETUPAVIEW_TEST_ENVIRONMENT}")
endif()
