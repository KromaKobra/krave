import QtQuick
import Quilt.Style
import Quilt.Controls

import krave
import "../controls"

// The settings of one link, under the row it moves.
//
// The row above stays what it was: the value when quiet. These are the rest of it.
//
// Plain PropertyRows and not NumberRows, because each NumberRow is a property of the node.
//
// `?.` on every read of the drive. Its node can be deleted, or the whole project replaced,
// while this is on screen, and then it is null for the moment until these rows are gone.
Item {
    id: root

    required property var drive

    // The range, step and unit of the row above. "At loudest" is a value of that setting.
    required property real from
    required property real to
    required property real step
    required property string suffix

    readonly property var source: root.drive ? nodeGraph.nodeById(root.drive.sourceId) : null
    readonly property bool silent: {
        // Read for its notify signal: hasAudio follows the wires, but has none of its own.
        const wires = nodeGraph.connections
        return root.drive && wires ? !nodeGraph.hasAudio(root.drive.sourceId) : false
    }

    width: parent ? parent.width : 0
    implicitHeight: rows.height + Theme.metrics.spacingSmall

    // Ties the rows to the one above, in the colour of the line that shows the same link in
    // the graph. Left of where a row puts its modified dot.
    Rectangle {
        x: Theme.metrics.spacingSmall
        width: 2
        height: rows.height
        radius: 1
        color: Theme.alpha(Appearance.colors.portColor("audio"), 0.6)
    }

    Column {
        id: rows

        x: Theme.metrics.spacing
        width: root.width - x

        PropertyRow {
            label: root.source?.name ?? ""
            description: qsTr("The audio source this setting is linked to.")

            IconButton {
                anchors.right: parent.right
                iconName: "close"
                tip: qsTr("Remove link")
                onClicked: {
                    if (root.drive)
                        nodeGraph.removeDrive(root.drive.targetId, root.drive.setting)
                }
            }
        }

        InspectorNote {
            visible: root.silent
            warning: true
            text: qsTr("%1 isn't connected to any audio, so nothing will move.")
                .arg(root.source?.name ?? "")
        }

        PropertyRow {
            label: qsTr("At loudest")
            description: qsTr("Where this setting goes when the source is loud. Lower than "
                              + "the setting itself makes it shrink on hits.")

            NumberField {
                from: root.from
                to: root.to
                step: root.step
                suffix: root.suffix
                value: root.drive?.loudest ?? 0
                onEdited: value => {
                    if (root.drive)
                        root.drive.loudest = value
                }
            }
        }

        PropertyRow {
            label: qsTr("Volume range")
            description: qsTr("The volume that counts as quiet, and the volume that counts as "
                              + "loud. If quiet sections move as much as loud ones, turn down "
                              + "the Separator's auto-gain.")

            VolumeRange {
                level: root.silent ? 0 : root.source?.level ?? 0
                quietAt: root.drive?.quietAt ?? 0
                loudAt: root.drive?.loudAt ?? 1
                onEdited: (quietAt, loudAt) => {
                    if (!root.drive)
                        return
                    root.drive.quietAt = quietAt
                    root.drive.loudAt = loudAt
                }
            }
        }

        PropertyRow {
            label: qsTr("Rise")
            description: qsTr("Extra smoothing on the way up, on top of the source's own.")

            NumberField {
                from: 0; to: 1000; step: 5; minimum: 0
                suffix: " ms"
                value: root.drive?.riseMs ?? 0
                defaultValue: 0
                onEdited: value => {
                    if (root.drive)
                        root.drive.riseMs = value
                }
            }
        }

        PropertyRow {
            label: qsTr("Fall")
            description: qsTr("Extra smoothing on the way down, on top of the source's own.")

            NumberField {
                from: 0; to: 2000; step: 5; minimum: 0
                suffix: " ms"
                value: root.drive?.fallMs ?? 0
                defaultValue: 0
                onEdited: value => {
                    if (root.drive)
                        root.drive.fallMs = value
                }
            }
        }
    }
}
