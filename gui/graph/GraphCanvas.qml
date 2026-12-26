// The graph surface: the view onto it, the pipes and the nodes.
//
// Coordinates
// -----------
//   viewport  clips, and owns the MouseArea the view is moved with
//     content  LAYOUT SPACE, which GraphLayout answers in. Zero-sized on purpose -- it is
//              a coordinate frame, not a box, so nothing has to know how large the graph is.
//
// `content.x/y` and `zoom` are the view. They are assigned by the handlers and never bound,
// and they are never saved: where somebody is looking is not part of the project.
// Everything inside content is positioned by arithmetic over graphX/graphY.
import QtQuick
import QtQuick.Shapes
import Quilt.Style
import Quilt.Controls

import krave

Item {
    id: viewport

    /// Emitted when a node card is double-clicked.
    signal renameRequested(int nodeId)

    readonly property alias content: content

    /// What the nodes are drawn as: a key of GraphLayout.looks.
    property string look: "names"
    readonly property var metrics: GraphLayout.looks[viewport.look]
    property bool squaredPipes: false

    property real zoom: 1
    readonly property real smallestZoom: 0.2
    readonly property real largestZoom: 2.5
    /// Has the view been moved by hand since it was last fitted? Until it has, it follows the
    /// size of the panel, which is still settling when a project opens.
    property bool viewMoved: false
    /// How much room fit() leaves around the graph.
    readonly property int margin: 22

    /// The box around every card, in layout space.
    property rect extent: Qt.rect(0, 0, 0, 0)

    /// The ids that are selected, to look one up in: { id: true }. Every card and every pipe
    /// asks, and going through the list for each would be the square of a large project.
    readonly property var selection: {
        const map = {}
        for (const id of nodeGraph.selectedIds)
            map[id] = true
        return map
    }

    /// What the pointer is on. A port counts before its card.
    property Item hoveredCard: null
    property Item hoveredPort: null

    // ------------------------------------------------------- in-flight link
    //
    // Held here rather than on the PortDot that started it, because every other
    // dot has to read it to decide whether it is a legal target -- which is what
    // lets the highlighting work with no hit testing at all.
    property bool linking: false
    property int linkFromId: 0
    property string linkKind: ""
    property point linkStart: Qt.point(0, 0)
    property point linkEnd: Qt.point(0, 0)
    /// The port the rubber band is currently snapped to, or null.
    property var linkTarget: null

    clip: true

    // ----------------------------------------------------------------- helpers

    /// Viewport coordinates -> layout space.
    function toLayout(x, y) {
        return Qt.point((x - content.x) / viewport.zoom, (y - content.y) / viewport.zoom)
    }

    /// The graphX/graphY for a new node with its card centred on this point of the viewport.
    function savedAt(x, y) {
        const at = viewport.toLayout(x, y)
        return GraphLayout.toSaved(at.x - viewport.metrics.width / 2,
                                   at.y - viewport.metrics.height / 2, viewport.metrics)
    }

    /// Put a node's card at (x, y) in layout space.
    function place(node, x, y) {
        const to = GraphLayout.toSaved(x, y, viewport.metrics)
        node.graphX = to.x
        node.graphY = to.y
    }

    function snapToGrid(node) {
        if (!node)
            return
        const at = GraphLayout.nodePos(node, viewport.metrics)
        const step = GraphLayout.snapStep
        viewport.place(node, Math.round(at.x / step) * step, Math.round(at.y / step) * step)
    }

    // ----------------------------------------------------------------- the view

    /// Zoom, and keep what is under (x, y) of the viewport under it.
    function zoomAt(to, x, y) {
        const next = Math.max(viewport.smallestZoom, Math.min(viewport.largestZoom, to))
        content.x = x - (x - content.x) * next / viewport.zoom
        content.y = y - (y - content.y) * next / viewport.zoom
        viewport.zoom = next
        viewport.viewMoved = true
    }

    function zoomToFull() {
        viewport.zoomAt(1, viewport.width / 2, viewport.height / 2)
        // On whole pixels, where the cards' edges are sharp.
        content.x = Math.round(content.x)
        content.y = Math.round(content.y)
    }

    function pan(dx, dy) {
        content.x += dx
        content.y += dy
        viewport.viewMoved = true
    }

    /// All of the graph, in the middle of the panel and as large as it goes -- but not so
    /// large that a project of three nodes opens on three billboards.
    function fit() {
        viewport.viewMoved = false
        viewport.measure()
        const box = viewport.extent
        if (box.width <= 0 || viewport.width <= 0 || viewport.height <= 0)
            return
        const room = viewport.margin * 2
        viewport.zoom = Math.max(viewport.smallestZoom,
                                 Math.min(1.25, (viewport.width - room) / box.width,
                                          (viewport.height - room) / box.height))
        content.x = Math.round(viewport.width / 2 - (box.x + box.width / 2) * viewport.zoom)
        content.y = Math.round(viewport.height / 2 - (box.y + box.height / 2) * viewport.zoom)
    }

    function measure() {
        let left = Infinity
        let top = Infinity
        let right = -Infinity
        let bottom = -Infinity
        for (let row = 0; row < nodeGraph.count; ++row) {
            const at = GraphLayout.nodePos(nodeGraph.nodeAt(row), viewport.metrics)
            left = Math.min(left, at.x)
            top = Math.min(top, at.y)
            right = Math.max(right, at.x + viewport.metrics.width)
            bottom = Math.max(bottom, at.y + viewport.metrics.height)
        }
        viewport.extent = nodeGraph.count > 0 ? Qt.rect(left, top, right - left, bottom - top)
                                              : Qt.rect(0, 0, 0, 0)
    }

    onWidthChanged: if (!viewport.viewMoved) viewport.fit()
    onHeightChanged: if (!viewport.viewMoved) viewport.fit()
    onMetricsChanged: viewport.viewMoved ? viewport.measure() : viewport.fit()

    Connections {
        target: nodeGraph
        // Once for all that happens in one turn of the event loop: a drag of eight nodes
        // writes sixteen numbers a frame.
        function onGraphChanged() { Qt.callLater(viewport.measure) }
    }

    /// Does anything read this node's output? Used to dim unconnected output dots.
    function hasConsumers(node) {
        if (!node)
            return false
        const edges = nodeGraph.connections
        for (let i = 0; i < edges.length; ++i) {
            if (edges[i].fromId === node.nodeId)
                return true
        }
        return false
    }

    // --------------------------------------------------------------- wiring

    function beginLink(fromId, kind, at) {
        viewport.linkFromId = fromId
        viewport.linkKind = kind
        viewport.linkStart = GraphLayout.outputPos(nodeGraph.nodeById(fromId), viewport.metrics)
        viewport.linkEnd = at
        viewport.linkTarget = null
        viewport.linking = true
    }

    function dragLink(at) {
        // 18 px on screen from a port still lands on it. Generous on purpose: this number is
        // most of what makes wiring feel good.
        const hit = GraphLayout.hitTestInput(nodeGraph, at.x, at.y, viewport.linkKind,
                                             viewport.linkFromId, viewport.metrics,
                                             18 / viewport.zoom)
        viewport.linkTarget = hit
        // Snap the band to the target's centre and go solid, so the drop is
        // confirmed before the button comes up rather than after.
        viewport.linkEnd = hit ? hit.pos : at
    }

    function finishLink() {
        const hit = viewport.linkTarget
        // canLink ran in QML for the preview and runs again here in C++, which is
        // the authoritative check -- it is what catches cycles, and the QML side
        // has no business reasoning about those.
        if (hit && nodeGraph.canLink(viewport.linkFromId, hit.nodeId, hit.port))
            nodeGraph.link(viewport.linkFromId, hit.nodeId, hit.port)
        viewport.cancelLink()
    }

    function cancelLink() {
        viewport.linking = false
        viewport.linkTarget = null
        viewport.linkFromId = 0
        viewport.linkKind = ""
    }

    function unlink(nodeId, port) {
        nodeGraph.unlink(nodeId, port)
    }

    Rectangle {
        anchors.fill: parent
        color: Appearance.colors.stage
    }

    // --------------------------------------------------------------------- pan
    //
    // FIRST child after the background, so it sits below `content` in z and only
    // sees presses the cards did not take. NodeCard's own MouseArea accepts
    // Qt.LeftButton only, so a MIDDLE press anywhere -- including over a card --
    // lands here and pans. That stacking IS the routing; there is no hit testing.
    //
    // Follows TimelinePanel's drag idiom (onPressed / onPositionChanged with a
    // `pressed` guard / onReleased / onCanceled), the one idiom Krave's own drags use.
    MouseArea {
        id: panArea

        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.MiddleButton
        cursorShape: panning ? Qt.ClosedHandCursor : Qt.ArrowCursor

        property bool panning: false
        property point origin: Qt.point(0, 0)
        property point startContent: Qt.point(0, 0)

        onPressed: (mouse) => {
            // A press in the graph means the user is done with whatever field had the
            // keyboard. Without this it would keep it, and the Delete meant for the node
            // just clicked would go to the field instead.
            viewport.forceActiveFocus(Qt.MouseFocusReason)
            if (mouse.button === Qt.MiddleButton) {
                panArea.panning = true
                panArea.origin = Qt.point(mouse.x, mouse.y)
                panArea.startContent = Qt.point(content.x, content.y)
            } else {
                // A left press on empty space deselects. Anything over a card never
                // reaches here.
                nodeGraph.selectedNodeId = 0
            }
        }
        onPositionChanged: (mouse) => {
            if (!panArea.panning || !pressed)
                return
            viewport.pan(panArea.startContent.x + (mouse.x - panArea.origin.x) - content.x,
                         panArea.startContent.y + (mouse.y - panArea.origin.y) - content.y)
        }
        onReleased: panArea.panning = false
        onCanceled: panArea.panning = false

        // Nothing over it asks for the wheel, so it gets here from on top of a card too.
        onWheel: (wheel) => {
            if (wheel.modifiers & Qt.ControlModifier) {
                viewport.zoomAt(viewport.zoom * Math.pow(1.2, wheel.angleDelta.y / 120),
                                wheel.x, wheel.y)
                return
            }
            // A trackpad says how many pixels it means. A wheel does not, and on X11 what is
            // here for one is not to be relied on; then it is 60 px to a notch.
            const exact = Qt.platform.pluginName !== "xcb"
                && (wheel.pixelDelta.x !== 0 || wheel.pixelDelta.y !== 0)
            let dx = exact ? wheel.pixelDelta.x : wheel.angleDelta.x / 2
            let dy = exact ? wheel.pixelDelta.y : wheel.angleDelta.y / 2
            // Some platforms turn Shift+wheel sideways before it gets here, and a trackpad
            // can go sideways by itself.
            if ((wheel.modifiers & Qt.ShiftModifier) && dx === 0) {
                dx = dy
                dy = 0
            }
            viewport.pan(dx, dy)
        }
    }

    // ------------------------------------------------------------ layout space
    Item {
        id: content

        x: 0
        y: 0
        width: 1
        height: 1
        scale: viewport.zoom
        transformOrigin: Item.TopLeft

        // Edges below the cards, so a wire passes behind a node rather than across
        // its name.
        Repeater {
            // A QVariantList that re-emits on topologyChanged ONLY, so the edge
            // delegates are rebuilt on a rewire and never on a drag. The curves
            // still follow a drag, because their geometry binds to graphX/graphY.
            model: nodeGraph.connections

            delegate: EdgeLink {
                required property var modelData
                edge: modelData
                canvas: viewport
            }
        }

        // The links to audio, dashed. Above the wires, because their labels are there to be
        // clicked. Rebuilt when a link is made or removed, not while one is being edited.
        Repeater {
            model: nodeGraph.driveLines

            delegate: DriveLine {
                required property var modelData
                line: modelData
                canvas: viewport
            }
        }

        // The rubber band sits above the edges and below the cards, so it passes
        // behind the node it is about to land on rather than across its name.
        Shape {
            id: rubberBand

            visible: viewport.linking
            preferredRendererType: Shape.CurveRenderer

            ShapePath {
                strokeColor: Appearance.colors.portColor(viewport.linkKind)
                strokeWidth: 2 / viewport.zoom
                fillColor: "transparent"
                capStyle: ShapePath.RoundCap
                // Dashed while it is going nowhere, solid the moment it snaps to a
                // port: free confirmation that the drop will land.
                strokeStyle: viewport.linkTarget ? ShapePath.SolidLine : ShapePath.DashLine
                dashPattern: [4, 4]

                PathSvg {
                    path: GraphLayout.pipePath(viewport.linkStart, viewport.linkEnd,
                                               viewport.squaredPipes, viewport.metrics)
                }
            }
        }

        Repeater {
            model: nodeGraph

            delegate: NodeCard {
                required property var nodeObject

                node: nodeObject
                canvas: viewport
            }
        }
    }

    // ---------------------------------------------------------------- tooltips
    //
    // One, out here, for every card and every port. A tooltip places itself by the size of
    // the item it is for, and in there that is not the size it has on screen.
    Item {
        id: tipAnchor

        readonly property Item what: viewport.hoveredPort ?? viewport.hoveredCard
        // Arithmetic, as everywhere: a port is an item on a card.
        readonly property point at: viewport.hoveredPort
            ? Qt.point(viewport.hoveredPort.parent.x + viewport.hoveredPort.x,
                       viewport.hoveredPort.parent.y + viewport.hoveredPort.y)
            : viewport.hoveredCard ? Qt.point(viewport.hoveredCard.x, viewport.hoveredCard.y)
                                   : Qt.point(0, 0)
        readonly property int around: viewport.hoveredPort ? 8 : 0

        x: content.x + tipAnchor.at.x * viewport.zoom - tipAnchor.around
        y: content.y + tipAnchor.at.y * viewport.zoom - tipAnchor.around
        width: (tipAnchor.what?.width ?? 0) * viewport.zoom + tipAnchor.around * 2
        height: (tipAnchor.what?.height ?? 0) * viewport.zoom + tipAnchor.around * 2

        Tip {
            text: tipAnchor.what?.tip ?? ""
            shown: tipAnchor.what !== null && !viewport.linking
            pressed: tipAnchor.what?.pressed ?? false
        }
    }

    // -------------------------------------------------------------- empty copy
    Label {
        anchors.centerIn: parent
        width: parent.width - viewport.margin * 2
        visible: nodeGraph.count === 0
        text: qsTr("The graph is empty.\nEvery project needs an Output node to render "
                   + "anything.")
        textStyle: "hint"
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
    }

    // A new document has its own positions, and the old view would very likely put
    // them off screen. All of it rather than leave the user looking at nothing.
    Connections {
        target: project
        function onLoaded() { viewport.fit() }
    }

    Component.onCompleted: viewport.fit()
}
