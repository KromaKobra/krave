import QtQuick
import Quilt.Controls

// The inspector of a node that is drawn: how it is composited and where it sits.
//
// For VisualNode's subclasses and nothing else. Placement and compositing live there, so a
// separator, a transform or the output node genuinely has no box on the canvas, and rows
// for one would edit nothing.
NodeInspector {
    id: root

    Section {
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

    Section {
        title: qsTr("Placement")
        key: "placement"

        NumberRow {
            node: root.node; name: "posX"
            label: qsTr("Centre X")
            info: qsTr("Where the layer's centre sits across the canvas: 0 is the left "
                       + "edge, 1 the right.")
            from: -0.5; to: 1.5
        }
        NumberRow {
            node: root.node; name: "posY"
            label: qsTr("Centre Y")
            info: qsTr("Where the layer's centre sits down the canvas: 0 is the top, "
                       + "1 the bottom.")
            from: -0.5; to: 1.5
        }
        NumberRow {
            node: root.node; name: "sizeW"
            label: qsTr("Width")
            info: qsTr("Layer width as a fraction of the canvas, so 1 spans it "
                       + "completely and the framing survives a change of resolution.")
            from: 0; to: 2
        }
        NumberRow {
            node: root.node; name: "sizeH"
            label: qsTr("Height")
            info: qsTr("Layer height as a fraction of the canvas, so 1 spans it "
                       + "completely and the framing survives a change of resolution.")
            from: 0; to: 2
        }
        NumberRow {
            node: root.node; name: "layerRotation"
            label: qsTr("Rotation")
            info: qsTr("Turns the layer about its own centre. Negative goes "
                       + "anticlockwise.")
            from: -180; to: 180; step: 1; unit: "°"
        }
    }

    WiggleSection { node: root.node }
}
