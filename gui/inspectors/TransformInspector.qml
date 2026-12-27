import QtQuick
import Quilt.Controls

// Placement for a transform node.
//
// These move everything UPSTREAM of the node as one unit. Not a LayerInspector, whose
// Placement section is about a node's own box: a transform has none.
NodeInspector {
    id: root

    Section {
        title: qsTr("Placement")
        key: "transform.placement"

        NumberRow {
            node: root.node; name: "offsetX"
            label: qsTr("Offset X")
            info: qsTr("Moves everything feeding this node across the canvas, as a "
                       + "fraction of its width.")
            from: -1; to: 1
        }
        NumberRow {
            node: root.node; name: "offsetY"
            label: qsTr("Offset Y")
            info: qsTr("Moves everything feeding this node down the canvas, as a "
                       + "fraction of its height.")
            from: -1; to: 1
        }
        NumberRow {
            node: root.node; name: "scale"
            label: qsTr("Scale")
            info: qsTr("Grows or shrinks the group evenly about the pivot. Scale X "
                       + "and Scale Y stretch it on top of this.")
            from: 0; to: 4
        }
        NumberRow {
            node: root.node; name: "scaleX"
            label: qsTr("Scale X")
            info: qsTr("Stretches the group horizontally about the pivot. 1 leaves "
                       + "it as it is.")
            from: 0; to: 4
        }
        NumberRow {
            node: root.node; name: "scaleY"
            label: qsTr("Scale Y")
            info: qsTr("Stretches the group vertically about the pivot. 1 leaves it "
                       + "as it is.")
            from: 0; to: 4
        }
        NumberRow {
            node: root.node; name: "rotation"
            label: qsTr("Rotation")
            info: qsTr("Turns the group about the pivot. Negative goes "
                       + "anticlockwise.")
            from: -180; to: 180; step: 1; unit: "°"
        }
    }

    Section {
        title: qsTr("Pivot")
        key: "transform.pivot"

        NumberRow {
            node: root.node; name: "pivotX"
            label: qsTr("Pivot X")
            info: qsTr("The point the scale and rotation happen about, across the "
                       + "canvas: 0 is the left edge, 1 the right.")
            details: qsTr("The pivot is a point on the CANVAS, not on the group. "
                          + "Nothing in the graph knows how big the composited "
                          + "group is -- that is the same reason this node can move "
                          + "a whole subgraph without ever rendering it to a "
                          + "buffer.")
            from: 0; to: 1
        }
        NumberRow {
            node: root.node; name: "pivotY"
            label: qsTr("Pivot Y")
            info: qsTr("The point the scale and rotation happen about, down the "
                       + "canvas: 0 is the top, 1 the bottom.")
            from: 0; to: 1
        }
    }

    WiggleSection { node: root.node }
}
