import QtQuick
import Quilt.Controls

// Where on the canvas a layer sits.
Section {
    id: root

    /// As on NodeInspector.
    required property var node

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
