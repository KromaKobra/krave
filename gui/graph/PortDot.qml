// One port on a node card, and the grab handle for wiring it.
//
// Inputs are circles, the output is a rounded square -- shape says direction, so
// the colour is free to mean only one thing: the kind of data. An unconnected port
// is dimmed, which is what makes a missing wire visible without reading any labels.
//
// An item with no size, at the centre of the port. What is seen and what can be pressed are
// both laid out around that point, and are not the same size.
import QtQuick
import Quilt.Style

import krave

Item {
    id: dot

    required property var node
    required property var canvas
    /// A port record from NodeGraph.portsFor(), or a synthetic one for the output.
    required property var port
    required property bool isOutput
    /// How far it is to the next port on this edge.
    required property real gap

    readonly property var look: dot.canvas.metrics
    readonly property real zoom: dot.canvas.zoom
    readonly property bool pressed: area.pressed

    readonly property color kindColor: Appearance.colors.portColor(dot.port.kind)
    readonly property bool connected: {
        // Read for its notify signal. sourceId is a method and has none of its own, so the
        // answer would stay what it was when the card was made -- which on a new project or
        // an undo is before its pipes are there.
        const wires = nodeGraph.connections
        if (!dot.node || !wires)
            return false
        return dot.isOutput ? dot.canvas.hasConsumers(dot.node)
                            : dot.node.sourceId(dot.port.name) !== 0
    }

    /// Would a drop here land? Answered WITHOUT hit-testing: each dot asks whether
    /// it accepts what is currently being dragged, so the compatible ones swell and
    /// everything else dims with no coordinate maths involved at all.
    readonly property bool compatible:
        dot.canvas.linking && !dot.isOutput
        && dot.port.accepts.indexOf(dot.canvas.linkKind) >= 0
        && dot.node.nodeId !== dot.canvas.linkFromId

    /// Dim what a drop cannot reach, so the legal targets are the only lit thing.
    readonly property bool dimmed: dot.canvas.linking && !dot.compatible

    /// A REQUIRED input with nothing plugged in: the node has no data and will
    /// produce nothing, and that should be visible from the graph rather than only
    /// from the inspector.
    ///
    /// Required, not merely unconnected. A spectrum with nothing on its visual
    /// input is just the bottom of the chain -- completely normal -- and flagging
    /// that would put a warning on almost every graph and teach people to ignore
    /// the marker entirely.
    readonly property bool starved:
        !dot.isOutput && dot.port.required === true && !dot.connected && !dot.canvas.linking

    /// What the tooltip says.
    readonly property string tip:
        dot.isOutput ? qsTr("%1 output — drag to connect")
                           .arg(NodeTypes.title(dot.node?.typeId ?? ""))
        : dot.connected ? qsTr("%1 input — drag off to move or disconnect").arg(dot.port.label)
        : dot.starved ? qsTr("%1 input — not connected, so this node has nothing "
                             + "to work with").arg(dot.port.label)
                      : qsTr("%1 input — not connected").arg(dot.port.label)

    opacity: dot.dimmed ? 0.3 : 1.0

    Behavior on opacity { NumberAnimation { duration: Theme.motion.durationFast } }

    // Warning ring around a starved input.
    Rectangle {
        x: -width / 2
        y: -height / 2
        visible: dot.starved
        width: mark.width * 2
        height: width
        radius: width / 2
        color: "transparent"
        border.width: 1 / Math.min(1, dot.zoom)
        border.color: Theme.alpha(Theme.palette.warning, 0.5)
    }

    Rectangle {
        id: mark

        x: -width / 2
        y: -height / 2
        // Three and a half pixels on screen at the least, or a large graph seen whole has no
        // ports. Larger, and they stand in front of the names.
        width: Math.max(GraphLayout.portRadius * 2, 3.5 / dot.zoom)
        height: width
        // Swelling a compatible target is what makes the drop feel aimed rather than
        // dropped, and it costs no hit testing to decide.
        scale: dot.compatible ? 1.45 : 1.0
        radius: dot.isOutput ? 2 : width / 2
        color: dot.connected || dot.compatible ? dot.kindColor : Theme.palette.surface
        border.width: dot.connected || dot.compatible ? 0 : 1.5
        border.color: dot.starved ? Theme.palette.warning : Theme.alpha(dot.kindColor, 0.55)

        Behavior on scale { NumberAnimation { duration: Theme.motion.durationFast } }
        Behavior on color { ColorAnimation { duration: Theme.motion.durationFast } }
    }

    // Its node was deleted, or undone away, with a pipe in hand. There will be no release.
    Component.onDestruction: if (area.pressed && dot.canvas) dot.canvas.cancelLink()

    // ------------------------------------------------------------------ wiring
    //
    // TimelinePanel's drag idiom again: press / positionChanged guarded on
    // `pressed` / released / canceled. LeftButton only, so a middle press still
    // falls through to the pan area.
    //
    // Its reach is in pixels on screen, so that wiring takes no more aim zoomed out than in:
    // ten to either side, twelve away from the card, eight into it. But never past halfway to
    // the next port or to the card above or below, and never more than a third into its own,
    // or there would be nothing left of a small card to take hold of.
    MouseArea {
        id: area

        readonly property real least: mark.width / 2
        readonly property real sideways: Math.min(Math.max(10 / dot.zoom, area.least), dot.gap / 2)
        readonly property real outwards: Math.min(Math.max(12 / dot.zoom, area.least),
                                                  (dot.look.row - dot.look.height) / 2)
        readonly property real inwards: Math.min(Math.max(8 / dot.zoom, area.least),
                                                 dot.look.height * 0.3)

        x: -area.sideways
        y: dot.isOutput ? -area.inwards : -area.outwards
        width: area.sideways * 2
        height: area.inwards + area.outwards
        hoverEnabled: true
        onContainsMouseChanged: {
            if (area.containsMouse)
                dot.canvas.hoveredPort = dot
            else if (dot.canvas.hoveredPort === dot)
                dot.canvas.hoveredPort = null
        }
        acceptedButtons: Qt.LeftButton
        cursorShape: Qt.CrossCursor

        onPressed: (mouse) => {
            // Before anything is taken out: moving a pipe is a pipe gone and a pipe made, and
            // one thing to undo.
            history.begin(dot)
            const at = mapToItem(dot.canvas.content, mouse.x, mouse.y)
            if (dot.isOutput) {
                dot.canvas.beginLink(dot.node.nodeId, dot.port.kind, at)
                return
            }

            // Pressing an already-connected input GRABS the existing edge and
            // re-drags it from its original source. Releasing over empty space
            // leaves it disconnected, so one gesture gives both "move this
            // connection" and "delete this connection" -- which is what every CAD
            // and node tool trains people to expect.
            const source = dot.node.sourceId(dot.port.name)
            if (source === 0)
                return
            // The band's kind comes from the SOURCE's output, not from this port.
            // They usually match, but a mask input (kind "mask") accepts a visual
            // output -- and dragging off one has to offer visual inputs as targets.
            const kind = nodeGraph.outputKindFor(nodeGraph.nodeById(source).typeId)
            dot.canvas.unlink(dot.node.nodeId, dot.port.name)
            dot.canvas.beginLink(source, kind, at)
        }

        onPositionChanged: (mouse) => {
            if (!pressed || !dot.canvas.linking)
                return
            dot.canvas.dragLink(mapToItem(dot.canvas.content, mouse.x, mouse.y))
        }

        onReleased: {
            dot.canvas.finishLink()
            history.end(dot)
        }
        onCanceled: {
            dot.canvas.cancelLink()
            history.end(dot)
        }
    }
}
