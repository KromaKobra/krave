# krave_engine: what runs a document -- playback, the live analysis, the export, the pictures
# on the graph's cards -- and EditorContext, which wires those together and hands them to the
# QML in gui/.
#
# Everything here needs Quick or Multimedia; what does not belongs in src/document.
add_library(krave_engine STATIC
    AudioEngine.h      AudioEngine.cpp
    EditorContext.h    EditorContext.cpp
    ElementPictures.h  ElementPictures.cpp
    ExportController.h ExportController.cpp
    RemixRenderer.h    RemixRenderer.cpp
    SpectrumEngine.h   SpectrumEngine.cpp
    SystemFonts.h      SystemFonts.cpp
)

target_include_directories(krave_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(krave_engine PUBLIC
    krave_core
    krave_document
    # The picture an export renders. The one piece of QML that C++ loads by itself, and
    # why gui/canvas is a module apart: nothing in src/ depends on the editor.
    # The plugin is what registers the module. A static module that is only linked,
    # without its plugin, is one the engine cannot find.
    krave_canvas
    krave_canvasplugin
    Qt6::Core
    Qt6::Gui
    # QRhi lives behind the private Gui headers. The export path needs it because
    # QQuickWindow::grabWindow() returns null for a QQuickRenderControl window,
    # so frames must be read back from an explicit texture render target.
    Qt6::GuiPrivate
    Qt6::Qml
    Qt6::Quick
    Qt6::Multimedia
)

set_target_properties(krave_engine PROPERTIES AUTOMOC ON)
