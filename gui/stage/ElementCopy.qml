import QtQuick

import krave.canvas

// One element of the canvas once more: what row `row` of the render list draws, alone and
// over nothing, live.
ShaderEffectSource {
    id: copy

    required property VisualizerCanvas picture
    required property int row

    // Whole pixels, or a canvas of 812.4 px would be squeezed into 812 of them and the copy
    // be softer than what it is of.
    readonly property size whole: Qt.size(Math.ceil(copy.picture.width),
                                          Math.ceil(copy.picture.height))

    width: copy.whole.width
    height: copy.whole.height
    sourceRect: Qt.rect(0, 0, copy.whole.width, copy.whole.height)
    // The item of a row is another one after the graph is rewired.
    sourceItem: nodeGraph.renderList.revision >= 0 ? copy.picture.layerItem(copy.row) : null
}
