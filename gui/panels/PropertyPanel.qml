// Editor for the selected node.
//
// Every row writes directly to a Q_PROPERTY on the C++ Node object. Because the canvas
// binds to those same properties, edits are visible on the next frame -- there is no apply
// step and no reload.
//
// This file is the header and the choice of inspector. The rows are in inspectors/, one
// file per node type.
import QtQuick
import QtQuick.Layouts
import Quilt.Style
import Quilt.Controls

import krave
import "../controls"

Item {
    id: root

    /// Null with several selected, too: one set of settings cannot be about all of them.
    readonly property var selected: nodeGraph.selectedNode
    readonly property int selectedCount: nodeGraph.selectedIds.length

    // The types with settings of their own. The rest get LayerInspector if they are drawn
    // and NodeInspector if not, so a new type is editable before it has a file here.
    readonly property var inspectors: ({
        audio: "AudioInspector",
        spectrum: "SpectrumInspector",
        separator: "SeparatorInspector",
        text: "TextInspector",
        lyrics: "LyricsInspector",
        particles: "ParticlesInspector",
        background: "BackgroundInspector",
        image: "ImageInspector",
        transform: "TransformInspector",
        blur: "BlurInspector",
        mask: "MaskInspector"
    })

    /// The inspector on show, or null with nothing selected.
    readonly property Item inspector: loader.item as Item

    // Assigned rather than bound. The node and the file have to change in one step: bound
    // separately, a text inspector would for a moment be pointed at a blur, and every row
    // in it would read a property that is not there.
    function show(node) {
        if (!node) {
            loader.shownType = ""
            loader.source = ""
        } else if (node.typeId === loader.shownType) {
            // The same rows suit it, so keep them, and with them the scroll position.
            loader.item.node = node
        } else {
            loader.shownType = node.typeId
            const file = root.inspectors[node.typeId]
                ?? (node.posX !== undefined ? "LayerInspector" : "NodeInspector")
            loader.setSource("../inspectors/" + file + ".qml", { node: node })
        }
    }

    onSelectedChanged: root.show(root.selected)
    Component.onCompleted: root.show(root.selected)

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        visible: root.selected !== null

        RowLayout {
            Layout.fillWidth: true
            Layout.margins: Theme.metrics.spacingLarge
            spacing: Theme.metrics.spacing

            Icon {
                name: root.selected ? NodeTypes.icon(root.selected.typeId) : ""
                color: Theme.palette.accent
            }
            Label {
                Layout.fillWidth: true
                text: root.selected ? root.selected.name : ""
                textStyle: "heading"
                elide: Text.ElideRight
            }
            Tag {
                accent: true
                text: root.selected ? NodeTypes.label(root.selected.typeId) : ""
            }
        }

        Loader {
            id: loader

            property string shownType: ""

            Layout.fillWidth: true
            Layout.fillHeight: true
        }
    }

    Label {
        anchors.centerIn: parent
        width: parent.width - Theme.metrics.spacingHuge * 2
        visible: root.selected === null
        text: root.selectedCount > 1
              ? qsTr("%1 nodes selected. Select just one to edit its properties.")
                    .arg(root.selectedCount)
              : qsTr("Select a node to edit its properties.")
        textStyle: "hint"
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
    }
}
