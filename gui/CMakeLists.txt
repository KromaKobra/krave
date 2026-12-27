# krave_gui: the editor, as the QML module `krave`. QML only -- the objects it binds to
# are C++ and live in src/engine and src/document.
#
# A library rather than part of the executable so that tst_ui can load the real Main.qml.
add_subdirectory(canvas)

qt_add_library(krave_gui STATIC)

# Singletons, so every QML file reads one instance of each rather than constructing its
# own: the theme, the fonts it is set in, the node-type table, and the graph's geometry and
# preferences.
set(gui_singletons
    theme/Appearance.qml
    theme/Fonts.qml
    graph/GraphLayout.qml
    graph/GraphSettings.qml
    graph/NodeTypes.qml
)
set_source_files_properties(${gui_singletons} PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

# The logo is shared with packaging/, so it lives outside the module and is given the path
# it has inside it. 64 px is the title bar's; both sizes are the window's icon (main.cpp).
set(gui_assets
    ${PROJECT_SOURCE_DIR}/assets/logo-64.png
    ${PROJECT_SOURCE_DIR}/assets/logo-512.png
)
foreach(asset IN LISTS gui_assets)
    cmake_path(GET asset FILENAME name)
    set_source_files_properties(${asset} PROPERTIES QT_RESOURCE_ALIAS assets/${name})
endforeach()

qt_add_qml_module(krave_gui
    URI krave
    VERSION 1.0
    DEPENDENCIES TARGET krave_canvas
    QML_FILES
        Main.qml
        ${gui_singletons}
        controls/AppDialog.qml
        controls/LyricsStyles.qml
        controls/NoteDialog.qml
        controls/NoticeBar.qml
        controls/ParticleStyles.qml
        controls/RemixStyles.qml
        controls/StyleButtons.qml
        controls/Tag.qml
        controls/VolumeRange.qml
        controls/WaveformStrip.qml
        graph/CardPicture.qml
        graph/DriveLine.qml
        graph/EdgeLink.qml
        graph/GraphCanvas.qml
        graph/GraphGrid.qml
        graph/GraphMenu.qml
        graph/HeardRange.qml
        graph/NodeCard.qml
        graph/OverviewMap.qml
        graph/PortDot.qml
        inspectors/AudioInspector.qml
        inspectors/BackgroundInspector.qml
        inspectors/BlurInspector.qml
        inspectors/CheckRow.qml
        inspectors/ChoiceRow.qml
        inspectors/ColorRow.qml
        inspectors/ComboRow.qml
        inspectors/DriveRows.qml
        inspectors/EditRow.qml
        inspectors/FontRows.qml
        inspectors/ImageInspector.qml
        inspectors/InspectorNote.qml
        inspectors/LayerInspector.qml
        inspectors/LayerSection.qml
        inspectors/LyricsInspector.qml
        inspectors/LyricsMotionSection.qml
        inspectors/MaskInspector.qml
        inspectors/NodeInspector.qml
        inspectors/NodeRow.qml
        inspectors/NumberRow.qml
        inspectors/ParticlesInspector.qml
        inspectors/PlacementSection.qml
        inspectors/SeparatorInspector.qml
        inspectors/SourceMenu.qml
        inspectors/SpectrumInspector.qml
        inspectors/SwitchRow.qml
        inspectors/TextAreaRow.qml
        inspectors/TextInspector.qml
        inspectors/TextRow.qml
        inspectors/TransformInspector.qml
        inspectors/WiggleSection.qml
        panels/AddNodeMenu.qml
        panels/CanvasStage.qml
        panels/ExportDialog.qml
        panels/NodeGraphPanel.qml
        panels/PropertyPanel.qml
        panels/TimelinePanel.qml
        shell/Command.qml
        shell/CommandItem.qml
        shell/CommandShortcuts.qml
        shell/Commands.qml
        shell/EditorTitleBar.qml
        shell/PanelWindow.qml
        shell/UnsavedDialog.qml
        stage/CanvasCaption.qml
        stage/CanvasMarks.qml
        stage/ElementCopy.qml
        stage/ElementOutline.qml
        stage/ElementPicker.qml
        stage/PictureTaker.qml
        theme/Glyphs.js
        theme/KraveColors.qml
        theme/KraveLook.qml
        theme/KraveTheme.qml
    RESOURCES ${gui_assets}
)

qt_add_shaders(krave_gui "gui_shaders"
    PREFIX "/qt/qml/krave"
    FILES
        graph/shaders/card_picture.frag
        stage/shaders/outline_edge.frag
        stage/shaders/outline_grow.frag
)

target_link_libraries(krave_gui PUBLIC
    krave_engine
    Qt6::Quick
    Qt6::QuickControls2
    # Every control in the editor. The theme is Krave's own (theme/), written over the
    # look of Quilt's, hence the second target.
    Quilt::Quilt
    Quilt::Themes::Quilt
)
