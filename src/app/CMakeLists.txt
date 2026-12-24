# krave: the program. main.cpp and nothing else, so that everything it runs can also be
# run by a test.
qt_add_executable(krave main.cpp)

# krave_guiplugin is what registers the `krave` QML module; see src/engine/CMakeLists.txt.
target_link_libraries(krave PRIVATE krave_gui krave_guiplugin)

target_compile_definitions(krave PRIVATE
    MV_VERSION="${PROJECT_VERSION}"
)

set_target_properties(krave PROPERTIES
    WIN32_EXECUTABLE FALSE   # keep a console attached for diagnostics
    MACOSX_BUNDLE FALSE
)

install(TARGETS krave
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    BUNDLE  DESTINATION .
)
