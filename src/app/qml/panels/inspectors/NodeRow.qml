import QtQuick
import Quilt.Controls

import "../../controls"

// One property of a node, as a row of the inspector.
//
// The rows beside this one -- NumberRow, CheckRow, ChoiceRow and so on -- are this plus
// the Quilt field that suits the value. All of what they share is here: reading the
// property, writing it back, knowing its default, and explaining it.
//
//     NumberRow { node: root.node; name: "gamma"; label: qsTr("Gamma"); from: 0.2; to: 4 }
//
// There is no apply step. A node's properties notify, so a write is on the canvas the same
// frame and comes back here through `held`.
PropertyRow {
    id: row

    /// The node being edited. Null only while the selection is going away.
    required property var node
    /// The name of its property.
    required property string name

    /// One line, shown when the label is hovered.
    property string info: ""
    /// The long version, for the few settings whose one line is not the whole story.
    property string details: ""

    readonly property var held: row.node ? row.node[row.name] : undefined
    /// What the property is on an untouched node, for the modified dot and for reset.
    readonly property var initial: row.node ? nodeGraph.defaultValue(row.node.typeId, row.name)
                                            : undefined

    function write(value) {
        if (row.node)
            row.node[row.name] = value
    }

    description: row.details === "" ? row.info
                                    : row.info + "\n\n" + qsTr("Right-click for the long version.")
    menu: row.details === "" ? []
                             : [{ text: qsTr("About “%1”…").arg(row.label),
                                  triggered: () => row.explain() }]

    // Built when asked for and dropped when closed: sixty of these standing by would cost
    // more than the rare one costs to construct.
    function explain() {
        const dialog = explanation.createObject(row) as NoteDialog
        dialog.closed.connect(() => dialog.destroy())
        dialog.open()
    }

    // A property rather than a child: a PropertyRow takes its first child for the control.
    readonly property Component explanation: Component {
        NoteDialog {
            title: row.label
            message: row.details
        }
    }
}
