# Test executables, the smoke-test scenarios and CTest registration.
# Included from the top-level CMakeLists.txt after the application targets;
# paths are relative to the top-level source directory.

enable_testing()

# The smoke-test scenarios (MainWindowSmokeTests) beyond the viewer one the
# application keeps. Test code: not translated.
add_library(ketupaview_smoke STATIC
    tests/smoke/animation_playback_smoke_tests.cpp
    tests/smoke/archive_navigation_smoke_tests.cpp
    tests/smoke/loading_state_smoke_tests.cpp
    tests/smoke/rar_archive_smoke_tests.cpp
    tests/smoke/preferences_smoke_tests.cpp
    tests/smoke/preferences_dialog_smoke_support.cpp
    tests/smoke/startup_smoke_tests.cpp
    tests/smoke/thumbnail_overview_smoke_tests.cpp
)
target_link_libraries(ketupaview_smoke PUBLIC ketupaview_viewer_smoke)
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
# The smoke scenarios run from their own executable, against the same
# production code; the shipped executable keeps only the diagnostics CI runs
# on packages (--startup-smoke-test, --viewer-smoke-test).
qt_add_executable(ketupaview_smoke_tests
    tests/smoke/main.cpp
    resources/icons/ketupaview.qrc
)
set_target_properties(ketupaview_smoke_tests PROPERTIES AUTORCC ON)
target_link_libraries(ketupaview_smoke_tests PRIVATE ketupaview_smoke)
if(KETUPAVIEW_ENABLE_VIDEO)
    add_dependencies(ketupaview_smoke_tests ketupaview_video)
endif()
add_test(NAME ketupaview_widgets_smoke COMMAND ketupaview_smoke_tests --smoke-test)
add_test(NAME ketupaview_preferences_smoke COMMAND ketupaview_smoke_tests --preferences-smoke-test)
add_test(NAME ketupaview_loading_state_smoke COMMAND ketupaview_smoke_tests --loading-state-smoke-test)
add_test(NAME ketupaview_viewer_smoke COMMAND ketupaview --viewer-smoke-test)
add_executable(ketupaview_startup_integration_tests tests/core/startup_integration_tests.cpp)
target_link_libraries(ketupaview_startup_integration_tests PRIVATE Qt6::Gui)
add_test(NAME ketupaview_startup_integration_tests
    COMMAND ketupaview_startup_integration_tests $<TARGET_FILE:ketupaview>)
add_executable(ketupaview_logging_integration_tests tests/core/logging_integration_tests.cpp)
target_link_libraries(ketupaview_logging_integration_tests PRIVATE Qt6::Gui)
add_test(NAME ketupaview_logging_integration_tests
    COMMAND ketupaview_logging_integration_tests $<TARGET_FILE:ketupaview>
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/video_clip.mp4"
        $<BOOL:${KETUPAVIEW_ENABLE_VIDEO}>)
add_executable(ketupaview_image_format_tests tests/image/image_format_tests.cpp)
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
if(KETUPAVIEW_USE_RUNTIME_IMAGEFORMATS)
    # No plugins are copied next to the test: keep Qt's own plugin paths
    # (runtime, QT_PLUGIN_PATH) instead of replacing them with the build tree.
    list(APPEND _ketupaview_image_test_environment
        "KETUPAVIEW_TEST_USE_RUNTIME_PLUGINS=set:1")
endif()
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
add_executable(ketupaview_core_tests tests/core/core_tests.cpp)
target_link_libraries(ketupaview_core_tests PRIVATE ketupaview_core)
add_test(NAME ketupaview_core_tests COMMAND ketupaview_core_tests)
add_executable(ketupaview_os_integration_tests
    tests/platform/os_integration_tests.cpp
    resources/icons/ketupaview.qrc)
target_include_directories(ketupaview_os_integration_tests PRIVATE src)
set_target_properties(ketupaview_os_integration_tests PROPERTIES AUTORCC ON)
target_link_libraries(ketupaview_os_integration_tests PRIVATE ketupaview_core)
add_test(NAME ketupaview_os_integration_tests COMMAND ketupaview_os_integration_tests)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # Nemo actions and Caja scripts in temporary XDG roots. With Python, the
    # generated Exec lines are also read through GLib (skipped without
    # PyGObject); the scripts run under /bin/sh.
    add_executable(ketupaview_file_manager_actions_tests
        tests/platform/file_manager_actions_tests.cpp
        resources/icons/ketupaview.qrc)
    target_include_directories(ketupaview_file_manager_actions_tests PRIVATE src)
    set_target_properties(ketupaview_file_manager_actions_tests PROPERTIES AUTORCC ON)
    target_link_libraries(ketupaview_file_manager_actions_tests PRIVATE ketupaview_core)
    find_package(Python3 COMPONENTS Interpreter QUIET)
    set(_ketupaview_key_file_checker "")
    if(Python3_Interpreter_FOUND)
        set(_ketupaview_key_file_checker "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/platform/key_file_exec_check.py")
    endif()
    add_test(NAME ketupaview_file_manager_actions_tests
        COMMAND ketupaview_file_manager_actions_tests ${_ketupaview_key_file_checker})
    # Full-text snapshots of the Dolphin, Nemo and AppImage key files.
    add_executable(ketupaview_linux_key_files_tests
        tests/platform/linux_key_files_tests.cpp
        resources/icons/ketupaview.qrc)
    target_include_directories(ketupaview_linux_key_files_tests PRIVATE src)
    set_target_properties(ketupaview_linux_key_files_tests PROPERTIES AUTORCC ON)
    target_link_libraries(ketupaview_linux_key_files_tests PRIVATE ketupaview_core)
    add_test(NAME ketupaview_linux_key_files_tests
        COMMAND ketupaview_linux_key_files_tests ${_ketupaview_key_file_checker})
    # KeyFileWriter: exact output, misuse, and a round trip through GLib
    # (Python checker, skipped without PyGObject) and KConfig (kreadconfig6,
    # skipped when not installed).
    add_executable(ketupaview_key_file_writer_tests tests/platform/key_file_writer_tests.cpp)
    target_include_directories(ketupaview_key_file_writer_tests PRIVATE src)
    target_link_libraries(ketupaview_key_file_writer_tests PRIVATE ketupaview_core)
    set(_ketupaview_round_trip_checker "")
    if(Python3_Interpreter_FOUND)
        set(_ketupaview_round_trip_checker "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/platform/key_file_roundtrip_check.py")
    endif()
    add_test(NAME ketupaview_key_file_writer_tests
        COMMAND ketupaview_key_file_writer_tests ${_ketupaview_round_trip_checker})
    # Embeds the catalogs, for the translated Name[lang]= lines.
    list(APPEND KETUPAVIEW_TRANSLATED_TEST_TARGETS ketupaview_linux_key_files_tests)
endif()
# The Windows registration components: owner identity everywhere; on
# Windows the Explorer verbs and portable Open With registration against an
# isolated registry file.
add_executable(ketupaview_windows_registration_tests tests/platform/windows_registration_tests.cpp)
target_include_directories(ketupaview_windows_registration_tests PRIVATE src)
target_link_libraries(ketupaview_windows_registration_tests PRIVATE ketupaview_core)
add_test(NAME ketupaview_windows_registration_tests
    COMMAND ketupaview_windows_registration_tests)
# The background runner with isolated options on both platforms (on Windows,
# the registry redirect must reach the worker thread).
add_executable(ketupaview_integration_task_runner_tests
    tests/platform/integration_task_runner_tests.cpp
    resources/icons/ketupaview.qrc)
target_include_directories(ketupaview_integration_task_runner_tests PRIVATE src)
set_target_properties(ketupaview_integration_task_runner_tests PROPERTIES AUTORCC ON)
target_link_libraries(ketupaview_integration_task_runner_tests PRIVATE ketupaview_core)
add_test(NAME ketupaview_integration_task_runner_tests
    COMMAND ketupaview_integration_task_runner_tests)
add_executable(ketupaview_document_portal_path_tests tests/platform/document_portal_path_tests.cpp)
target_include_directories(ketupaview_document_portal_path_tests PRIVATE src)
target_link_libraries(ketupaview_document_portal_path_tests PRIVATE ketupaview_ui)
add_test(NAME ketupaview_document_portal_path_tests COMMAND ketupaview_document_portal_path_tests)
# The self-updater: release logic without network, then transfers against
# local loopback servers (127.0.0.1 and 127.0.0.2) and the AppImage swap.
add_executable(ketupaview_update_release_tests tests/update/update_release_tests.cpp)
target_include_directories(ketupaview_update_release_tests PRIVATE src)
target_link_libraries(ketupaview_update_release_tests PRIVATE ketupaview_ui)
add_test(NAME ketupaview_update_release_tests COMMAND ketupaview_update_release_tests)
add_executable(ketupaview_update_transfer_tests tests/update/update_transfer_tests.cpp)
target_include_directories(ketupaview_update_transfer_tests PRIVATE src)
target_link_libraries(ketupaview_update_transfer_tests PRIVATE ketupaview_ui Qt6::Network)
add_test(NAME ketupaview_update_transfer_tests COMMAND ketupaview_update_transfer_tests)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # The full flow with the AppImage package (the Windows one runs a real
    # installer and is checked by hand, see docs/developer/self-update.md).
    add_executable(ketupaview_update_controller_tests tests/update/update_controller_tests.cpp)
    target_include_directories(ketupaview_update_controller_tests PRIVATE src)
    target_link_libraries(ketupaview_update_controller_tests PRIVATE ketupaview_ui Qt6::Network)
    add_test(NAME ketupaview_update_controller_tests COMMAND ketupaview_update_controller_tests)
    set_tests_properties(ketupaview_update_controller_tests PROPERTIES
        ENVIRONMENT "${KETUPAVIEW_TEST_ENVIRONMENT}")
endif()
add_executable(ketupaview_collection_navigation_tests tests/navigation/collection_navigation_tests.cpp)
target_include_directories(ketupaview_collection_navigation_tests PRIVATE src)
target_link_libraries(ketupaview_collection_navigation_tests PRIVATE ketupaview_ui)
add_test(NAME ketupaview_collection_navigation_tests COMMAND ketupaview_collection_navigation_tests)
add_executable(ketupaview_image_loading_generation_tests
    tests/image/image_loading_generation_tests.cpp)
target_include_directories(ketupaview_image_loading_generation_tests PRIVATE src)
target_link_libraries(ketupaview_image_loading_generation_tests PRIVATE ketupaview_ui)
add_test(NAME ketupaview_image_loading_generation_tests
    COMMAND ketupaview_image_loading_generation_tests)
add_executable(ketupaview_foreground_image_loader_tests
    tests/image/foreground_image_loader_tests.cpp)
target_include_directories(ketupaview_foreground_image_loader_tests PRIVATE src)
target_link_libraries(ketupaview_foreground_image_loader_tests PRIVATE ketupaview_ui)
add_test(NAME ketupaview_foreground_image_loader_tests
    COMMAND ketupaview_foreground_image_loader_tests)
add_executable(ketupaview_navigation_trace_tests tests/performance/navigation_trace_tests.cpp)
target_include_directories(ketupaview_navigation_trace_tests PRIVATE src)
target_link_libraries(ketupaview_navigation_trace_tests PRIVATE ketupaview_ui)
add_test(NAME ketupaview_navigation_trace_tests COMMAND ketupaview_navigation_trace_tests)
add_executable(ketupaview_performance_diagnostics_tests
    tests/performance/performance_diagnostics_tests.cpp)
target_include_directories(ketupaview_performance_diagnostics_tests PRIVATE src)
target_link_libraries(ketupaview_performance_diagnostics_tests PRIVATE ketupaview_ui)
add_test(NAME ketupaview_performance_diagnostics_tests
    COMMAND ketupaview_performance_diagnostics_tests)
add_executable(ketupaview_process_heap_tests tests/performance/process_heap_tests.cpp)
target_include_directories(ketupaview_process_heap_tests PRIVATE src)
target_link_libraries(ketupaview_process_heap_tests PRIVATE ketupaview_ui)
add_test(NAME ketupaview_process_heap_tests COMMAND ketupaview_process_heap_tests)
add_executable(ketupaview_navigation_trace_overhead_benchmark
    tests/benchmarks/navigation_trace_overhead_benchmark.cpp)
target_include_directories(ketupaview_navigation_trace_overhead_benchmark PRIVATE src)
target_link_libraries(ketupaview_navigation_trace_overhead_benchmark PRIVATE ketupaview_ui)
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
    # THIRD-PARTY-NOTICES.txt generator used by the Windows packager.
    add_test(NAME ketupaview_third_party_notices_tests
        COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/python/third_party_notices_tests.py"
            "${CMAKE_CURRENT_SOURCE_DIR}/packaging/third-party/generate-notices.py")
    # Only the listed package self-checks may bring test code into the
    # shipped application (scripts/check-production-boundary.py).
    set(_ketupaview_production_targets "")
    foreach(_target ketupaview ketupaview_core ketupaview_archive ketupaview_ui
                    ketupaview_video ketupaview_viewer_smoke)
        if(TARGET ${_target})
            string(APPEND _ketupaview_production_targets
                "${_target}|SOURCES|$<TARGET_PROPERTY:${_target},SOURCES>\n"
                "${_target}|LINK_LIBRARIES|$<TARGET_PROPERTY:${_target},LINK_LIBRARIES>\n")
        endif()
    endforeach()
    file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/production-targets.txt"
        CONTENT "${_ketupaview_production_targets}")
    add_test(NAME ketupaview_production_boundary_tests
        COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/scripts/check-production-boundary.py"
            "${CMAKE_CURRENT_SOURCE_DIR}"
            "${CMAKE_CURRENT_BINARY_DIR}/production-targets.txt")
    # Flatpak manifest, main AppImage container and Windows ZIP rules.
    add_test(NAME ketupaview_packaging_contract_tests
        COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/python/packaging_contract_tests.py"
            "${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME ketupaview_version_metadata_tests
        COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/python/version_metadata_tests.py"
            --cmake "${CMAKE_COMMAND}"
            --module "${CMAKE_CURRENT_SOURCE_DIR}/cmake/KetupaViewVersion.cmake"
            --work-dir "${CMAKE_CURRENT_BINARY_DIR}/version-metadata-tests")
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        add_test(NAME ketupaview_os_integration_metadata_tests
            COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/scripts/check-os-integration-metadata.py"
                "${CMAKE_CURRENT_SOURCE_DIR}/packaging/integration/file-types.json"
                "${KETUPAVIEW_GENERATED_DESKTOP}"
                --installer "${CMAKE_CURRENT_SOURCE_DIR}/packaging/windows/inno/ketupaview.iss")
        find_program(KETUPAVIEW_DESKTOP_FILE_VALIDATE desktop-file-validate)
        if(KETUPAVIEW_DESKTOP_FILE_VALIDATE)
            add_test(NAME ketupaview_desktop_file_validate
                COMMAND "${KETUPAVIEW_DESKTOP_FILE_VALIDATE}"
                    "${KETUPAVIEW_GENERATED_DESKTOP}")
        endif()
        # Offline: the screenshot and project URLs are checked by Flathub.
        find_program(KETUPAVIEW_APPSTREAMCLI appstreamcli)
        if(KETUPAVIEW_APPSTREAMCLI)
            add_test(NAME ketupaview_appstream_validate
                COMMAND "${KETUPAVIEW_APPSTREAMCLI}" validate --no-net
                    "${CMAKE_CURRENT_SOURCE_DIR}/packaging/linux/com.ketupaview.KetupaView.metainfo.xml")
        endif()
    endif()
    add_test(NAME ketupaview_navigation_trace_summarizer_tests
        COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/python/navigation_trace_summarizer_tests.py"
            "${CMAKE_CURRENT_SOURCE_DIR}/tools/summarize_navigation_trace.py")
    add_test(NAME ketupaview_translation_catalog_tests
        COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/scripts/check-translations.py"
            "${CMAKE_CURRENT_SOURCE_DIR}/translations")
    set_tests_properties(ketupaview_translation_catalog_tests PROPERTIES
        ENVIRONMENT "${KETUPAVIEW_TEST_ENVIRONMENT}")
    # AGENTS.md: files over 600 lines need a review; the script names the
    # few kept larger, why, and their planned split; it also lists files
    # near the limit.
    add_test(NAME ketupaview_file_size_tests
        COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/scripts/check-file-sizes.py"
            "${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME ketupaview_file_size_check_tests
        COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/python/file_size_check_tests.py")
endif()
add_executable(ketupaview_preferences_tests tests/core/preferences_tests.cpp)
target_link_libraries(ketupaview_preferences_tests PRIVATE ketupaview_core)
add_test(NAME ketupaview_preferences_tests COMMAND ketupaview_preferences_tests)
add_executable(ketupaview_logging_tests tests/core/logging_tests.cpp
    src/image/cancelled_decode_log_filter.cpp)
target_include_directories(ketupaview_logging_tests PRIVATE src)
target_link_libraries(ketupaview_logging_tests PRIVATE ketupaview_core)
add_test(NAME ketupaview_logging_tests COMMAND ketupaview_logging_tests)
add_executable(ketupaview_i18n_tests
    tests/core/i18n_tests.cpp
    resources/icons/ketupaview.qrc)
target_include_directories(ketupaview_i18n_tests PRIVATE src)
set_target_properties(ketupaview_i18n_tests PROPERTIES AUTORCC ON)
list(JOIN KETUPAVIEW_TRANSLATED_LANGUAGES "," _ketupaview_translated_languages_csv)
target_compile_definitions(ketupaview_i18n_tests PRIVATE
    KETUPAVIEW_TRANSLATED_LANGUAGES="${_ketupaview_translated_languages_csv}")
target_link_libraries(ketupaview_i18n_tests PRIVATE ketupaview_ui)
add_test(NAME ketupaview_i18n_tests COMMAND ketupaview_i18n_tests)
add_executable(ketupaview_preferences_dialog_tests
    tests/preferences/preferences_dialog_tests.cpp
    src/preferences/preferences_dialog.cpp
    src/preferences/general_preferences_page.cpp
    src/preferences/view_preferences_page.cpp
    src/preferences/image_processing_page.cpp
    src/preferences/keyboard_bindings_page.cpp
    src/preferences/media_controls_preferences_page.cpp
    src/preferences/mouse_bindings_page.cpp
    src/preferences/os_integration_page.cpp
    src/platform/document_portal_path.cpp
    src/preferences/preferences_page_navigator.cpp
    src/preferences/remembered_positions_controls.cpp
    src/preferences/slideshow_preferences_page.cpp
    src/preferences/theme_selector.cpp
    src/preferences/wrapped_note.cpp
    src/preferences/video_preferences_page.cpp
    src/preferences/thumbnails_preferences_page.cpp
    src/preferences/diagnostics_preferences_page.cpp
    src/video/video_formats.cpp
    src/theme/theme_file.cpp
    src/theme/theme_keys.cpp
    src/theme/viewer_theme.cpp
    src/theme/application_theme.cpp
)
target_include_directories(ketupaview_preferences_dialog_tests PRIVATE src)
target_link_libraries(ketupaview_preferences_dialog_tests PRIVATE Qt6::Widgets ketupaview_core)
add_test(NAME ketupaview_preferences_dialog_tests COMMAND ketupaview_preferences_dialog_tests)
add_executable(ketupaview_preferences_fit_tests tests/preferences/preferences_dialog_fit_tests.cpp)
target_include_directories(ketupaview_preferences_fit_tests PRIVATE src)
target_link_libraries(ketupaview_preferences_fit_tests PRIVATE ketupaview_ui)
add_test(NAME ketupaview_preferences_fit_tests COMMAND ketupaview_preferences_fit_tests)
set_tests_properties(ketupaview_preferences_fit_tests PROPERTIES
    ENVIRONMENT "${KETUPAVIEW_TEST_ENVIRONMENT}")
add_executable(ketupaview_preferences_pages_tests tests/preferences/preferences_pages_tests.cpp)
target_include_directories(ketupaview_preferences_pages_tests PRIVATE src)
target_link_libraries(ketupaview_preferences_pages_tests PRIVATE ketupaview_ui)
add_test(NAME ketupaview_preferences_pages_tests COMMAND ketupaview_preferences_pages_tests)
set_tests_properties(ketupaview_preferences_pages_tests PROPERTIES
    ENVIRONMENT "${KETUPAVIEW_TEST_ENVIRONMENT}")
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # OS Integration work runs off the GUI thread. Linux only: a fake
    # update-desktop-database shell script slows the apply down, and every
    # write goes to a temporary XDG data home.
    add_executable(ketupaview_os_integration_page_tests tests/preferences/os_integration_page_tests.cpp)
    target_include_directories(ketupaview_os_integration_page_tests PRIVATE src tests)
    target_link_libraries(ketupaview_os_integration_page_tests PRIVATE ketupaview_ui)
    add_test(NAME ketupaview_os_integration_page_tests
        COMMAND ketupaview_os_integration_page_tests)
    set_tests_properties(ketupaview_os_integration_page_tests PROPERTIES
        ENVIRONMENT "${KETUPAVIEW_TEST_ENVIRONMENT}")
endif()
add_executable(ketupaview_preferences_theme_parity_tests
    tests/preferences/preferences_dialog_theme_parity_tests.cpp
    tests/preferences/preferences_dialog_theme_diagnostics.cpp
    src/preferences/preferences_dialog.cpp
    src/preferences/general_preferences_page.cpp
    src/preferences/view_preferences_page.cpp
    src/preferences/image_processing_page.cpp
    src/preferences/keyboard_bindings_page.cpp
    src/preferences/media_controls_preferences_page.cpp
    src/preferences/mouse_bindings_page.cpp
    src/preferences/os_integration_page.cpp
    src/platform/document_portal_path.cpp
    src/preferences/preferences_page_navigator.cpp
    src/preferences/remembered_positions_controls.cpp
    src/preferences/slideshow_preferences_page.cpp
    src/preferences/theme_selector.cpp
    src/preferences/wrapped_note.cpp
    src/preferences/video_preferences_page.cpp
    src/preferences/thumbnails_preferences_page.cpp
    src/preferences/diagnostics_preferences_page.cpp
    src/video/video_formats.cpp
    src/theme/theme_file.cpp
    src/theme/theme_keys.cpp
    src/theme/viewer_theme.cpp
    src/theme/application_theme.cpp
)
target_include_directories(ketupaview_preferences_theme_parity_tests PRIVATE src)
target_link_libraries(ketupaview_preferences_theme_parity_tests PRIVATE Qt6::Widgets ketupaview_core)
if(KETUPAVIEW_ENABLE_VIDEO)
    # The Video page reports playback as available, matching the application.
    target_compile_definitions(ketupaview_preferences_dialog_tests PRIVATE KETUPAVIEW_HAS_VIDEO=1)
    target_compile_definitions(ketupaview_preferences_theme_parity_tests PRIVATE KETUPAVIEW_HAS_VIDEO=1)
endif()
add_test(NAME ketupaview_preferences_theme_parity_tests
    COMMAND ketupaview_preferences_theme_parity_tests)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # OS Integration's file picker note asks the document portal (D-Bus).
    target_link_libraries(ketupaview_preferences_dialog_tests PRIVATE Qt6::DBus)
    target_link_libraries(ketupaview_preferences_theme_parity_tests PRIVATE Qt6::DBus)
endif()

add_executable(ketupaview_theme_tests tests/ui/theme_tests.cpp)
target_include_directories(ketupaview_theme_tests PRIVATE src)
target_link_libraries(ketupaview_theme_tests PRIVATE ketupaview_ui)
add_test(NAME ketupaview_theme_tests COMMAND ketupaview_theme_tests)
set_tests_properties(ketupaview_theme_tests PROPERTIES
    ENVIRONMENT "${KETUPAVIEW_TEST_ENVIRONMENT}")
add_executable(ketupaview_window_helpers_tests tests/ui/window_helpers_tests.cpp)
target_include_directories(ketupaview_window_helpers_tests PRIVATE src)
target_link_libraries(ketupaview_window_helpers_tests PRIVATE ketupaview_ui)
add_test(NAME ketupaview_window_helpers_tests COMMAND ketupaview_window_helpers_tests)
set_tests_properties(ketupaview_window_helpers_tests PROPERTIES
    ENVIRONMENT "${KETUPAVIEW_TEST_ENVIRONMENT}")
add_executable(ketupaview_flatpak_codec_hint_tests tests/video/flatpak_codec_hint_tests.cpp)
target_include_directories(ketupaview_flatpak_codec_hint_tests PRIVATE src)
target_link_libraries(ketupaview_flatpak_codec_hint_tests PRIVATE ketupaview_ui)
add_test(NAME ketupaview_flatpak_codec_hint_tests COMMAND ketupaview_flatpak_codec_hint_tests)
add_executable(ketupaview_video_transport_tests tests/video/video_transport_tests.cpp)
target_include_directories(ketupaview_video_transport_tests PRIVATE src)
target_link_libraries(ketupaview_video_transport_tests PRIVATE ketupaview_ui)
add_test(NAME ketupaview_video_transport_tests COMMAND ketupaview_video_transport_tests)
set_tests_properties(ketupaview_video_transport_tests PROPERTIES
    ENVIRONMENT "${KETUPAVIEW_TEST_ENVIRONMENT}")
if(KETUPAVIEW_ENABLE_VIDEO)
    # Real decoding of every video fixture through Qt Multimedia.
    # QtVideoPlayer is compiled in directly; the controller test loads the
    # real video module from the build directory.
    add_executable(ketupaview_qt_video_player_tests tests/video/qt_video_player_tests.cpp
        src/video/qt_video_player.cpp)
    target_include_directories(ketupaview_qt_video_player_tests PRIVATE src)
    target_link_libraries(ketupaview_qt_video_player_tests PRIVATE ketupaview_ui Qt6::Multimedia)
    if(KETUPAVIEW_QT611_FLATPAK_DECODER_WORKAROUND)
        target_compile_definitions(ketupaview_qt_video_player_tests PRIVATE
            KETUPAVIEW_QT611_FLATPAK_DECODER_WORKAROUND=1)
    endif()
    add_dependencies(ketupaview_qt_video_player_tests ketupaview_video)
    add_executable(ketupaview_video_module_loader_tests tests/video/video_module_loader_tests.cpp)
    target_include_directories(ketupaview_video_module_loader_tests PRIVATE src)
    target_link_libraries(ketupaview_video_module_loader_tests PRIVATE ketupaview_ui)
    add_dependencies(ketupaview_video_module_loader_tests ketupaview_video)
    add_test(NAME ketupaview_video_module_loader_tests COMMAND ketupaview_video_module_loader_tests)
    set_tests_properties(ketupaview_video_module_loader_tests PROPERTIES
        ENVIRONMENT "${KETUPAVIEW_TEST_ENVIRONMENT}")
    add_test(NAME ketupaview_qt_video_player_tests
        COMMAND ketupaview_qt_video_player_tests "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
    set_tests_properties(ketupaview_qt_video_player_tests PROPERTIES
        ENVIRONMENT "${KETUPAVIEW_TEST_ENVIRONMENT}")
endif()
add_executable(ketupaview_fast_navigation_tests tests/navigation/fast_navigation_tests.cpp)
target_include_directories(ketupaview_fast_navigation_tests PRIVATE src)
target_link_libraries(ketupaview_fast_navigation_tests PRIVATE ketupaview_ui)
add_test(NAME ketupaview_fast_navigation_tests COMMAND ketupaview_fast_navigation_tests)
set_tests_properties(ketupaview_fast_navigation_tests PROPERTIES
    ENVIRONMENT "${KETUPAVIEW_TEST_ENVIRONMENT}")
add_executable(ketupaview_reduced_decoding_tests tests/image/reduced_decoding_tests.cpp)
target_include_directories(ketupaview_reduced_decoding_tests PRIVATE src)
target_link_libraries(ketupaview_reduced_decoding_tests PRIVATE ketupaview_ui)
add_test(NAME ketupaview_reduced_decoding_tests COMMAND ketupaview_reduced_decoding_tests)
set_tests_properties(ketupaview_reduced_decoding_tests PROPERTIES
    ENVIRONMENT "${KETUPAVIEW_TEST_ENVIRONMENT}")
add_executable(ketupaview_memory_release_tests tests/image/memory_release_tests.cpp)
target_include_directories(ketupaview_memory_release_tests PRIVATE src)
target_link_libraries(ketupaview_memory_release_tests PRIVATE ketupaview_ui)
add_test(NAME ketupaview_memory_release_tests COMMAND ketupaview_memory_release_tests)
set_tests_properties(ketupaview_memory_release_tests PROPERTIES
    ENVIRONMENT "${KETUPAVIEW_TEST_ENVIRONMENT}")
add_executable(ketupaview_page_step_scheduler_tests tests/navigation/page_step_scheduler_tests.cpp)
target_include_directories(ketupaview_page_step_scheduler_tests PRIVATE src)
target_link_libraries(ketupaview_page_step_scheduler_tests PRIVATE ketupaview_ui)
add_test(NAME ketupaview_page_step_scheduler_tests COMMAND ketupaview_page_step_scheduler_tests)
set_tests_properties(ketupaview_page_step_scheduler_tests PROPERTIES
    ENVIRONMENT "${KETUPAVIEW_TEST_ENVIRONMENT}")
add_executable(ketupaview_viewer_command_dispatcher_tests tests/ui/viewer_command_dispatcher_tests.cpp)
target_include_directories(ketupaview_viewer_command_dispatcher_tests PRIVATE src)
target_link_libraries(ketupaview_viewer_command_dispatcher_tests PRIVATE ketupaview_ui)
add_test(NAME ketupaview_viewer_command_dispatcher_tests
    COMMAND ketupaview_viewer_command_dispatcher_tests)
set_tests_properties(ketupaview_viewer_command_dispatcher_tests PROPERTIES
    ENVIRONMENT "${KETUPAVIEW_TEST_ENVIRONMENT}")
add_executable(ketupaview_navigation_trace_recorder_tests tests/performance/navigation_trace_recorder_tests.cpp)
target_include_directories(ketupaview_navigation_trace_recorder_tests PRIVATE src)
target_link_libraries(ketupaview_navigation_trace_recorder_tests PRIVATE ketupaview_ui)
add_test(NAME ketupaview_navigation_trace_recorder_tests
    COMMAND ketupaview_navigation_trace_recorder_tests)
set_tests_properties(ketupaview_navigation_trace_recorder_tests PROPERTIES
    ENVIRONMENT "${KETUPAVIEW_TEST_ENVIRONMENT}")
add_executable(ketupaview_loading_indicator_tests tests/ui/loading_indicator_tests.cpp)
target_include_directories(ketupaview_loading_indicator_tests PRIVATE src)
target_link_libraries(ketupaview_loading_indicator_tests PRIVATE ketupaview_ui)
add_test(NAME ketupaview_loading_indicator_tests COMMAND ketupaview_loading_indicator_tests)
set_tests_properties(ketupaview_loading_indicator_tests PROPERTIES
    ENVIRONMENT "${KETUPAVIEW_TEST_ENVIRONMENT}")
add_executable(ketupaview_title_bar_button_tests tests/ui/title_bar_button_tests.cpp)
target_include_directories(ketupaview_title_bar_button_tests PRIVATE src)
target_link_libraries(ketupaview_title_bar_button_tests PRIVATE ketupaview_ui)
add_test(NAME ketupaview_title_bar_button_tests COMMAND ketupaview_title_bar_button_tests)
add_executable(ketupaview_menu_bar_auto_hide_tests tests/ui/menu_bar_auto_hide_tests.cpp)
target_include_directories(ketupaview_menu_bar_auto_hide_tests PRIVATE src)
target_link_libraries(ketupaview_menu_bar_auto_hide_tests PRIVATE ketupaview_ui)
add_test(NAME ketupaview_menu_bar_auto_hide_tests COMMAND ketupaview_menu_bar_auto_hide_tests)
set_tests_properties(ketupaview_menu_bar_auto_hide_tests PROPERTIES
    ENVIRONMENT "${KETUPAVIEW_TEST_ENVIRONMENT}")
add_executable(ketupaview_canvas_wheel_tests tests/image/canvas_wheel_tests.cpp)
target_include_directories(ketupaview_canvas_wheel_tests PRIVATE src)
target_link_libraries(ketupaview_canvas_wheel_tests PRIVATE ketupaview_ui)
add_test(NAME ketupaview_canvas_wheel_tests COMMAND ketupaview_canvas_wheel_tests)
set_tests_properties(ketupaview_canvas_wheel_tests PROPERTIES
    ENVIRONMENT "${KETUPAVIEW_TEST_ENVIRONMENT}")
add_executable(ketupaview_image_canvas_tests
    tests/image/image_canvas_tests.cpp
    src/theme/application_theme.cpp
    src/image/image_animation.cpp
    src/image/image_canvas.cpp
    src/image/canvas_first_paint_trace.cpp
    src/image/canvas_mouse_controller.cpp
    src/image/canvas_mouse_mapping.cpp
    src/image/canvas_overlays.cpp
    src/image/image_information_overlay.cpp
    src/image/image_warning_overlay.cpp
    src/image/scaled_image_provider.cpp
    src/image/reduced_image_tracker.cpp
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
        tests/archive/archive_tests.cpp
        tests/archive/archive_test_fixtures.cpp)
    target_include_directories(ketupaview_archive_tests PRIVATE src)
    target_link_libraries(ketupaview_archive_tests PRIVATE
        Qt6::Widgets ketupaview_ui ketupaview_smoke LibArchive::LibArchive libzip::zip)
    target_link_libraries(ketupaview_archive_tests PRIVATE WebP::webp WebP::libwebpmux)
    target_compile_definitions(ketupaview_archive_tests PRIVATE KETUPAVIEW_HAS_WEBP=1)
    add_executable(ketupaview_archive_member_read_tests
        tests/archive/archive_member_read_tests.cpp
        tests/archive/archive_test_fixtures.cpp)
    target_include_directories(ketupaview_archive_member_read_tests PRIVATE src)
    target_link_libraries(ketupaview_archive_member_read_tests PRIVATE
        ketupaview_ui LibArchive::LibArchive libzip::zip WebP::webp WebP::libwebpmux)
    target_compile_definitions(ketupaview_archive_member_read_tests PRIVATE
        KETUPAVIEW_HAS_WEBP=1)
    add_test(NAME ketupaview_archive_member_read_tests
        COMMAND ketupaview_archive_member_read_tests)
    set_tests_properties(ketupaview_archive_member_read_tests PROPERTIES
        ENVIRONMENT "${KETUPAVIEW_TEST_ENVIRONMENT}")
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
    add_executable(ketupaview_thumbnail_tests
        tests/image/thumbnail_tests.cpp
        tests/archive/archive_test_fixtures.cpp)
    target_include_directories(ketupaview_thumbnail_tests PRIVATE src tests/archive)
    target_link_libraries(ketupaview_thumbnail_tests PRIVATE
        Qt6::Widgets ketupaview_ui ketupaview_smoke LibArchive::LibArchive libzip::zip)
    target_link_libraries(ketupaview_thumbnail_tests PRIVATE WebP::webp WebP::libwebpmux)
    target_compile_definitions(ketupaview_thumbnail_tests PRIVATE KETUPAVIEW_HAS_WEBP=1)
    add_test(NAME ketupaview_thumbnail_tests COMMAND ketupaview_thumbnail_tests)
    set_tests_properties(ketupaview_thumbnail_tests PROPERTIES
        ENVIRONMENT "${KETUPAVIEW_TEST_ENVIRONMENT}")
    add_executable(ketupaview_rar_archive_tests tests/archive/rar_archive_tests.cpp)
    target_include_directories(ketupaview_rar_archive_tests PRIVATE src)
    target_link_libraries(ketupaview_rar_archive_tests PRIVATE
        Qt6::Widgets ketupaview_ui ketupaview_smoke LibArchive::LibArchive libzip::zip)
    add_test(NAME ketupaview_rar_archive_tests COMMAND ketupaview_rar_archive_tests)
    add_executable(ketupaview_navigation_performance_benchmark
        tests/benchmarks/navigation_performance_benchmark.cpp)
    target_include_directories(ketupaview_navigation_performance_benchmark PRIVATE src)
    target_link_libraries(ketupaview_navigation_performance_benchmark
        PRIVATE ketupaview_ui LibArchive::LibArchive)
    if(KETUPAVIEW_BUILD_ARCHIVE_BENCHMARKS)
        add_executable(ketupaview_archive_listing_benchmark
            tests/benchmarks/archive_listing_benchmark.cpp)
        target_include_directories(ketupaview_archive_listing_benchmark PRIVATE src)
        target_link_libraries(ketupaview_archive_listing_benchmark
            PRIVATE ketupaview_archive LibArchive::LibArchive)
        add_executable(ketupaview_archive_member_read_benchmark
            tests/benchmarks/archive_member_read_benchmark.cpp)
        target_include_directories(ketupaview_archive_member_read_benchmark PRIVATE src)
        target_link_libraries(ketupaview_archive_member_read_benchmark
            PRIVATE Qt6::Widgets ketupaview_archive ketupaview_core libzip::zip)
        add_executable(ketupaview_archive_member_reuse_benchmark
            tests/benchmarks/archive_member_reuse_benchmark.cpp)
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
        ketupaview_loading_state_smoke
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
    ketupaview_loading_state_smoke
    ketupaview_startup_integration_tests ketupaview_image_format_tests
    ketupaview_core_tests ketupaview_collection_navigation_tests
    ketupaview_os_integration_tests ketupaview_windows_registration_tests
    ketupaview_image_loading_generation_tests
    ketupaview_navigation_trace_tests ketupaview_performance_diagnostics_tests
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
