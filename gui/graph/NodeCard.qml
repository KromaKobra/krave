// One node: a rectangle with a typed port on each edge it uses.
//
// x and y are BOUND to node.graphX/graphY and must stay bound. See the drag
// handler below for what assigning them instead would cost.
import QtQuick
import Quilt.Style
import Quilt.Controls

import krave

Part {
    id: card

    /// The Node this card shows. Never null in practice -- the Repeater's model
    /// only produces live nodes -- but every binding tolerates it anyway.
    required property var node
    /// The GraphCanvas, for selection and the in-flight link state.
    required property var canvas

    readonly property bool selected: card.node && card.node.nodeId === nodeGraph.selectedNodeId
    readonly property string outputKind:
        card.node ? nodeGraph.outputKindFor(card.node.typeId) : ""
    readonly property var inputPorts: card.node ? nodeGraph.portsFor(card.node.typeId) : []
    readonly property bool isOutputNode: card.node && card.node.typeId === "output"
    readonly property bool hidden:
        card.node && card.node.layerVisible !== undefined && !card.node.layerVisible

    // Bindings, not assignments. GraphLayout's header comment explains why every
    // endpoint in the editor is arithmetic over these two numbers.
    x: card.node ? card.node.graphX : 0
    y: card.node ? card.node.graphY : 0
    width: GraphLayout.nodeWidth
    height: GraphLayout.nodeHeight

    // The theme's "nodeCard" says what these look like. Selection is a RING there, never
    // a fill: `accent` is a near neighbour of portVisual, and an accent-filled card would
    // be hard to tell from a node whose visual port is lit up. The Output gets a stronger
    // resting edge because it is the root of the render.
    kind: Part.Panel
    name: "nodeCard"
    checked: card.selected
    hovered: cardHover.hovered
    marked: card.isOutputNode && !cardHover.hovered

    HoverHandler { id: cardHover }

    // ------------------------------------------------------------------ header
    //
    // Rounded at the top only, so it reads as a band of the card rather than as a pill
    // floating inside it.
    Box {
        id: header

        anchors { left: parent.left; right: parent.right; top: parent.top; margins: 1 }
        height: GraphLayout.nodeHeaderHeight - 1
        topLeftRadius: 7
        topRightRadius: 7
        color: Theme.alpha(Theme.palette.text, 0.05)
    }
    Rectangle {
        anchors { left: parent.left; right: parent.right; top: header.bottom; margins: 1; topMargin: 0 }
        height: 1
        color: Theme.palette.border
    }

    Icon {
        id: glyph
        x: Theme.metrics.spacing
        anchors.verticalCenter: header.verticalCenter
        name: card.node ? NodeTypes.icon(card.node.typeId) : ""
        color: Theme.alpha(card.selected ? Theme.palette.accent : Theme.palette.textSecondary,
                           card.hidden ? 0.4 : 1)
    }
    Label {
        anchors { left: glyph.right; leftMargin: 6; right: parent.right
                  rightMargin: Theme.metrics.spacing; verticalCenter: header.verticalCenter }
        text: card.node ? NodeTypes.title(card.node.typeId) : ""
        textStyle: "kicker"
        elide: Text.ElideRight
    }

    // -------------------------------------------------------------------- name
    Label {
        anchors { left: parent.left; leftMargin: Theme.metrics.spacing
                  right: hiddenMark.visible ? hiddenMark.left : parent.right
                  rightMargin: Theme.metrics.spacing
                  top: header.bottom; bottom: parent.bottom }
        verticalAlignment: Text.AlignVCenter
        text: card.node ? card.node.name : ""
        textStyle: card.hidden ? "secondary" : "body"
        font.weight: card.selected ? Font.Medium : Font.Normal
        elide: Text.ElideRight
    }

    Icon {
        id: hiddenMark
        anchors { right: parent.right; rightMargin: Theme.metrics.spacing
                  bottom: parent.bottom; bottomMargin: 6 }
        visible: card.hidden
        name: "eye-off"
        size: 12
        color: Theme.palette.textTertiary
    }

    // ------------------------------------------------------------------- ports
    //
    // Inputs along the top edge, the single output centred on the bottom. Both sit
    // OUTSIDE the card's bounds by half a dot, so an edge meets the border rather
    // than disappearing under it -- hence clip staying false.
    Repeater {
        model: card.inputPorts

        delegate: PortDot {
            required property var modelData
            required property int index

            node: card.node
            canvas: card.canvas
            port: modelData
            isOutput: false
            x: GraphLayout.nodeWidth * (index + 1) / (card.inputPorts.length + 1) - width / 2
            y: -height / 2
        }
    }

    PortDot {
        visible: card.outputKind !== ""
        node: card.node
        canvas: card.canvas
        port: ({ name: "out", kind: card.outputKind, accepts: [] })
        isOutput: true
        x: GraphLayout.nodeWidth / 2 - width / 2
        y: GraphLayout.nodeHeight - height / 2
    }

    // -------------------------------------------------------------- select/drag
    //
    // Left button only, so a MIDDLE press over a node is rejected here and falls
    // through to the pan MouseArea beneath the whole content layer. That is the
    // entire routing mechanism -- no hit-test special cases anywhere.
    MouseArea {
        id: dragArea

        anchors.fill: parent
        // Port dots straddle the top and bottom edges by half their 20 px hit area,
        // and this MouseArea is stacked above them. Inset by that half or the drag
        // handler eats the bottom of every port.
        anchors.topMargin: GraphLayout.portRadius * 2
        anchors.bottomMargin: GraphLayout.portRadius * 2
        acceptedButtons: Qt.LeftButton
        cursorShape: Qt.SizeAllCursor

        /// Cursor position in graph space at the moment of the press.
        property point grab: Qt.point(0, 0)
        property real startX: 0
        property real startY: 0

        onPressed: (mouse) => {
            card.canvas.forceActiveFocus(Qt.MouseFocusReason)
            nodeGraph.selectedNodeId = card.node.nodeId
            // mapToItem is fine HERE: a handler runs once, it is not a binding.
            dragArea.grab = mapToItem(card.canvas.content, mouse.x, mouse.y)
            dragArea.startX = card.node.graphX
            dragArea.startY = card.node.graphY
            // The whole drag is one thing to undo, and the snap at the end of it too.
            history.begin(card)
        }

        // Deliberately NOT drag.target. That assigns card.x/card.y directly, which
        // permanently destroys the `x: node.graphX` binding above -- the node would
        // move on screen, nothing would be written to the model, and it would snap
        // back the moment anything re-evaluated or the project reloaded.
        //
        // mapToItem(content, ...) is correct even though the card is moving under
        // the cursor: the card moved by d, so mouse.x dropped by d while card.x
        // rose by d, and the sum is still the true graph-space cursor position.
        onPositionChanged: (mouse) => {
            if (!pressed)
                return
            const p = mapToItem(card.canvas.content, mouse.x, mouse.y)
            card.node.graphX = dragArea.startX + (p.x - dragArea.grab.x)
            card.node.graphY = dragArea.startY + (p.y - dragArea.grab.y)
        }

        // Snap on release only. Snapping during the drag makes the node feel
        // notchy and makes the edges twitch with it.
        onReleased: {
            card.canvas.snapToGrid(card.node)
            history.end(card)
        }
        onCanceled: history.end(card)

        onDoubleClicked: card.canvas.renameRequested(card.node.nodeId)
    }
}
