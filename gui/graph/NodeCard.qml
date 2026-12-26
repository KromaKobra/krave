// One node: a small card with a typed port on each edge it uses. What is on it is up to the
// look: a coloured edge and a name, or a picture beside the name or over it.
//
// x and y are BOUND to node.graphX/graphY and must stay bound. See the drag
// handler below for what assigning them instead would cost.
//
// Everything here is in the graph's layout space, which the view scales. What must not
// shrink with it -- the selection ring, the name, the room to grab a port -- is divided by
// the zoom to come out the same on screen.
import QtQuick
import Quilt.Style
import Quilt.Controls

import krave

Part {
    id: card

    /// The Node this card shows. Never null in practice -- the Repeater's model
    /// only produces live nodes -- but every binding tolerates it anyway.
    required property var node
    /// The GraphCanvas, for the look, the zoom, the selection and the in-flight link.
    required property var canvas

    readonly property var look: card.canvas.metrics
    readonly property real zoom: card.canvas.zoom

    readonly property bool selected:
        card.node !== null && card.canvas.selection[card.node.nodeId] === true
    readonly property string outputKind:
        card.node ? nodeGraph.outputKindFor(card.node.typeId) : ""
    readonly property var inputPorts: card.node ? nodeGraph.portsFor(card.node.typeId) : []
    readonly property bool isOutputNode: card.node && card.node.typeId === "output"
    readonly property bool hidden:
        card.node && card.node.layerVisible !== undefined && !card.node.layerVisible
    /// What the node puts out, as a colour. The Output puts out nothing and takes that of
    /// the picture, which is what it is given.
    readonly property color kindColor: Appearance.colors.portColor(card.outputKind)

    /// Whether any of it is in the panel, and the panel is not behind another. Arithmetic, like
    /// everything here: mapToItem would be right once and then never again.
    readonly property bool inView: card.canvas.visible
        && card.canvas.content.x + (card.x + card.width) * card.zoom > 0
        && card.canvas.content.x + card.x * card.zoom < card.canvas.width
        && card.canvas.content.y + (card.y + card.height) * card.zoom > 0
        && card.canvas.content.y + card.y * card.zoom < card.canvas.height

    readonly property bool pictured: card.look.beside > 0 || card.look.above > 0

    /// What the tooltip says. The type is nowhere on the card, and the name may be cut short.
    readonly property string tip: {
        if (!card.node)
            return ""
        const type = NodeTypes.title(card.node.typeId)
        return card.node.name === type ? type : qsTr("%1 · %2").arg(card.node.name).arg(type)
    }
    readonly property bool pressed: dragArea.pressed
    readonly property Item nameLabel: nameLabel

    // Bindings, not assignments. GraphLayout's header comment explains why every
    // endpoint in the editor is arithmetic over these two numbers.
    readonly property point at: GraphLayout.nodePos(card.node, card.look)
    x: card.at.x
    y: card.at.y
    width: card.look.width
    height: card.look.height

    // The theme's "nodeCard" says what these look like. The Output gets a stronger
    // resting edge because it is the root of the render.
    kind: Part.Panel
    name: "nodeCard"
    hovered: cardHover.hovered
    marked: card.isOutputNode && !cardHover.hovered

    HoverHandler {
        id: cardHover
        onHoveredChanged: {
            if (cardHover.hovered)
                card.canvas.hoveredCard = card
            else if (card.canvas.hoveredCard === card)
                card.canvas.hoveredCard = null
        }
    }

    // -------------------------------------------------------------------- face
    //
    // The coloured edge is a whole card in that colour with the card's own surface laid over
    // the rest of it. A strip four pixels wide could not follow a corner rounder than itself.
    Rectangle {
        anchors.fill: parent
        anchors.margins: 1
        radius: 6
        color: Theme.alpha(card.kindColor, card.hidden ? 0.4 : 1)
    }
    Rectangle {
        id: face

        // Three pixels on screen at the least: zoomed out, this colour is most of what a card
        // that is only a name still says. Beside a picture it is a line.
        readonly property real edge: card.pictured ? Math.max(2, 1.5 / card.zoom)
                                                   : Math.max(4, 3 / card.zoom)

        anchors.fill: parent
        anchors.margins: 1
        anchors.leftMargin: card.look.above > 0 ? 1 : 1 + card.look.beside + face.edge
        anchors.topMargin: card.look.above > 0 ? card.height - 1 - nameLabel.strip : 1
        topRightRadius: card.look.above > 0 ? 0 : 6
        bottomRightRadius: 6
        bottomLeftRadius: card.look.above > 0 ? 6 : 0
        color: Theme.palette.surface
    }

    Loader {
        active: card.pictured
        x: 1
        y: 1
        width: card.look.above > 0 ? card.width - 2 : card.look.beside
        height: card.look.above > 0
            ? card.height - 2 - (nameLabel.strip > 0 ? nameLabel.strip + face.edge : 0)
            : card.height - 2

        sourceComponent: CardPicture {
            node: card.node
            inView: card.inView
            zoom: card.zoom
            corners: card.look.above > 0
                ? { topLeft: 6, topRight: 6, bottomLeft: nameLabel.strip > 0 ? 0 : 6 }
                : { topLeft: 6, topRight: 0, bottomLeft: 6 }
        }
    }

    Icon {
        id: glyph

        // Too small to be told apart is only in the way of the name.
        visible: !card.pictured && glyph.size * card.zoom >= 8
        anchors { left: face.left; leftMargin: 6; verticalCenter: parent.verticalCenter }
        size: 14
        name: card.node ? NodeTypes.icon(card.node.typeId) : ""
        color: Theme.alpha(card.kindColor, card.hidden ? 0.4 : 1)
    }

    Label {
        id: nameLabel

        // Never under 8.5 px on screen. It gets fewer words in rather than words nobody can
        // read, down to where the card is lower than one line of them.
        readonly property int size: Math.max(11, Math.ceil(8.5 / card.zoom))
        /// Under a picture: how much of the card is the name's. It takes from the picture what
        /// it needs, up to where the picture would be the smaller part.
        readonly property real strip: {
            const height = Math.max(card.look.height - card.look.above - 4, nameLabel.size * 1.35)
            return card.look.above > 0 && height <= card.look.height * 0.45 ? height : 0
        }

        visible: card.look.above > 0 ? nameLabel.strip > 0 : nameLabel.size <= card.look.height
        anchors { left: glyph.visible ? glyph.right : face.left; leftMargin: glyph.visible ? 6 : 4
                  right: hiddenMark.visible && !card.pictured ? hiddenMark.left : face.right
                  rightMargin: 4
                  verticalCenter: face.verticalCenter }
        horizontalAlignment: card.look.above > 0 ? Text.AlignHCenter : Text.AlignLeft
        text: card.node ? card.node.name : ""
        textStyle: card.hidden ? "secondary" : "body"
        font.pixelSize: nameLabel.size
        font.weight: card.selected ? Font.Medium : Font.Normal
        // Native text is set for one size of pixel, and comes out blurred at any other zoom.
        renderType: Text.QtRendering
        // Set tight, or two lines are taller than the card and end up behind its ports.
        lineHeightMode: Text.FixedHeight
        lineHeight: nameLabel.size * 1.08
        maximumLineCount: nameLabel.lineHeight * 2 <= face.height ? 2 : 1
        wrapMode: nameLabel.maximumLineCount > 1 ? Text.Wrap : Text.NoWrap
        elide: Text.ElideRight
    }

    Icon {
        id: hiddenMark

        visible: card.hidden
        // On the picture, which is dimmed for the same reason, or else at the end of the name.
        x: card.look.beside > 0 ? 1 + (card.look.beside - width) / 2
         : card.look.above > 0 ? (card.width - width) / 2
         : card.width - width - 5
        y: ((card.look.above > 0 ? card.height - nameLabel.strip : card.height) - height) / 2
        name: "eye-off"
        size: Math.min(card.look.height * 0.6, Math.max(12, 9 / card.zoom))
        color: card.pictured ? Theme.palette.text : Theme.palette.textTertiary
    }

    // Selection is a RING, never a fill: `accent` is a near neighbour of portVisual, and an
    // accent-filled card would be hard to tell from a node whose visual port is lit up.
    Rectangle {
        visible: card.selected
        anchors.fill: parent
        anchors.margins: -border.width / 2
        radius: 7 + border.width / 2
        color: "transparent"
        border.width: 2 / card.zoom
        border.color: Theme.palette.accent
    }

    // -------------------------------------------------------------- select/drag
    //
    // Left button only, so a MIDDLE press over a node is rejected here and falls
    // through to the pan MouseArea beneath the whole content layer. That is the
    // entire routing mechanism -- no hit-test special cases anywhere.
    //
    // All of the card, and below the ports: they take what is theirs out of it, and leave the
    // rest however low the card is.
    MouseArea {
        id: dragArea

        anchors.fill: parent
        acceptedButtons: Qt.LeftButton
        cursorShape: Qt.SizeAllCursor

        /// Cursor in layout space at the moment of the press.
        property point grab: Qt.point(0, 0)
        /// What the selection becomes if this turns out to be a click and not a drag, or null.
        property var onClick: null

        onPressed: (mouse) => {
            card.canvas.forceActiveFocus(Qt.MouseFocusReason)
            const id = card.node.nodeId
            const ids = nodeGraph.selectedIds
            const adding = mouse.modifiers & (Qt.ControlModifier | Qt.ShiftModifier)
            dragArea.onClick = null
            // One that is selected already may be the handle to drag all of them by, so what
            // a click on it does has to wait until it is one.
            if (ids.includes(id))
                dragArea.onClick = adding ? ids.filter(other => other !== id) : [id]
            else
                nodeGraph.selectedIds = adding ? [...ids, id] : [id]
            // mapToItem is fine HERE: a handler runs once, it is not a binding.
            dragArea.grab = mapToItem(card.canvas.content, mouse.x, mouse.y)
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
        // rose by d, and the sum is still the true layout-space cursor position.
        onPositionChanged: (mouse) => {
            if (!pressed)
                return
            const p = mapToItem(card.canvas.content, mouse.x, mouse.y)
            const dx = p.x - dragArea.grab.x
            const dy = p.y - dragArea.grab.y
            if (!card.canvas.moving) {
                if (Math.hypot(dx, dy) * card.zoom < card.canvas.dragThreshold)
                    return
                card.canvas.beginMove(card.node.nodeId)
            }
            card.canvas.moveBy(dx, dy)
        }

        onReleased: {
            if (card.canvas.moving)
                card.canvas.endMove()
            else if (dragArea.onClick)
                nodeGraph.selectedIds = dragArea.onClick
            history.end(card)
        }
        onCanceled: {
            card.canvas.moving = null
            history.end(card)
        }

        onDoubleClicked: card.canvas.renameRequested(card.node.nodeId)
    }

    // A right-click on the graph is about its background, and this is not that.
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.RightButton
    }

    // Deleted, or undone away, with the button still down. There will be no release.
    Component.onDestruction: if (dragArea.pressed && card.canvas) card.canvas.moving = null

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
            gap: card.look.width / (card.inputPorts.length + 1)
            x: GraphLayout.inputOffset(index, card.inputPorts.length, card.look)
            y: 0
        }
    }

    PortDot {
        visible: card.outputKind !== ""
        node: card.node
        canvas: card.canvas
        port: ({ name: "out", kind: card.outputKind, accepts: [] })
        isOutput: true
        gap: card.look.width / 2
        x: card.look.width / 2
        y: card.look.height
    }
}
