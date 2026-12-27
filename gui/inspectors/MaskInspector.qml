import QtQuick
import Quilt.Controls

// What a mask node cuts with is plugged into it. There is only which half stays to choose.
NodeInspector {
    id: root

    // Reads `connections` first, as SpectrumInspector does and for its reason.
    readonly property bool wired: {
        const edges = nodeGraph.connections
        return edges.length > 0 && root.node !== null && root.node.sourceId("mask") !== 0
    }

    Section {
        title: qsTr("Mask")
        key: "mask.mask"

        CheckRow {
            node: root.node; name: "invert"
            label: qsTr("Invert")
            info: qsTr("Off shows what is inside the mask. On shows what is outside it.")
            details: qsTr("What counts is how solid the mask is at a point, not its colour: "
                          + "black bars and white ones cut the same hole, and half opacity "
                          + "lets half through.\n\n"
                          + "For a soft edge, put a Blur between the mask and this node.\n\n"
                          + "Each layer feeding this node is cut out by itself and takes two "
                          + "pictures as large as the canvas to do it, so mask the one thing "
                          + "that needs it rather than the whole video.")
        }
        InspectorNote {
            text: root.wired
                  ? qsTr("The picture on the Mask port is the hole. It is not seen itself.")
                  : qsTr("Nothing is wired to this node's Mask port, so everything shows. "
                         + "Connect bars, a text or any other picture to it in the graph.")
        }
    }
}
