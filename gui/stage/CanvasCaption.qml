import QtQuick
import Quilt.Style
import Quilt.Controls

// The line under the canvas: its size, and what is selected. After a click on it, everything
// that was under the pointer, front to back, for the ones a click cannot tell apart.
Item {
    id: root

    /// What the last click on the canvas found, front to back.
    property var found: []
    /// The node whose name the pointer is on, or 0.
    property int pointedId: 0

    /// A name was clicked.
    signal chosen(int nodeId)

    /// The ones to list. Not when there is only one: the line says its name in any case.
    readonly property var listed: {
        // `count` is here for the binding to follow: a node in the list can be deleted.
        const nodes = nodeGraph.count > 0 ? root.found.map(id => nodeGraph.nodeById(id))
                                                      .filter(node => node !== null) : []
        return nodes.length > 1 ? nodes : []
    }

    // The height of the names, whether there are any or not. Else the canvas would change its
    // size with every click on it.
    implicitHeight: Theme.metrics.controlHeight

    // The list is about the click. Once something else is selected it is about nothing.
    Connections {
        target: nodeGraph
        function onSelectionChanged() {
            const ids = nodeGraph.selectedIds
            if (root.found.length > 0 && !(ids.length === 1 && root.found.includes(ids[0])))
                root.found = []
        }
    }
    // Its buttons go, and with them whoever would say that the pointer has left.
    onListedChanged: root.pointedId = 0

    Row {
        id: line

        anchors.horizontalCenter: parent.horizontalCenter
        height: parent.height
        spacing: Theme.metrics.spacing

        Label {
            id: about

            anchors.verticalCenter: parent.verticalCenter
            textStyle: "hint"
            text: {
                const size = project.canvasWidth + " × " + project.canvasHeight
                if (root.listed.length > 0)
                    return qsTr("%1 · Front to back:").arg(size)
                const node = nodeGraph.selectedNode
                if (node)
                    return qsTr("%1 · %2 selected").arg(size).arg(node.name)
                const count = nodeGraph.selectedIds.length
                return count > 1 ? qsTr("%1 · %2 nodes selected").arg(size).arg(count) : size
            }
        }

        // Scrolled when there are more than there is room for, to where the selected one is.
        Flickable {
            id: strip

            visible: root.listed.length > 0
            width: Math.min(contentWidth, Math.max(0,
                root.width - about.width - line.spacing - Theme.metrics.spacing * 2))
            height: parent.height
            contentWidth: names.width
            clip: true
            boundsBehavior: Flickable.StopAtBounds

            Row {
                id: names

                Repeater {
                    model: root.listed

                    delegate: Button {
                        required property var modelData

                        readonly property int nodeId: modelData?.nodeId ?? 0
                        readonly property string name: modelData?.name ?? ""

                        flat: true
                        checked: nodeGraph.selectedIds.includes(nodeId)
                        // One long name should not take the place of all the others. An & would
                        // be taken for the mark of a shortcut.
                        text: (name.length > 24 ? name.slice(0, 23) + "…" : name)
                            .replace(/&/g, "&&")
                        focusPolicy: Qt.NoFocus
                        onHoveredChanged: {
                            if (hovered)
                                root.pointedId = nodeId
                            else if (root.pointedId === nodeId)
                                root.pointedId = 0
                        }
                        onClicked: root.chosen(nodeId)
                        onCheckedChanged: {
                            if (checked)
                                strip.contentX = Math.max(0, Math.min(
                                    strip.contentWidth - strip.width, x + width / 2 - strip.width / 2))
                        }
                    }
                }
            }
        }
    }
}
