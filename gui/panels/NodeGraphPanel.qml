// The node editor: the graph, and a bar of buttons under it.
//
// Chrome only. Everything about how the graph looks and behaves lives in graph/.
// The bar has no up/down/delete buttons: ordering is topology now, and delete is
// the Delete key, gated on nodeGraph.canRemove.
import QtQuick
import Quilt.Style
import Quilt.Controls

import krave
import "../controls"
import "../graph"
import "../shell"

Item {
    id: root

    required property Commands commands
    /// The node the pointer rests on, or 0.
    readonly property alias pointedId: canvas.pointedId

    /// Add a node in the middle of whatever the user is looking at -- not at the graph's
    /// origin, which they may have panned away from -- and select it.
    function addNode(typeId) {
        const look = canvas.metrics
        root.addNodeAt(typeId, Qt.point((canvas.width - look.width * canvas.zoom) / 2,
                                        (canvas.height - look.height * canvas.zoom) / 2))
    }

    /// Add a node with its corner at this point of the graph's panel, and select it.
    function addNodeAt(typeId, corner) {
        const at = canvas.savedAt(corner.x, corner.y)
        nodeGraph.selectedNodeId = nodeGraph.addNode(typeId, at.x, at.y)
    }

    /// Paste the copied nodes where there is room for them, and have them where they can be seen.
    function paste() {
        const places = nodeClipboard.places()
        if (places.length === 0)
            return
        const by = canvas.roomFor(places)
        const ids = nodeClipboard.paste(by.x, by.y)
        if (ids.length > 0)
            canvas.reveal(ids[0])
    }

    /// Paste them with the corner of the lot at this point of the graph's panel.
    function pasteAt(corner) {
        const places = nodeClipboard.places()
        if (places.length === 0)
            return
        const at = canvas.savedAt(corner.x, corner.y)
        nodeClipboard.paste(at.x - Math.min(...places.map(place => place.graphX)),
                            at.y - Math.min(...places.map(place => place.graphY)))
    }

    /// Have this node where it can be seen.
    function reveal(nodeId) {
        canvas.reveal(nodeId)
    }

    function rename(nodeId) {
        const node = nodeGraph.nodeById(nodeId)
        if (!node)
            return
        renameDialog.nodeId = nodeId
        nameField.text = node.name
        renameDialog.open()
        nameField.forceActiveFocus(Qt.TabFocusReason)
        nameField.selectAll()
    }

    Connections {
        target: root.commands
        function onRenameRequested(nodeId) { root.rename(nodeId) }
        function onPasteRequested() { root.paste() }
        function onFitGraphRequested() { canvas.fit() }
        function onZoomGraphToFullRequested() { canvas.zoomToFull() }
        function onArrangeRequested() {
            nodeGraph.autoLayout()
            canvas.fit()
        }
    }

    GraphCanvas {
        id: canvas

        anchors { left: parent.left; right: parent.right; top: parent.top; bottom: bar.top }
        onRenameRequested: (nodeId) => root.rename(nodeId)
        onMenuRequested: (x, y) => {
            backgroundMenu.openedAt = Qt.point(x, y)
            backgroundMenu.popup(canvas, x, y)
        }

        GraphMenu {
            id: backgroundMenu

            property point openedAt: Qt.point(0, 0)

            commands: root.commands
            canvas: canvas
            onAddRequested: typeId => root.addNodeAt(typeId, backgroundMenu.openedAt)
            onPasteRequested: root.pasteAt(backgroundMenu.openedAt)
        }
    }

    Item {
        id: bar

        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: Theme.metrics.controlHeight + Theme.metrics.spacing * 2

        Rectangle {
            width: parent.width
            height: 1
            color: Theme.palette.border
        }

        Button {
            id: addButton

            anchors { left: parent.left; leftMargin: Theme.metrics.spacing
                      verticalCenter: parent.verticalCenter }
            text: qsTr("Add node")
            iconName: "plus"
            onClicked: addMenu.popup(addButton, 0, -addMenu.height - Theme.metrics.spacingSmall)

            AddNodeMenu {
                id: addMenu
                onPicked: typeId => root.addNode(typeId)
            }
        }

        // As much of this as there is room for. How far in it is zoomed is worth more than how
        // many nodes there are.
        Row {
            id: facts

            readonly property real room: buttons.x - addButton.x - addButton.width
                                         - Theme.metrics.spacing * 2

            anchors { right: buttons.left; rightMargin: Theme.metrics.spacing
                      verticalCenter: parent.verticalCenter }

            Label {
                visible: facts.room >= implicitWidth + zoomLabel.implicitWidth
                text: qsTr("%1 nodes · ").arg(nodeGraph.count)
                textStyle: "hint"
            }
            Label {
                id: zoomLabel

                visible: facts.room >= implicitWidth
                text: qsTr("%1%").arg(Math.round(canvas.zoom * 100))
                textStyle: "hint"
            }
        }

        Row {
            id: buttons

            anchors { right: parent.right; rightMargin: Theme.metrics.spacing
                      verticalCenter: parent.verticalCenter }
            spacing: Theme.metrics.spacingSmall

            SegmentedButton {
                width: 84
                anchors.verticalCenter: parent.verticalCenter
                value: canvas.look
                model: [
                    { text: "", icon: "look-names", value: "names", tip: qsTr("Names only") },
                    { text: "", icon: "look-small", value: "small", tip: qsTr("Small pictures") },
                    { text: "", icon: "look-big", value: "big", tip: qsTr("Big pictures") }
                ]
                onEdited: value => canvas.setLook(value)
            }
            IconButton {
                iconName: "nodes"
                tip: qsTr("Arrange the graph in rows")
                onClicked: root.commands.arrange.trigger()
            }
            IconButton {
                iconName: "frame-corners"
                tip: qsTr("Fit all of the graph (F)")
                onClicked: root.commands.fitGraph.trigger()
            }
        }
    }

    // ----------------------------------------------------------------- rename
    //
    // A dialog rather than an inline field: a card is a hundred pixels wide at best, and
    // zoomed out it is thirty.
    AppDialog {
        id: renameDialog

        property int nodeId: 0

        function commit() {
            const node = nodeGraph.nodeById(renameDialog.nodeId)
            const name = nameField.text.trim()
            if (node && name !== "")
                node.name = name
            renameDialog.close()
        }

        title: qsTr("Rename node")
        width: 300

        contentItem: TextField {
            id: nameField
            placeholderText: qsTr("Node name")
            onAccepted: renameDialog.commit()
        }

        actions: [
            Button {
                text: qsTr("Cancel")
                flat: true
                onClicked: renameDialog.close()
            },
            Button {
                text: qsTr("Rename")
                primary: true
                enabled: nameField.text.trim() !== ""
                onClicked: renameDialog.commit()
            }
        ]
    }
}
