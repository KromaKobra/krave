# krave: the program. main.cpp and nothing else, so that everything it runs can also be
# run by a test.
qt_add_executable(krave main.cpp)

# krave_guiplugin is what registers the `krave` QML module; see src/engine/CMakeLists.txt.
target_link_libraries(krave PRIVATE krave_gui krave_guiplugin)

target_compile_definitions(krave PRIVATE
    MV_VERSION="${PROJECT_VERSION}"
)

if(KRAVE_BUNDLE)
    # To ask the desktop for its file dialogs; see main.cpp.
    find_package(Qt6 REQUIRED COMPONENTS DBus)
    target_link_libraries(krave PRIVATE Qt6::DBus)
    target_compile_definitions(krave PRIVATE KRAVE_BUNDLE)

    # Which of Qt's QML packaging/linux installs is worked out from what is imported. That
    # looks in this folder, and there is none here: Krave's is in gui/, and Quilt's is
    # compiled into it. Set here because in packaging/linux it is too late to count.
    if(NOT Quilt_QML_DIR)
        message(FATAL_ERROR "KRAVE_BUNDLE needs the compiled Quilt, and cmake/Quilt.cmake "
            "has none for Qt ${Qt6_VERSION}. Use the Qt it names, here and in "
            "packaging/linux/Containerfile.")
    endif()
    set_target_properties(krave PROPERTIES
        QT_QML_IMPORT_SCANNER_EXTRA_ROOT_PATHS "${PROJECT_SOURCE_DIR}/gui;${Quilt_QML_DIR}")
endif()

set_target_properties(krave PROPERTIES
    WIN32_EXECUTABLE FALSE   # keep a console attached for diagnostics
    MACOSX_BUNDLE FALSE
)

install(TARGETS krave
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    BUNDLE  DESTINATION .
)
