import QtQuick
import Quilt.Style

import krave

// All of the graph in a corner of the panel, and which part of it is in view.
//
// There only while some node is out of sight. With all of them in sight it would say nothing
// and be in the way of the ones under it.
//
// Clicking or dragging on it brings that place to the middle of the view.
Rectangle {
    id: map

    /// The GraphCanvas, whose graph and view this shows.
    required property var canvas

    readonly property int largestWidth: 150
    readonly property int largestHeight: 120
    readonly property int padding: 8

    readonly property rect extent: map.canvas.extent
    /// Pixels here for one in layout space.
    readonly property real ratio: Math.min(map.largestWidth / Math.max(1, map.extent.width),
                                           map.largestHeight / Math.max(1, map.extent.height))
    /// What the panel shows, in layout space.
    readonly property rect view: Qt.rect(-map.canvas.content.x / map.canvas.zoom,
                                         -map.canvas.content.y / map.canvas.zoom,
                                         map.canvas.width / map.canvas.zoom,
                                         map.canvas.height / map.canvas.zoom)
    readonly property bool allInView:
        map.extent.left >= map.view.left && map.extent.right <= map.view.right
        && map.extent.top >= map.view.top && map.extent.bottom <= map.view.bottom

    /// From layout space to here.
    function across(x) { return map.padding + (x - map.extent.x) * map.ratio }
    function down(y) { return map.padding + (y - map.extent.y) * map.ratio }

    visible: GraphSettings.overviewMap && !map.allInView
    width: map.extent.width * map.ratio + map.padding * 2
    height: map.extent.height * map.ratio + map.padding * 2
    radius: 6
    color: Theme.alpha(Theme.palette.canvas, 0.92)
    border.width: 1
    border.color: Appearance.colors.borderStrong

    // In the colour of what each puts out, as its card's edge is.
    Repeater {
        model: nodeGraph

        delegate: Rectangle {
            required property var nodeObject
            readonly property var node: nodeObject
            readonly property point at: GraphLayout.nodePos(node, map.canvas.metrics)
            // Null for a moment while another project is taking this one's place.
            readonly property bool selected:
                node !== null && map.canvas.selection[node.nodeId] === true

            x: map.across(at.x)
            y: map.down(at.y)
            width: Math.max(2, map.canvas.metrics.width * map.ratio)
            height: Math.max(2, map.canvas.metrics.height * map.ratio)
            radius: 1
            color: selected ? Theme.palette.text
                            : Theme.alpha(Appearance.colors.portColor(
                                              node ? nodeGraph.outputKindFor(node.typeId) : ""),
                                          0.65)
        }
    }

    // The part in view, cut off at the edge of the map: panned away from the graph there is
    // no more to say than which way it is.
    Item {
        anchors.fill: parent
        anchors.margins: 1
        clip: true

        Rectangle {
            x: map.across(map.view.x) - 1
            y: map.down(map.view.y) - 1
            width: map.view.width * map.ratio
            height: map.view.height * map.ratio
            color: Theme.alpha(Theme.palette.text, 0.07)
            border.width: 1
            border.color: Theme.alpha(Theme.palette.text, 0.8)
        }
    }

    MouseArea {
        anchors.fill: parent
        // The right button too, and nothing done with it: the background's menu is not about
        // what is under the pointer here.
        acceptedButtons: Qt.LeftButton | Qt.RightButton

        function go(mouse) {
            if (pressedButtons & Qt.LeftButton)
                map.canvas.centreOn((mouse.x - map.padding) / map.ratio + map.extent.x,
                                    (mouse.y - map.padding) / map.ratio + map.extent.y)
        }
        onPressed: mouse => go(mouse)
        onPositionChanged: mouse => go(mouse)
    }
}
