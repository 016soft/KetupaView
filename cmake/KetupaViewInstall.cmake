# Install rules and generated desktop integration for native Linux
# installs (the AppImage and Flatpak packagers install from these).
# Included from the top-level CMakeLists.txt after the targets exist.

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
    if(KETUPAVIEW_ENABLE_VIDEO)
        install(TARGETS ketupaview_video LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}")
    endif()
    install(FILES "${KETUPAVIEW_VERSION_METADATA}"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/ketupaview")
    install(FILES "${KETUPAVIEW_GENERATED_DESKTOP}"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")
    install(DIRECTORY packaging/linux/hicolor/
        DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor")
    # AppStream metadata for software centres (GNOME Software, KDE Discover).
    install(FILES packaging/linux/com.ketupaview.KetupaView.metainfo.xml
        DESTINATION "${CMAKE_INSTALL_DATADIR}/metainfo")
endif()
