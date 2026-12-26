// The links between one audio source and one node: a dashed line, and what it moves.
//
// Not a connection. Nothing flows along it into a port, so it runs between the SIDES of the
// cards, where there are no ports, and is dashed where every wire is solid. It is here so
// that nothing in the picture moves without the graph showing why.
//
// One line however many settings it stands for, or two nodes with five links between them
// would be joined by a rope.
//
// Arithmetic over graphX/graphY throughout, like EdgeLink and for the same reason.
import QtQuick
import QtQuick.Shapes
import Quilt.Style

import krave
import "../controls"

Shape {
    id: root

    /// An entry of NodeGraph.driveLines.
    required property var line
    /// The GraphCanvas, for the look, the zoom and the selection.
    required property var canvas

    readonly property var ends: GraphLayout.driveEnds(root.line.fromNode, root.line.toNode,
                                                      root.canvas.metrics)
    readonly property point p1: root.ends.p1
    readonly property point p2: root.ends.p2
    readonly property point c1: GraphLayout.driveControl(root.ends, 1)
    readonly property point c2: GraphLayout.driveControl(root.ends, 2)
    readonly property bool touchesSelection:
        root.canvas.selection[root.line.fromId] === true
        || root.canvas.selection[root.line.toId] === true

    /// What it moves: the first two settings by name, and how many more there are.
    readonly property string text: {
        const names = root.line.settings.map(s => NodeTypes.settingLabel(s).toLowerCase())
        const shown = names.slice(0, 2).join(", ")
        return names.length > 2 ? qsTr("%1 +%2").arg(shown).arg(names.length - 2) : shown
    }

    preferredRendererType: Shape.CurveRenderer

    ShapePath {
        strokeColor: Theme.alpha(Appearance.colors.portColor("audio"),
                                 root.touchesSelection ? 1.0 : 0.6)
        strokeWidth: (root.touchesSelection ? 2 : 1.5) / root.canvas.zoom
        fillColor: "transparent"
        strokeStyle: ShapePath.DashLine
        dashPattern: [4, 4]

        startX: root.p1.x
        startY: root.p1.y
        PathCubic {
            x: root.p2.x
            y: root.p2.y
            control1X: root.c1.x
            control1Y: root.c1.y
            control2X: root.c2.x
            control2Y: root.c2.y
        }
    }

    // A ground of its own under the label, which is see-through: the dashes would run
    // through the words.
    Rectangle {
        readonly property point centre:
            GraphLayout.driveLabel(root.line.fromNode, root.line.toNode, width, height,
                                   root.canvas.metrics)

        x: centre.x - width / 2
        y: centre.y - height / 2
        width: tag.implicitWidth
        height: tag.implicitHeight
        radius: Theme.metrics.controlRadius
        color: Appearance.colors.stage

        Tag {
            id: tag
            anchors.fill: parent
            text: root.text
        }
        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: nodeGraph.selectedNodeId = root.line.toId
        }
    }
}
