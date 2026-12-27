import QtQuick
import Quilt.Controls

// How a layer is put over what is beneath it. For VisualNode's subclasses, like PlacementSection.
Section {
    id: root

    /// As on NodeInspector.
    required property var node

    title: qsTr("Layer")
    key: "layer"

    CheckRow {
        node: root.node; name: "layerVisible"
        label: qsTr("Visible")
        info: qsTr("Hides the layer without deleting it. Hidden layers are left "
                   + "out of the export too.")
    }
    NumberRow {
        node: root.node; name: "layerOpacity"
        label: qsTr("Opacity")
        info: qsTr("How much of the layer shows through: invisible at 0, solid at 1.")
        from: 0; to: 1
    }
    ChoiceRow {
        node: root.node; name: "blendMode"
        label: qsTr("Blend mode")
        info: qsTr("How this layer's colour combines with whatever is beneath it.")
        details: qsTr("Normal simply covers what is underneath, using the layer's "
                      + "opacity to mix.\n\n"
                      + "Add sums the two colours. Overlapping bright areas climb "
                      + "toward white, which is what makes bars over a dark "
                      + "background read as glowing rather than as flat shapes. "
                      + "Nothing can get darker than what was already there.\n\n"
                      + "Screen is a gentler version of the same idea: it "
                      + "brightens, but rolls off as it approaches white instead "
                      + "of clipping there. Reach for it when Add blows out the "
                      + "peaks.")
        options: [
            { text: qsTr("Normal"), value: "normal" },
            { text: qsTr("Add"), value: "add" },
            { text: qsTr("Screen"), value: "screen" }
        ]
    }
}
