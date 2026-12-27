import QtQuick

import krave
import krave.canvas

// A line round the shape of some of the canvas's elements, as one.
//
// The shape is worked out on the graphics card from a small copy of them: first grown and
// then shrunk by as much, which leaves the outside where it was and closes the gaps between
// the bars of a spectrum or the letters of a text. The line then follows its edge.
Item {
    id: root

    required property VisualizerCanvas picture
    /// How many pixels on screen one of the canvas's is. The shape is magnified with the canvas,
    /// the line that follows it is not.
    property real magnified: 1
    /// Rows of the render list, back to front.
    required property var rows

    /// How wide a gap is closed, in pixels of the canvas item, to either side. Letters are further apart
    /// than bars.
    readonly property real reach: root.rows.some(
        row => nodeGraph.renderList.revision >= 0
               && nodeGraph.renderList.nodeAt(row)?.typeId === "text") ? 9 : 3

    /// Half the size will do, for a shape that is about to be rounded off anyway.
    readonly property real detail: Math.min(0.5, 960 / Math.max(1, root.width))
    readonly property size grid: Qt.size(Math.max(1, Math.round(root.width * root.detail)),
                                         Math.max(1, Math.round(root.height * root.detail)))
    /// The same in pixels of the small copy.
    readonly property int steps: Math.max(1, Math.round(root.reach * root.detail))

    component Small: ShaderEffectSource {
        visible: false
        width: root.width
        height: root.height
        textureSize: root.grid
    }
    // One direction at a time, which comes to the same and is far less to look up.
    component Pass: ShaderEffect {
        required property var source
        /// From one pixel to the next, in the direction of this pass.
        required property point next
        required property real steps
        /// Shrink, rather than grow.
        property real shrink: 0

        visible: false
        width: root.width
        height: root.height
        fragmentShader: "shaders/outline_grow.frag.qsb"
    }

    Item {
        id: elements

        visible: false
        width: root.width
        height: root.height

        Repeater {
            model: root.rows
            delegate: ElementCopy {
                required property int modelData
                picture: root.picture
                row: modelData
                textureSize: root.grid
                // Drawn at this size and not scaled down to it, where something thin would
                // fall between the pixels.
                samples: 4
            }
        }
    }

    Small { id: shape; sourceItem: elements }

    // One further out than back, so that the line lies round the element and not on it.
    Pass {
        id: wide
        source: shape
        next: Qt.point(1 / root.grid.width, 0)
        steps: root.steps + 1
    }
    Small { id: wideCopy; sourceItem: wide }
    Pass {
        id: high
        source: wideCopy
        next: Qt.point(0, 1 / root.grid.height)
        steps: root.steps + 1
    }
    Small { id: highCopy; sourceItem: high }
    Pass {
        id: narrow
        source: highCopy
        next: Qt.point(1 / root.grid.width, 0)
        steps: root.steps
        shrink: 1
    }
    Small { id: narrowCopy; sourceItem: narrow }
    Pass {
        id: low
        source: narrowCopy
        next: Qt.point(0, 1 / root.grid.height)
        steps: root.steps
        shrink: 1
    }
    Small { id: closed; sourceItem: low }

    ShaderEffect {
        readonly property var source: closed
        readonly property size size: Qt.size(width, height)
        readonly property color line: Appearance.colors.outline
        readonly property color shade: Appearance.colors.outlineShade

        width: root.width * root.magnified
        height: root.height * root.magnified
        scale: 1 / root.magnified
        transformOrigin: Item.TopLeft
        fragmentShader: "shaders/outline_edge.frag.qsb"
    }
}
