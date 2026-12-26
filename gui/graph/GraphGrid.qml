import QtQuick
import Quilt.Style

import krave

// The squares behind the graph.
//
// Large and faint: a workspace with room on it, not graph paper. They belong to the nodes and
// not to the panel -- they move and grow with the view, and a snapped card has its corner on
// one or on a quarter of the way to the next.
//
// Lines of its own, on whole pixels, rather than something scaled with the graph: a line that
// is scaled is thick zoomed in and gone zoomed out.
Item {
    id: grid

    /// The GraphCanvas, whose view this is behind.
    required property var canvas

    readonly property real step: GraphLayout.square * grid.canvas.zoom
    // Fainter where there are more of them.
    readonly property color lineColor:
        Theme.alpha(Theme.palette.text, Math.min(0.055, 0.05 * grid.canvas.zoom + 0.012))

    /// Where the first line at or after the edge goes, for a view moved by `offset`.
    function first(offset) {
        return ((offset % grid.step) + grid.step) % grid.step
    }

    // As many as there are at the smallest zoom, and those not needed hidden. A number that
    // followed the zoom would build all of them again at every notch of the wheel.
    readonly property real smallestStep: GraphLayout.square * grid.canvas.smallestZoom

    // While the window is being laid out the panel can be less than nothing high.
    Repeater {
        model: Math.max(0, Math.ceil(grid.width / grid.smallestStep) + 1)

        Rectangle {
            required property int index

            x: Math.round(grid.first(grid.canvas.content.x) + index * grid.step)
            visible: x < grid.width
            width: 1
            height: grid.height
            color: grid.lineColor
        }
    }
    Repeater {
        model: Math.max(0, Math.ceil(grid.height / grid.smallestStep) + 1)

        Rectangle {
            required property int index

            y: Math.round(grid.first(grid.canvas.content.y) + index * grid.step)
            visible: y < grid.height
            width: grid.width
            height: 1
            color: grid.lineColor
        }
    }
}
