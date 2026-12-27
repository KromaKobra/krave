// Finds out which elements are under a point of the canvas.
//
// By looking, not by working it out: every element is drawn once more, only the few pixels
// about the point, side by side in one strip that is read back in one go. So it does not
// matter what made the shape -- a rotation, a blur, a hole in a picture -- and the answer is
// the one the eye gives.
//
// Only elements that draw something can be found, which is what the render list is a list of.
import QtQuick

import krave.canvas

Item {
    id: picker

    /// The preview's canvas.
    required property VisualizerCanvas picture
    /// How many pixels on screen one of the canvas's is.
    property real magnified: 1

    /// The nodes there, front to back, each of them once. None if there are none.
    signal picked(point at, var ids)

    /// How many times picked() was sent. For the tests: the answer takes a frame or two.
    property int answered: 0

    /// The points still to be looked at, the one that is being looked at first. A second click
    /// can be there before the answer to the first.
    property var asked: []

    /// Pixels on screen, about the one that was clicked. The slack that makes a thin line
    /// something one can click is in elementPictures.hits(), and this is just enough for it.
    readonly property int side: 9
    /// Empty pixels on both sides of each. On a screen at 150% they do not end where a pixel
    /// does, and one would have some of the next one's.
    readonly property int room: 2

    // Out of sight, and still something to take a texture of.
    visible: false

    /// What is at this point of the canvas? In pixels on screen from its corner, which is also
    /// what picked() has.
    function pick(x, y) {
        picker.asked.push(Qt.point(x, y))
        if (picker.asked.length === 1)
            picker.look()
    }

    function look() {
        const at = picker.asked[0]
        const scale = picker.magnified
        const rows = Array.from({ length: nodeGraph.renderList.rowCount() }, (_, row) => row)
            .filter(row => nodeGraph.renderList.nodeAt(row).layerVisible)
        // By their numbers: any of them may be gone by the time the answer is here.
        const ids = rows.map(row => nodeGraph.renderList.nodeAt(row).nodeId)
        if (rows.length === 0 || !picker.picture.contains(Qt.point(at.x / scale, at.y / scale))) {
            picker.answer(at, [])
            return
        }
        strip.width = (picker.side + 2 * picker.room) * rows.length
        copies.model = rows.length
        for (let i = 0; i < rows.length; ++i) {
            const copy = copies.itemAt(i)
            copy.sourceItem = picker.picture.layerItem(rows[i])
            copy.sourceRect = Qt.rect((Math.floor(at.x) - (picker.side - 1) / 2) / scale,
                                      (Math.floor(at.y) - (picker.side - 1) / 2) / scale,
                                      picker.side / scale, picker.side / scale)
            copy.scheduleUpdate()
        }
        const asked = strip.grabToImage(result => {
            const found = elementPictures.hits(result.image, rows.length).map(i => ids[i])
            picker.answer(at, [...new Set(found)].filter(id => nodeGraph.nodeById(id) !== null))
        }, Qt.size(strip.width, strip.height))
        if (!asked)
            picker.answer(at, [])
    }

    function answer(at, ids) {
        picker.asked.shift()
        picker.picked(at, ids)
        picker.answered++
        if (picker.asked.length > 0)
            picker.look()
    }

    // An answer from a window this has left will not come.
    Window.onWindowChanged: picker.asked = []

    Item {
        id: strip

        height: picker.side

        Repeater {
            id: copies

            delegate: ShaderEffectSource {
                required property int index

                x: index * (picker.side + 2 * picker.room) + picker.room
                width: picker.side
                height: picker.side
                live: false
                // One thinner than a pixel is there all the same.
                samples: 4
                textureSize: Qt.size(width, height)
            }
        }
    }
}
