import QtQuick
import Quilt.Style

import krave

// Which part of the sound a node hears, low to high. The bars are a drawing and never move:
// what there is to know is which of them are lit.
Item {
    id: root

    /// An audio node, which hears all of it, or a separator.
    required property var node

    readonly property var heights: [0.45, 0.7, 0.9, 1, 0.8, 0.62, 0.75, 0.55, 0.66, 0.42, 0.5, 0.3]
    readonly property int count: root.heights.length

    // What can be heard at all, spread as an ear does it: each bar goes the same number of
    // octaves.
    readonly property real lowest: 20
    readonly property real highest: 20000

    /// Does the node hear any of what this bar stands for?
    function isLit(bar) {
        if (!root.node || root.node.minHz === undefined)
            return true
        const octaves = Math.log(root.highest / root.lowest)
        const low = root.lowest * Math.exp(octaves * bar / root.count)
        const high = root.lowest * Math.exp(octaves * (bar + 1) / root.count)
        return root.node.minHz < high && root.node.maxHz > low
    }

    Repeater {
        model: root.heights

        delegate: Rectangle {
            required property real modelData
            required property int index

            readonly property real step: root.width / root.count

            x: step * index
            width: step * 0.7
            height: root.height * modelData
            y: root.height - height
            color: Theme.alpha(Appearance.colors.portAudio, root.isLit(index) ? 1 : 0.22)
        }
    }
}
