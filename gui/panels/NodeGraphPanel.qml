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

    /// Add a node in the middle of whatever the user is looking at -- not at the graph's
    /// origin, which they may have panned away from -- and select it.
    function addNode(typeId) {
        const at = canvas.viewportCentreInGraph()
        nodeGraph.selectedNodeId = nodeGraph.addNode(typeId, at.x, at.y)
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
        function onResetGraphViewRequested() { canvas.resetView() }
        function onArrangeRequested() {
            nodeGraph.autoLayout()
            canvas.resetView()
        }
    }

    GraphCanvas {
        id: canvas

        anchors { left: parent.left; right: parent.right; top: parent.top; bottom: bar.top }
        onRenameRequested: (nodeId) => root.rename(nodeId)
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

        Row {
            anchors { right: parent.right; rightMargin: Theme.metrics.spacing
                      verticalCenter: parent.verticalCenter }
            spacing: Theme.metrics.spacingSmall

            Label {
                anchors.verticalCenter: parent.verticalCenter
                rightPadding: Theme.metrics.spacingSmall
                text: qsTr("%1 nodes").arg(nodeGraph.count)
                textStyle: "hint"
            }
            IconButton {
                iconName: "nodes"
                tip: qsTr("Arrange the graph in rows")
                onClicked: root.commands.arrange.trigger()
            }
            IconButton {
                iconName: "frame-corners"
                tip: qsTr("Reset the view")
                onClicked: root.commands.resetGraphView.trigger()
            }
        }
    }

    // ----------------------------------------------------------------- rename
    //
    // A dialog rather than an inline field: a node card is 176 px wide with an icon
    // and a kicker in it, and an editor squeezed in there would be worse than this.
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
