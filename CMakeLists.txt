cmake_minimum_required(VERSION 3.21)

project(krave
    VERSION 0.0.0
    DESCRIPTION "Layered, frequency-reactive music visualizer with ffmpeg video export"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
# In folders named after the modules, which is how qmllint and qmlls look them up.
set(QT_QML_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml)

option(MV_BUILD_TESTS "Build the tests" ON)
# For the AppImage and the tar, which bring their own Qt. See packaging/linux.
option(KRAVE_BUNDLE "Install Qt along with Krave" OFF)

find_package(Qt6 6.8 REQUIRED COMPONENTS
    Core
    Gui
    # QRhi lives behind the private Gui headers; the export path needs it.
    # Implicit in the Qt online-installer builds, but must be requested
    # explicitly for distro/Nix Qt packages.
    GuiPrivate
    Qml
    Quick
    QuickControls2
    Multimedia
    Concurrent
    # Provides qt_add_shaders(), used to compile the blend-mode fragment shaders.
    ShaderTools
)

qt_standard_project_setup(REQUIRES 6.8)

include(cmake/Quilt.cmake)

include(GNUInstallDirs)

# src/ is the C++ and gui/ is the QML. In the order they build on each other; gui/ also
# brings gui/canvas, the one part of it that src/engine uses.
add_subdirectory(src/core)
add_subdirectory(src/document)
add_subdirectory(src/engine)
add_subdirectory(gui)
add_subdirectory(src/app)

if(UNIX AND NOT APPLE)
    add_subdirectory(packaging/linux)
endif()

if(MV_BUILD_TESTS)
    find_package(Qt6 6.8 QUIET COMPONENTS Test)
    if(Qt6Test_FOUND)
        enable_testing()
        add_subdirectory(tests)
    else()
        message(STATUS "Qt6::Test not found - skipping unit tests")
    endif()
endif()

message(STATUS "krave ${PROJECT_VERSION}")
message(STATUS "  Qt        : ${Qt6_VERSION} (${QT6_INSTALL_PREFIX})")
message(STATUS "  Compiler  : ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")
