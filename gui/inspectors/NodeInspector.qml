import QtQuick
import Quilt.Controls

// The inspector of a node that has no settings: its name and nothing else. Every other
// inspector is this one with sections added below.
//
// Output, Audio and Merge use it as it is. Merge really has nothing to set -- the
// compositing is its port order.
Inspector {
    id: root

    /// The node being edited. PropertyPanel gives it, and swaps it for another of the same
    /// type without building the inspector again. Null only while the selection goes away.
    required property var node

    // Wider than Quilt's own 38%: these names are phrases ("Low-frequency level"), and the
    // fields beside them are short numbers. A drag on the boundary still overrides it.
    labelWidth: Math.round(Math.min(200, Math.max(90, (width - 16) * 0.45)))

    Section {
        title: qsTr("Node")
        key: "node"

        TextRow {
            node: root.node; name: "name"
            label: qsTr("Name")
            info: qsTr("What this node is called in the graph. It has no effect on "
                       + "what gets drawn.")
        }
    }
}
