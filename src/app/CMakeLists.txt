# mvapp: the document model -- node types, the graph, the flatten and load/save.
#
# Split out of the app target so the tests can link it rather than listing its
# .cpp files one by one. That list drifted every time the model was split into
# another file, and a test target that silently stops compiling half the model
# is a bad way to find out.
#
# No Quick and no Multimedia here: AudioEngine, SpectrumEngine and
# ExportController are in kraveui below, so this library builds headless.
add_library(mvapp STATIC
    Node.h             Node.cpp
    NodeGraph.h        NodeGraph.cpp
    NodePorts.h        NodePorts.cpp
    Project.h          Project.cpp
    RenderList.h       RenderList.cpp
    Session.h          Session.cpp
)

target_include_directories(mvapp PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(mvapp PUBLIC
    mvcore
    Qt6::Core
    Qt6::Gui   # QColor on the node properties
    Qt6::Qml   # QQmlEngine::setObjectOwnership, Q_INVOKABLE registration
)

set_target_properties(mvapp PROPERTIES AUTOMOC ON)

# kraveui: the editor. The engines that need Quick or Multimedia, and the whole QML
# module `krave`.
#
# A library rather than part of the executable so that tst_ui can load the real
# Main.qml. The executable is main.cpp and nothing else.
qt_add_library(kraveui STATIC
    AudioEngine.h      AudioEngine.cpp
    EditorContext.h    EditorContext.cpp
    ExportController.h ExportController.cpp
    SpectrumEngine.h   SpectrumEngine.cpp
)

set(app_qml_files
    qml/Main.qml
    qml/VisualizerCanvas.qml
    qml/layers/LayerFrame.qml
    qml/layers/BlurChain.qml
    qml/layers/BlurPass.qml
    qml/layers/BarLayerView.qml
    qml/layers/BackgroundLayerView.qml
    qml/layers/TextLayerView.qml
    qml/layers/ImageLayerView.qml
    qml/theme/KraveColors.qml
    qml/theme/KraveLook.qml
    qml/theme/KraveTheme.qml
    qml/shell/Command.qml
    qml/shell/CommandItem.qml
    qml/shell/CommandShortcuts.qml
    qml/shell/Commands.qml
    qml/shell/EditorTitleBar.qml
    qml/shell/PanelWindow.qml
    qml/panels/AddNodeMenu.qml
    qml/panels/CanvasStage.qml
    qml/panels/ExportDialog.qml
    qml/panels/NodeGraphPanel.qml
    qml/panels/PropertyPanel.qml
    qml/panels/TimelinePanel.qml
    qml/panels/inspectors/BackgroundInspector.qml
    qml/panels/inspectors/BlurInspector.qml
    qml/panels/inspectors/CheckRow.qml
    qml/panels/inspectors/ChoiceRow.qml
    qml/panels/inspectors/ColorRow.qml
    qml/panels/inspectors/ComboRow.qml
    qml/panels/inspectors/ImageInspector.qml
    qml/panels/inspectors/InspectorNote.qml
    qml/panels/inspectors/LayerInspector.qml
    qml/panels/inspectors/NodeInspector.qml
    qml/panels/inspectors/NodeRow.qml
    qml/panels/inspectors/NumberRow.qml
    qml/panels/inspectors/SeparatorInspector.qml
    qml/panels/inspectors/SpectrumInspector.qml
    qml/panels/inspectors/SwitchRow.qml
    qml/panels/inspectors/TextInspector.qml
    qml/panels/inspectors/TextRow.qml
    qml/panels/inspectors/TransformInspector.qml
    qml/graph/EdgeLink.qml
    qml/graph/GraphCanvas.qml
    qml/graph/NodeCard.qml
    qml/graph/PortDot.qml
    qml/controls/AppDialog.qml
    qml/controls/NoteDialog.qml
    qml/controls/NoticeBar.qml
    qml/controls/Tag.qml
    qml/controls/WaveformStrip.qml
)

# The theme, the fonts it is set in, the node-type table and the graph's geometry maths.
# Registered as singletons so every QML file reads one instance of each rather than
# constructing its own.
set(app_qml_singletons
    qml/Appearance.qml
    qml/Fonts.qml
    qml/NodeTypes.qml
    qml/GraphLayout.qml
)

list(APPEND app_qml_files ${app_qml_singletons})

set_source_files_properties(${app_qml_singletons}
    PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

# The QML sources live under qml/, but the module root must be that directory --
# otherwise Main.qml would register as krave.qml/Main. Aliasing each
# file strips the prefix so `import "panels"` and loadFromModule("...", "Main")
# both resolve.
set(app_qml_scripts qml/theme/Glyphs.js)
foreach(qml_file IN LISTS app_qml_files app_qml_scripts)
    string(REGEX REPLACE "^qml/" "" qml_alias "${qml_file}")
    set_source_files_properties(${qml_file} PROPERTIES QT_RESOURCE_ALIAS ${qml_alias})
endforeach()

set_source_files_properties(${PROJECT_SOURCE_DIR}/assets/logo-64.png
    PROPERTIES QT_RESOURCE_ALIAS assets/logo-64.png)

qt_add_qml_module(kraveui
    URI krave
    VERSION 1.0
    QML_FILES ${app_qml_files} ${app_qml_scripts}
    RESOURCES ${PROJECT_SOURCE_DIR}/assets/logo-64.png
)

# Fragment shaders: the blend modes on LayerFrame's `group`, and the blur node's
# effect chain. Compiled to .qsb and placed alongside the QML in the module's
# resource tree, so both can be referenced by qrc path.
qt_add_shaders(kraveui "layer_shaders"
    PREFIX "/qt/qml/krave"
    FILES
        shaders/blend_add.frag
        shaders/blend_screen.frag
        shaders/blur_separable.frag
        shaders/chroma_split.frag
    OUTPUTS
        shaders/blend_add.frag.qsb
        shaders/blend_screen.frag.qsb
        shaders/blur_separable.frag.qsb
        shaders/chroma_split.frag.qsb
)

target_include_directories(kraveui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(kraveui PUBLIC
    mvapp
    mvcore
    Qt6::Core
    Qt6::Gui
    # QRhi lives behind the private Gui headers. The export path needs it because
    # QQuickWindow::grabWindow() returns null for a QQuickRenderControl window,
    # so frames must be read back from an explicit texture render target.
    Qt6::GuiPrivate
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::Multimedia
    # Every control in the editor. The theme is Krave's own (qml/theme), written
    # over the look of Quilt's, hence the second target.
    Quilt::Quilt
    Quilt::Themes::Quilt
)

# QtQuick.Shapes is a QML-only import -- the icon set, the bar fan wedges and the
# graph's edges all use it; naming it here ensures the plugin is deployed
# alongside the app.
find_package(Qt6 6.8 QUIET COMPONENTS QuickShapes)

qt_add_executable(krave main.cpp)

# kraveuiplugin is what registers the `krave` QML module; a static module that is only
# linked, without its plugin, is one the engine cannot find.
target_link_libraries(krave PRIVATE kraveui kraveuiplugin)

target_compile_definitions(krave PRIVATE
    MV_VERSION="${PROJECT_VERSION}"
)

set_target_properties(krave PROPERTIES
    WIN32_EXECUTABLE FALSE   # keep a console attached for diagnostics
    MACOSX_BUNDLE FALSE
)

include(GNUInstallDirs)
install(TARGETS krave
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    BUNDLE  DESTINATION .
)
