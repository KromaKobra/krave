// What the editor draws on the canvas about the graph: everything but one node's element
// faded, and a line round what is selected.
//
// Both are made of copies of the canvas's own items, so they are the element as it is this
// very moment, moving with the music. They lie over the canvas and are no part of it, which is
// also why no export can have them: that draws a canvas of its own.
import QtQuick
import Quilt.Style

import krave
import krave.canvas

Item {
    id: marks

    /// The preview's canvas, which this lies exactly over.
    required property VisualizerCanvas picture
    /// How many pixels on screen one of the canvas's is.
    property real magnified: 1
    /// The node whose element is to be seen on its own, or 0.
    property int pointedId: 0
    property var selectedIds: []

    /// Rows are kept as text ("0,3") and not as lists. Any edit of a node has the rows looked
    /// up again, sixty times a second under a slider, and two equal texts are no change, where
    /// two equal lists would have every texture here made anew.
    readonly property string pointed: {
        const rows = marks.rowsOf(marks.pointedId)
        return rows.length < marks.rowsInSight().length ? rows.join() : ""
    }
    /// The rows to draw a line round, one text for each line.
    readonly property string outlined: {
        // Nodes that stand for the whole picture have no element.
        const elements = marks.selectedIds
            .filter(id => !["output", "audio"].includes(nodeGraph.nodeById(id)?.typeId))
            .map(id => marks.rowsOf(id)).filter(rows => rows.length > 0)
        // Of a Merge that is selected along with all that comes into it there is nothing more
        // to show.
        const single = elements.filter(rows => rows.length === 1).map(rows => rows[0])
        const lines = elements.filter(rows => rows.length === 1
                                              || rows.some(row => !single.includes(row)))
        return [...new Set(lines.map(rows => rows.join()))].join(";")
    }

    function isInSight(row) {
        return nodeGraph.renderList.nodeAt(row)?.layerVisible ?? false
    }

    /// The rows node `id` stands for, without the hidden ones. Back to front.
    function rowsOf(id) {
        return nodeGraph.renderList.revision >= 0
            ? nodeGraph.renderList.rowsOf(id).filter(marks.isInSight) : []
    }

    function rowsInSight() {
        const rows = nodeGraph.renderList.revision >= 0 ? nodeGraph.renderList.rowCount() : 0
        return Array.from({ length: rows }, (_, row) => row).filter(marks.isInSight)
    }

    visible: !exportController.exporting

    // ------------------------------------------------------------------ the fade
    Item {
        id: fade

        /// What was pointed at last, which is still there while the rest comes back.
        property string rows: ""

        anchors.fill: parent
        opacity: marks.pointed !== "" ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Theme.motion.durationFast } }

        Connections {
            target: marks
            function onPointedChanged() {
                if (marks.pointed !== "")
                    fade.rows = marks.pointed
            }
        }

        Rectangle {
            anchors.fill: parent
            color: Appearance.colors.veil
        }
        Repeater {
            model: fade.visible ? fade.rows.split(",") : []
            delegate: ElementCopy {
                required property string modelData
                picture: marks.picture
                row: Number(modelData)
            }
        }
    }

    // -------------------------------------------------------------- the outlines
    Repeater {
        model: marks.visible && marks.outlined !== "" ? marks.outlined.split(";") : []
        delegate: ElementOutline {
            required property string modelData
            anchors.fill: parent
            picture: marks.picture
            magnified: marks.magnified
            rows: modelData.split(",").map(Number)
        }
    }
}
