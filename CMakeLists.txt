cmake_minimum_required(VERSION 3.30)

project(KetupaView VERSION 0.1.1 LANGUAGES CXX)

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/KetupaViewVersion.cmake")
set(KETUPAVIEW_VERSION_METADATA "${CMAKE_CURRENT_BINARY_DIR}/ketupaview-version.json")
ketupaview_write_version_metadata("${CMAKE_CURRENT_SOURCE_DIR}"
    "${KETUPAVIEW_VERSION_METADATA}" "${PROJECT_VERSION}")
configure_file(src/core/version.h.in
    "${CMAKE_CURRENT_BINARY_DIR}/generated/core/version.h" @ONLY)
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
# KetupaView has no C++20 modules. Without this, CMake scans every source for
# them and leaves a large preprocessed file (*.ddi.i) next to each object.
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # Qt6::Gui's link interface adds the host OpenGL library to everything
    # that links Qt. With GLVND development files installed CMake would choose
    # libOpenGL.so.0 and libGLX.so.0, which the application then requires at
    # startup although it calls neither; a host without libOpenGL.so.0 must
    # still start KetupaView (see ketupaview_video below). libGL.so.1 is what
    # Qt's own libraries already need.
    set(OpenGL_GL_PREFERENCE LEGACY)
endif()

# Qt 6.11 is the minimum because the Flatpak builds against the stable KDE 6.11
# runtime. Windows and both AppImage release toolchains stay on Qt 6.12 in CI.
set(KETUPAVIEW_MIN_QT_VERSION 6.11)
find_package(Qt6 ${KETUPAVIEW_MIN_QT_VERSION} REQUIRED COMPONENTS Core Widgets Concurrent Network LinguistTools)
message(STATUS "KetupaView Qt version: ${Qt6_VERSION} (minimum ${KETUPAVIEW_MIN_QT_VERSION})")
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(Qt6 ${KETUPAVIEW_MIN_QT_VERSION} REQUIRED COMPONENTS DBus)
endif()
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/KetupaViewDependencies.cmake")

option(KETUPAVIEW_ENABLE_ARCHIVES "Enable archive browsing when archive libraries are available" ON)
option(KETUPAVIEW_REQUIRE_ARCHIVES "Fail unless libarchive and libzip are available" ON)
# Video files play through Qt Multimedia (its FFmpeg backend); the decoded
# frames are drawn by the image canvas. When enabled, a missing Qt Multimedia
# module fails the configure instead of silently building without video.
option(KETUPAVIEW_ENABLE_VIDEO "Play video files with Qt Multimedia" ON)
# Set by the Flatpak build only, e.g. org.freedesktop.Platform.codecs-extra//26.08-extra:
# the runtime extension with the H.264/HEVC decoders (src/video/flatpak_codec_hint.h).
set(KETUPAVIEW_FLATPAK_CODEC_EXTENSION "" CACHE STRING
    "Flatpak runtime extension to name when a video cannot be decoded (Flatpak builds only)")
if(NOT KETUPAVIEW_FLATPAK_CODEC_EXTENSION MATCHES "^([A-Za-z0-9_.-]+//[A-Za-z0-9_.-]+)?$")
    message(FATAL_ERROR
        "KETUPAVIEW_FLATPAK_CODEC_EXTENSION must be <extension id>//<branch>: ${KETUPAVIEW_FLATPAK_CODEC_EXTENSION}")
endif()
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
# Must match src/core/supported_languages.h (checked by
# ketupaview_i18n_tests through KETUPAVIEW_TRANSLATED_LANGUAGES).
set(KETUPAVIEW_TRANSLATED_LANGUAGES hu ja de it)
qt_standard_project_setup(
    I18N_SOURCE_LANGUAGE en
    I18N_TRANSLATED_LANGUAGES ${KETUPAVIEW_TRANSLATED_LANGUAGES}
)

add_library(ketupaview_core
    src/i18n/application_language_manager.cpp
    src/i18n/system_text.cpp
    src/platform/os_integration/integration_manager.cpp
    src/platform/os_integration/integration_catalog.cpp
    src/platform/os_integration/integration_task_runner.cpp
    src/platform/os_integration/key_file_writer.cpp
    src/platform/os_integration/linux_context_menu_set.cpp
    src/platform/os_integration/linux_context_scripts.cpp
    src/platform/os_integration/linux_desktop_entries.cpp
    src/platform/os_integration/linux_external_entries.cpp
    src/platform/os_integration/linux_file_manager_actions.cpp
    src/platform/os_integration/linux_integration.cpp
    src/platform/os_integration/linux_managed_icons.cpp
    src/platform/os_integration/linux_owned_files.cpp
    src/platform/os_integration/windows_context_menu.cpp
    src/platform/os_integration/windows_integration.cpp
    src/platform/os_integration/windows_portable_association.cpp
    src/platform/os_integration/windows_registration_owner.cpp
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
    src/performance/navigation_trace_recorder.cpp
    src/performance/log_histogram.cpp
    src/performance/image_trace.cpp
    src/performance/storage_read_meter.cpp
    src/performance/media_statistics.cpp
    src/performance/memory_statistics.cpp
    src/performance/process_memory.cpp
    src/performance/performance_report.cpp
    src/performance/performance_diagnostics.cpp
    src/core/view_transform.cpp
    src/core/keyboard_commands.cpp
    src/core/viewer_display_names.cpp
    src/core/viewer_preferences.cpp
    src/core/preference_value_names.cpp
    src/core/system_memory.cpp
    src/core/logging_settings.cpp
    src/core/application_log.cpp
    src/core/log_categories.cpp
)
target_include_directories(ketupaview_core PUBLIC src "${CMAKE_CURRENT_BINARY_DIR}/generated")
set_target_properties(ketupaview_core PROPERTIES AUTORCC ON)
target_compile_features(ketupaview_core PUBLIC cxx_std_20)
target_link_libraries(ketupaview_core PUBLIC Qt6::Core)
# IntegrationTaskRunner runs the OS integration work on a worker thread.
target_link_libraries(ketupaview_core PRIVATE Qt6::Concurrent)
target_compile_definitions(ketupaview_core PRIVATE KETUPAVIEW_BUILD_ID="${PROJECT_VERSION}")
if(WIN32)
    # psapi: GetProcessMemoryInfo for the performance diagnostics.
    target_link_libraries(ketupaview_core PRIVATE advapi32 psapi)
endif()

if(KETUPAVIEW_ARCHIVES_FOUND)
    message(STATUS "KetupaView archive backend: libarchive ${LibArchive_VERSION} and libzip ${libzip_VERSION}")
    set(KETUPAVIEW_ARCHIVE_BACKEND
        src/archive/archive_errors.cpp
        src/archive/libarchive_backend.cpp
        src/archive/libarchive_entry_reading.cpp
        src/archive/libarchive_file_reader.cpp
        src/archive/libarchive_member_pass.cpp
        src/archive/rar5_metadata_scanner.cpp
        src/archive/zip_archive_utils.cpp
        src/archive/zip_listing_backend.cpp
        src/archive/zip_member_reader.cpp)
else()
    set(KETUPAVIEW_ARCHIVE_BACKEND src/archive/archive_backend_stub.cpp)
endif()
add_library(ketupaview_archive ${KETUPAVIEW_ARCHIVE_BACKEND}
    src/archive/archive_password_session.cpp)
target_include_directories(ketupaview_archive PUBLIC src)
target_link_libraries(ketupaview_archive PUBLIC Qt6::Core ketupaview_core)
if(KETUPAVIEW_ARCHIVES_FOUND)
    target_link_libraries(ketupaview_archive PRIVATE LibArchive::LibArchive)
    target_link_libraries(ketupaview_archive PRIVATE libzip::zip)
endif()

add_library(ketupaview_ui
    src/theme/application_theme.cpp
    src/window/frameless_window_controller.cpp
    src/window/title_bar_button.cpp
    src/window/chrome_style_sheets.cpp
    src/window/menu_bar_auto_hide.cpp
    src/window/window_chrome.cpp
    src/commands/viewer_actions.cpp
    src/commands/viewer_context_menu.cpp
    src/dialogs/about_dialog.cpp
    src/dialogs/archive_password_dialog.h
    src/platform/document_portal_path.cpp
    src/platform/file_manager_reveal.cpp
    src/media_controls/media_control_panel.cpp
    src/media_controls/media_control_style.cpp
    src/theme/notification_style.cpp
    src/theme/theme_file.cpp
    src/theme/theme_keys.cpp
    src/theme/theme_store.cpp
    src/theme/viewer_theme.cpp
    src/overlays/toast_notification.cpp
    src/overlays/loading_indicator.cpp
    src/overlays/loading_indicator_clock.cpp
    src/image/background_task.cpp
    src/image/decoded_image_cache.cpp
    src/image/foreground_image_loader.cpp
    src/image/image_loading_controller.cpp
    src/image/image_loading_operations.cpp
    src/image/listing_service.cpp
    src/image/loading_activity.cpp
    src/image/page_formats.cpp
    src/image/image_prefetcher.cpp
    src/image/image_drop_controller.cpp
    src/image/collection_listing_cache.cpp
    src/image/collection_position_store.cpp
    src/image/collection_position_writer.cpp
    src/navigation/image_page_sequence_controller.cpp
    src/navigation/archive_open_target.cpp
    src/navigation/collection_catalog.cpp
    src/navigation/collection_navigation_attempt.cpp
    src/navigation/image_navigation_controller.cpp
    src/navigation/slideshow_controller.cpp
    src/navigation/navigation_commands.cpp
    src/image/image_animation.cpp
    src/image/image_collection_state.cpp
    src/image/image_decoder.cpp
    src/image/archive_member_read.cpp
    src/image/video_page_loading.cpp
    src/image/cancellable_read_device.cpp
    src/image/display_size_decoding.cpp
    src/image/reduced_image_tracker.cpp
    src/image/page_decode.cpp
    src/image/sharper_image_loader.cpp
    src/image/webp_decoder.cpp
    src/image/cancelled_decode_log_filter.cpp
    src/image/image_information_overlay.cpp
    src/image/image_source_catalog.cpp
    src/app/main_window.cpp
    src/app/application_bootstrap.cpp
    src/app/process_heap.cpp
    src/platform/installer_app_mutex.cpp
    src/platform/new_instance_launcher.cpp
    src/platform/startup_diagnostics.cpp
    src/update/flatpak_update_dialog.cpp
    src/update/installed_package.cpp
    src/update/package_installer.cpp
    src/update/update_client.cpp
    src/update/update_controller.cpp
    src/update/update_dialogs.cpp
    src/update/update_release.cpp
    src/update/update_settings.cpp
    src/dialogs/open_source_dialogs.cpp
    src/commands/viewer_command_trace.cpp
    src/commands/viewer_command_dispatcher.cpp
    src/dialogs/viewer_dialogs.cpp
    src/app/viewer_settings_store.cpp
    src/window/viewer_text.cpp
    src/app/startup_smoke_test.cpp
    src/image/image_canvas.cpp
    src/image/canvas_first_paint_trace.cpp
    src/image/canvas_mouse_controller.cpp
    src/image/canvas_mouse_mapping.cpp
    src/image/canvas_overlays.cpp
    src/image/image_warning_overlay.cpp
    src/image/scaled_image_provider.cpp
    src/preferences/preferences_dialog.cpp
    src/preferences/general_preferences_page.cpp
    src/preferences/view_preferences_page.cpp
    src/preferences/image_processing_page.cpp
    src/preferences/keyboard_bindings_page.cpp
    src/preferences/media_controls_preferences_page.cpp
    src/preferences/mouse_bindings_page.cpp
    src/preferences/os_integration_page.cpp
    src/preferences/preferences_page_navigator.cpp
    src/preferences/remembered_positions_controls.cpp
    src/preferences/slideshow_preferences_page.cpp
    src/preferences/theme_selector.cpp
    src/preferences/wrapped_note.cpp
    src/preferences/video_preferences_page.cpp
    src/preferences/diagnostics_preferences_page.cpp
    src/video/flatpak_codec_hint.cpp
    src/video/video_formats.cpp
    src/video/video_playback_controller.cpp
    src/media_controls/video_transport_bar.cpp
    src/window/window_status_display.cpp
    src/navigation/source_session.cpp
    src/navigation/page_step_scheduler.cpp
    src/window/minimized_memory_release.cpp
    src/preferences/thumbnails_preferences_page.cpp
    src/thumbnails/thumbnail_disk_cache.cpp
    src/thumbnails/thumbnail_generator.cpp
    src/thumbnails/thumbnail_list_model.cpp
    src/thumbnails/thumbnail_overview.cpp
    src/thumbnails/thumbnail_overview_window.cpp
)
set_target_properties(ketupaview_ui PROPERTIES AUTORCC ON)
target_include_directories(ketupaview_ui PRIVATE src)
target_link_libraries(ketupaview_ui PUBLIC Qt6::Widgets Qt6::Concurrent ketupaview_core ketupaview_archive)
target_link_libraries(ketupaview_ui PRIVATE Qt6::Network)
target_link_libraries(ketupaview_ui PRIVATE WebP::webp WebP::webpdemux)
target_compile_definitions(ketupaview_ui PRIVATE KETUPAVIEW_HAS_WEBP=1
    "KETUPAVIEW_FLATPAK_CODEC_EXTENSION=\"${KETUPAVIEW_FLATPAK_CODEC_EXTENSION}\""
    # Debug builds fail when a loading-layer file operation runs on the GUI thread.
    $<$<CONFIG:Debug>:KETUPAVIEW_CHECK_WORKER_THREAD_IO=1>)
if(KETUPAVIEW_ENABLE_VIDEO)
    find_package(Qt6 ${KETUPAVIEW_MIN_QT_VERSION} REQUIRED COMPONENTS Multimedia)
    # Qt Multimedia lives only in this separately loaded module, never in the
    # application: on Linux it requires the host's OpenGL libraries, and a host
    # without them must still start KetupaView (src/video/video_module_loader.h).
    add_library(ketupaview_video MODULE
        src/video/qt_video_player.cpp
        src/video/video_player_module.cpp)
    set_target_properties(ketupaview_video PROPERTIES PREFIX "")
    target_include_directories(ketupaview_video PRIVATE src)
    target_link_libraries(ketupaview_video PRIVATE Qt6::Multimedia Qt6::Gui ketupaview_core)
    # Only the Qt 6.11 Flatpak has the Vulkan AV1 decoder failure.
    # Keep the Qt 6.12 packages and native builds on Qt's normal device policy.
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND KETUPAVIEW_FLATPAK_CODEC_EXTENSION
       AND Qt6Multimedia_VERSION VERSION_LESS "6.12")
        set(KETUPAVIEW_QT611_FLATPAK_DECODER_WORKAROUND ON)
        target_compile_definitions(ketupaview_video PRIVATE
            KETUPAVIEW_QT611_FLATPAK_DECODER_WORKAROUND=1)
        message(STATUS "Qt 6.11 Flatpak: prefer CUDA/VA-API over the broken Vulkan decoder")
    endif()
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        include(GNUInstallDirs)
        set(_ketupaview_video_libdir "${CMAKE_INSTALL_LIBDIR}")
    else()
        set(_ketupaview_video_libdir "lib")
    endif()
    target_sources(ketupaview_ui PRIVATE src/video/video_module_loader.cpp)
    target_compile_definitions(ketupaview_ui PRIVATE KETUPAVIEW_HAS_VIDEO=1
        "KETUPAVIEW_VIDEO_MODULE_NAME=\"ketupaview_video${CMAKE_SHARED_MODULE_SUFFIX}\""
        "KETUPAVIEW_VIDEO_MODULE_LIBDIR=\"${_ketupaview_video_libdir}\"")
    message(STATUS "Video playback: Qt Multimedia ${Qt6Multimedia_VERSION} (ketupaview_video module)")
else()
    message(STATUS "Video playback: disabled (KETUPAVIEW_ENABLE_VIDEO=OFF)")
endif()

# The smoke-test scenarios (MainWindowSmokeTests). Test code: not translated.
# The viewer scenario is the only one the shipped executable keeps: the
# Flatpak check runs --viewer-smoke-test on the installed package.
add_library(ketupaview_viewer_smoke STATIC
    tests/smoke/viewer_behavior_smoke_tests.cpp
    tests/smoke/viewer_canvas_transform_smoke_support.cpp
)
target_include_directories(ketupaview_viewer_smoke PUBLIC src tests/smoke)
target_link_libraries(ketupaview_viewer_smoke PUBLIC ketupaview_ui)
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
    src/app/main.cpp
    resources/icons/ketupaview.qrc
)
set_target_properties(ketupaview PROPERTIES AUTORCC ON)
target_link_libraries(ketupaview PRIVATE ketupaview_ui ketupaview_viewer_smoke)
add_dependencies(ketupaview ketupaview_version_metadata)
if(KETUPAVIEW_ENABLE_VIDEO)
    # Loaded from beside the executable; build it with the application.
    add_dependencies(ketupaview ketupaview_video)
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
    if(KETUPAVIEW_ENABLE_VIDEO)
        # The application does not link Qt Multimedia, so deploy it (with its
        # plugins and Qt's FFmpeg DLLs) for the video module as well.
        add_custom_command(TARGET ketupaview_video POST_BUILD
            COMMAND "${KETUPAVIEW_WINDEPLOYQT}" --no-translations --no-system-dxc-compiler
                --dir "$<TARGET_FILE_DIR:ketupaview_video>" "$<TARGET_FILE:ketupaview_video>"
            COMMENT "Deploying Qt Multimedia next to the KetupaView video module"
            VERBATIM
        )
    endif()
endif()

# Flatpak's KDE runtime already provides Qt Image Formats and KDE
# KImageFormats plugins. Rebuilding their ExternalProjects is unnecessary,
# and their Git downloads are unavailable in Flatpak's offline build sandbox.
# The option is OFF by default: native/AppImage and Windows builds are unchanged.
option(KETUPAVIEW_USE_RUNTIME_IMAGEFORMATS
    "Use Qt/KDE image plugins from the Linux runtime instead of building KDE ExternalProjects" OFF)
if(KETUPAVIEW_USE_RUNTIME_IMAGEFORMATS)
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR
       NOT KETUPAVIEW_DEPENDENCY_PROVIDER STREQUAL "SYSTEM")
        message(FATAL_ERROR
            "KETUPAVIEW_USE_RUNTIME_IMAGEFORMATS requires native Linux and the SYSTEM dependency provider")
    endif()
    # The rest of the CTest setup references this target/prefix. Qt finds the
    # plugins in its installed SDK/runtime paths, so no copies or custom RPATHs.
    set(KETUPAVIEW_KF_INSTALL_PREFIX "/usr")
    add_custom_target(ketupaview_image_format_plugins)
    message(STATUS "Image formats: use the Qt/KDE runtime plugins (Flatpak)")
else()
    include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/KetupaViewImageFormats.cmake")
endif()

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/KetupaViewInstall.cmake")

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/KetupaViewTests.cmake")

qt_add_translations(
    TARGETS ketupaview ketupaview_i18n_tests ketupaview_preferences_fit_tests
        ${KETUPAVIEW_TRANSLATED_TEST_TARGETS}
    SOURCE_TARGETS ketupaview ketupaview_core ketupaview_archive ketupaview_ui
    # Scanned whatever this build compiles, so lupdate -no-obsolete never drops
    # strings of the optional video module or of the other archive backend,
    # and headers that hold strings but are in no target are read too.
    SOURCES
        src/video/qt_video_player.cpp
        src/archive/archive_cancellation.h
        src/archive/archive_backend_stub.cpp
        src/archive/archive_errors.cpp
        src/archive/libarchive_backend.cpp
        src/archive/libarchive_entry_reading.cpp
        src/archive/libarchive_file_reader.cpp
        src/archive/libarchive_member_pass.cpp
        src/archive/zip_listing_backend.cpp
        src/archive/zip_member_reader.cpp
    TS_FILE_BASE ketupaview
    TS_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/translations"
    LUPDATE_OPTIONS -no-obsolete
    MERGE_QT_TRANSLATIONS
)
