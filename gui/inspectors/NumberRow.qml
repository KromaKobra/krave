import QtQuick
import Quilt.Style
import Quilt.Controls

// A number. Drag it, step it, or type it.
//
// `from` and `to` are the range a drag covers, and only a suggestion: a typed value may go
// past them. Whoever types 6 into a 0..4 gamma means it.
//
// One that is part of the picture can also follow the music. Those have a link button beside
// the field, and once linked, the link's own settings underneath. That is why this is a
// Column with a NodeRow in it and not a NodeRow: a row is one line high.
Column {
    id: root

    /// As on NodeRow, which has the explanation of each.
    required property var node
    required property string name
    property alias label: row.label
    property alias info: row.info
    property alias details: row.details

    property alias from: field.from
    property alias to: field.to
    /// The range nothing can leave, typed or not. For a setting that has one.
    property alias minimum: field.minimum
    property alias maximum: field.maximum
    property alias logarithmic: field.logarithmic
    property alias step: field.step
    /// How many are shown, at most. 3 unless it is said.
    property alias decimals: field.decimals
    property alias integer: field.integer
    property string unit: ""

    readonly property alias held: row.held
    readonly property alias initial: row.initial
    readonly property alias modified: row.modified
    readonly property alias control: row.control

    /// Can this setting follow an audio source? C++ says, from the property's type.
    readonly property bool drivable: root.node
                                     ? nodeGraph.isDrivable(root.node.nodeId, root.name) : false
    /// The Drive moving it, or null.
    readonly property var drive: {
        // Through driveLines and not driveFor alone: a method has no notify signal, so by
        // itself it would be asked once and never again.
        const linked = root.drivable && nodeGraph.driveLines.length > 0
        return linked ? nodeGraph.driveFor(root.node.nodeId, root.name) : null
    }

    readonly property string suffix: root.unit === "" || root.unit === "°" ? root.unit
                                                                           : " " + root.unit

    width: parent ? parent.width : 0

    NodeRow {
        id: row

        node: root.node
        name: root.name
        // The field leaves room for the button, so it sets its own width.
        fill: false

        // First, because a PropertyRow takes its first child for the control: what its label
        // scrubs, and what reset, copy and paste act on.
        NumberField {
            id: field
            width: parent.width - (link.visible ? link.width + Theme.metrics.spacingSmall : 0)
            step: 0.01
            suffix: root.suffix
            value: row.held ?? 0
            defaultValue: row.initial
            onEdited: value => row.write(value)
        }
        IconButton {
            id: link

            anchors.right: parent.right
            y: field.y
            visible: root.drivable
            iconName: "link"
            color: root.drive ? Theme.palette.accent : Theme.palette.textTertiary
            tip: root.drive ? qsTr("Follow a different audio source")
                            : qsTr("Link to an audio source, so that it moves with the music")

            // Built when asked for, like the long explanations: a blur has seven of these.
            onClicked: {
                const menu = sources.createObject(link) as SourceMenu
                menu.picked.connect(id => nodeGraph.addDrive(id, root.node.nodeId, root.name))
                menu.closed.connect(() => menu.destroy())
                menu.popup(link, 0, link.height)
            }
        }
    }

    Loader {
        width: parent.width
        // Or an empty Loader keeps the height of what was in it, and leaves a gap.
        height: item ? item.implicitHeight : 0
        active: root.drive !== null
        sourceComponent: DriveRows {
            drive: root.drive
            from: root.from
            to: root.to
            step: root.step
            suffix: root.suffix
        }
    }

    readonly property Component sources: Component {
        SourceMenu { }
    }
}
