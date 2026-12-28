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
    /// The background was right-clicked, at this point of it.
    signal menuRequested(real x, real y)

    readonly property alias content: content

    /// What the nodes are drawn as: a key of GraphLayout.looks. setLook() is how the user
    /// changes it.
    property string look: GraphSettings.firstLook
    readonly property var metrics: GraphLayout.looks[viewport.look]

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
    ///
    /// While a box is being drawn, what it would select. It is only selected once it is let
    /// go: until then the settings on show would be built and thrown away for every card the
    /// box runs over.
    readonly property var selection: {
        if (viewport.boxed)
            return viewport.boxed
        const map = {}
        for (const id of nodeGraph.selectedIds)
            map[id] = true
        return map
    }

    // ---------------------------------------------------------- gestures
    //
    // Both are held here and not by the card or the area that was pressed: they are about
    // several cards, and the one that was pressed may be gone before they end.

    /// How far the mouse goes, on screen, before a press is a drag. A hand moves a pixel or
    /// two while it clicks.
    readonly property int dragThreshold: 4
    /// The nodes being moved and where they were, the one that is held first:
    /// [{ id, graphX, graphY }]. Null when none are.
    property var moving: null
    /// The box being drawn, in layout space, and { id: true } for what it touches.
    property rect box: Qt.rect(0, 0, 0, 0)
    property var boxed: null

    /// What the pointer is on. A port counts before its card.
    property Item hoveredCard: null
    property Item hoveredPort: null
    /// The node under the pointer, by its card or by one of its ports, or 0.
    readonly property int hoveredId: (viewport.hoveredPort ?? viewport.hoveredCard)?.node?.nodeId ?? 0
    /// The node it rests on, which the canvas then shows the element of. 0 for none, and in the
    /// middle of a gesture: then the user is looking at the graph.
    property int pointedId: 0
    readonly property bool busy: viewport.linking || viewport.moving !== null
                                 || viewport.boxed !== null

    onHoveredIdChanged: rest.restart()
    onBusyChanged: {
        if (viewport.busy)
            viewport.pointedId = 0
        rest.restart()
    }

    Timer {
        id: rest

        // The canvas should not flash as the pointer crosses the graph on its way somewhere. Once
        // it does show something, the next node is there at once, and the gap in between two
        // nodes is crossed without the whole picture coming back for a moment.
        interval: viewport.pointedId === 0 ? 200 : viewport.hoveredId !== 0 ? 40 : 120
        onTriggered: if (!viewport.busy) viewport.pointedId = viewport.hoveredId
    }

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

    /// The graphX/graphY for a new node with its corner at this point of the viewport, or at
    /// the nearest step of the grid.
    function savedAt(x, y) {
        const at = viewport.snapped(viewport.toLayout(x, y))
        return GraphLayout.toSaved(at.x, at.y, viewport.metrics)
    }

    /// Where a card at `at` lands when it is let go.
    function snapped(at) {
        const look = viewport.metrics
        return GraphSettings.snap ? Qt.point(Math.round(at.x / look.stepX) * look.stepX,
                                             Math.round(at.y / look.stepY) * look.stepY)
                                  : at
    }

    /// How far to move nodes at `places`, [{ graphX, graphY }], so that they lie on no card:
    /// the nearest there is to where they are, or to the middle of the view if that is not on
    /// show. In saved coordinates.
    function roomFor(places) {
        const look = viewport.metrics
        const cards = places.map(place => GraphLayout.nodePos(place, look))
        const left = Math.min(...cards.map(card => card.x))
        const top = Math.min(...cards.map(card => card.y))
        const width = Math.max(...cards.map(card => card.x)) + look.width - left
        const height = Math.max(...cards.map(card => card.y)) + look.height - top

        let from = Qt.point(0, 0)
        const view = viewport.toLayout(0, 0)
        const viewEnd = viewport.toLayout(viewport.width, viewport.height)
        const middle = Qt.point(left + width / 2, top + height / 2)
        if (middle.x < view.x || middle.x > viewEnd.x || middle.y < view.y || middle.y > viewEnd.y) {
            const corner = viewport.snapped(Qt.point((view.x + viewEnd.x - width) / 2,
                                                     (view.y + viewEnd.y - height) / 2))
            from = Qt.point(corner.x - left, corner.y - top)
        }

        const others = []
        for (let row = 0; row < nodeGraph.count; ++row)
            others.push(GraphLayout.nodePos(nodeGraph.nodeAt(row), look))
        const isFree = by => !cards.some(card => others.some(
            other => Math.abs(card.x + by.x - other.x) < look.width
                     && Math.abs(card.y + by.y - other.y) < look.height))

        // Whole steps of the grid, so that what lay on it still does. Further back or up counts
        // as further away, because the graph is read to the right and down.
        const steps = []
        for (let i = -8; i <= 8; ++i) {
            for (let j = -8; j <= 8; ++j) {
                const x = i * look.stepX
                const y = j * look.stepY
                steps.push({ x: from.x + x, y: from.y + y,
                             far: Math.hypot(x, y) * (i < 0 || j < 0 ? 1.5 : 1) })
            }
        }
        steps.sort((a, b) => a.far - b.far)
        let by = steps.find(isFree)
        if (!by) {
            // Half the graph was copied, say. To the right of everything there is always room.
            const right = Math.max(...others.map(other => other.x)) + look.column
            by = { x: Math.ceil((right - left) / look.stepX) * look.stepX, y: 0 }
        }
        return GraphLayout.toSavedDistance(by.x, by.y, look)
    }

    // ---------------------------------------------------------------- moving

    /// Take hold of node `held`, and of all that are selected with it.
    function beginMove(held) {
        const start = id => {
            const node = nodeGraph.nodeById(id)
            return { id: id, graphX: node.graphX, graphY: node.graphY }
        }
        viewport.moving = [held, ...nodeGraph.selectedIds.filter(id => id !== held)].map(start)
    }

    /// Put them (dx, dy) away from where they were, in layout space.
    function moveBy(dx, dy) {
        const by = GraphLayout.toSavedDistance(dx, dy, viewport.metrics)
        for (const start of viewport.moving) {
            // One may have been deleted, or undone, with the button still down.
            const node = nodeGraph.nodeById(start.id)
            if (node) {
                node.graphX = start.graphX + by.x
                node.graphY = start.graphY + by.y
            }
        }
    }

    /// Let go. The held one lands on the grid and the rest go the same way as it, so that how
    /// they lie to each other survives.
    ///
    /// Snapped here and not on the way: that makes a node feel notchy, and the pipes twitch
    /// with it.
    function endMove() {
        const held = viewport.moving ? nodeGraph.nodeById(viewport.moving[0].id) : null
        if (held) {
            const from = GraphLayout.nodePos(viewport.moving[0], viewport.metrics)
            const to = viewport.snapped(GraphLayout.nodePos(held, viewport.metrics))
            viewport.moveBy(to.x - from.x, to.y - from.y)
        }
        viewport.moving = null
    }

    // ------------------------------------------------------------------ the look

    /// Draw the nodes another way, and the same next time this project is opened.
    ///
    /// What was in the middle of the panel stays there: the same positions are further apart in
    /// one look than in another.
    function setLook(look) {
        if (look === viewport.look || !GraphLayout.looks[look])
            return
        const at = viewport.toLayout(viewport.width / 2, viewport.height / 2)
        const middle = GraphLayout.toSaved(at.x, at.y, viewport.metrics)
        viewport.look = look
        if (viewport.viewMoved) {
            const now = GraphLayout.nodePos({ graphX: middle.x, graphY: middle.y },
                                            viewport.metrics)
            viewport.centreOn(now.x, now.y)
        }
        GraphSettings.rememberLook(project.filePath, look)
    }

    // -------------------------------------------------------------- box select

    /// Mark every card the box between two points touches. `kept` are marked besides.
    function drawBox(a, b, kept) {
        viewport.box = Qt.rect(Math.min(a.x, b.x), Math.min(a.y, b.y),
                               Math.abs(b.x - a.x), Math.abs(b.y - a.y))
        const marked = {}
        for (const id of kept)
            marked[id] = true
        for (let row = 0; row < nodeGraph.count; ++row) {
            const node = nodeGraph.nodeAt(row)
            const at = GraphLayout.nodePos(node, viewport.metrics)
            if (at.x < viewport.box.right && at.x + viewport.metrics.width > viewport.box.left
                    && at.y < viewport.box.bottom
                    && at.y + viewport.metrics.height > viewport.box.top)
                marked[node.nodeId] = true
        }
        viewport.boxed = marked
    }

    function selectBox() {
        nodeGraph.selectedIds = Object.keys(viewport.boxed).map(Number)
        viewport.boxed = null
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

    /// Bring (x, y) of layout space to the middle of the panel.
    function centreOn(x, y) {
        viewport.pan(viewport.width / 2 - x * viewport.zoom - content.x,
                     viewport.height / 2 - y * viewport.zoom - content.y)
    }

    /// Bring this node to the middle of the panel, if any of it cannot be seen. The zoom is the
    /// user's.
    function reveal(nodeId) {
        const node = nodeGraph.nodeById(nodeId)
        if (!node || viewport.width <= 0 || viewport.height <= 0)
            return
        const at = GraphLayout.nodePos(node, viewport.metrics)
        const from = viewport.toLayout(0, 0)
        const to = viewport.toLayout(viewport.width, viewport.height)
        if (at.x < from.x || at.y < from.y || at.x + viewport.metrics.width > to.x
                || at.y + viewport.metrics.height > to.y)
            viewport.centreOn(at.x + viewport.metrics.width / 2,
                              at.y + viewport.metrics.height / 2)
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
    GraphGrid {
        anchors.fill: parent
        canvas: viewport
    }

    // Gives up the box that is being drawn, or else selects nothing.
    Keys.onEscapePressed: {
        if (panArea.boxing)
            panArea.stop()
        else
            nodeGraph.selectedIds = []
    }

    // ------------------------------------------------------------ pan and box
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
        acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
        cursorShape: panning ? Qt.ClosedHandCursor : Qt.ArrowCursor

        property bool panning: false
        property point origin: Qt.point(0, 0)
        property point startContent: Qt.point(0, 0)
        /// A left press on empty space, which is a box once it has gone far enough. Its corner
        /// is in layout space, where it stays when the view is moved under it.
        property bool boxing: false
        property point corner: Qt.point(0, 0)
        /// What stays selected besides what the box touches: with Shift, all that was.
        property var kept: []

        onPressed: (mouse) => {
            // A press in the graph means the user is done with whatever field had the
            // keyboard. Without this it would keep it, and the Delete meant for the node
            // just clicked would go to the field instead.
            viewport.forceActiveFocus(Qt.MouseFocusReason)
            if (mouse.button === Qt.RightButton) {
                // Not in the middle of another gesture.
                if (!panArea.panning && !panArea.boxing)
                    viewport.menuRequested(mouse.x, mouse.y)
                return
            }
            panArea.origin = Qt.point(mouse.x, mouse.y)
            if (mouse.button === Qt.MiddleButton) {
                panArea.panning = true
                panArea.startContent = Qt.point(content.x, content.y)
            } else {
                // Anything over a card never reaches here.
                panArea.boxing = true
                panArea.corner = viewport.toLayout(mouse.x, mouse.y)
                panArea.kept = mouse.modifiers & (Qt.ShiftModifier | Qt.ControlModifier)
                    ? nodeGraph.selectedIds : []
            }
        }
        onPositionChanged: (mouse) => {
            if (!pressed)
                return
            if (panArea.boxing) {
                if (viewport.boxed
                        || Math.hypot(mouse.x - panArea.origin.x, mouse.y - panArea.origin.y)
                            >= viewport.dragThreshold)
                    viewport.drawBox(panArea.corner, viewport.toLayout(mouse.x, mouse.y),
                                     panArea.kept)
                return
            }
            if (!panArea.panning)
                return
            viewport.pan(panArea.startContent.x + (mouse.x - panArea.origin.x) - content.x,
                         panArea.startContent.y + (mouse.y - panArea.origin.y) - content.y)
        }
        onReleased: {
            if (viewport.boxed)
                viewport.selectBox()
            else if (panArea.boxing)
                nodeGraph.selectedIds = panArea.kept
            panArea.stop()
        }
        onCanceled: panArea.stop()

        function stop() {
            panArea.panning = false
            panArea.boxing = false
            viewport.boxed = null
        }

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
                                               GraphSettings.squaredPipes, viewport.metrics)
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

    OverviewMap {
        anchors { right: parent.right; bottom: parent.bottom; margins: 10 }
        canvas: viewport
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
            shown: tipAnchor.what !== null && !viewport.linking && !viewport.moving
            pressed: tipAnchor.what?.pressed ?? false
        }
    }

    // The box, over the cards it is picking.
    Rectangle {
        visible: viewport.boxed !== null
        x: content.x + viewport.box.x * viewport.zoom
        y: content.y + viewport.box.y * viewport.zoom
        width: viewport.box.width * viewport.zoom
        height: viewport.box.height * viewport.zoom
        color: Theme.alpha(Theme.palette.accent, 0.10)
        border.width: 1
        border.color: Theme.alpha(Theme.palette.accent, 0.70)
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
        function onLoaded() { viewport.open() }
        // Also under another name, which takes the look along.
        function onSaved() { GraphSettings.rememberLook(project.filePath, viewport.look) }
    }

    function open() {
        viewport.look = GraphSettings.lookOf(project.filePath)
        viewport.fit()
    }

    Component.onCompleted: viewport.open()
}
