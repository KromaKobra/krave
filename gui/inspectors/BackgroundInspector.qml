import QtQuick
import Quilt.Controls

// Fill colour for a background node.
//
// Colour only: a still image is an Image node's job, not a background's, and
// merging the two was what made "is there a picture behind this colour?" a
// question you had to open the panel to answer.
LayerInspector {
    id: root

    Section {
        title: qsTr("Fill")
        key: "background.fill"

        ColorRow {
            node: root.node; name: "color"
            label: qsTr("Colour")
            info: qsTr("The flat colour behind everything else.")
        }
    }
}
