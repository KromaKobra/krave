// Copies the elements of the picture for the cards in the graph.
//
// Each element is an item of the preview's canvas already. This takes a small texture of
// every one that some card in view needs, side by side in one sheet, reads the sheet back in
// one go, and hands it to elementPictures. A second canvas to take them from would be simpler
// to read, and would have every bar of every spectrum moved twice, sixty times a second.
//
// It sits with the canvas, whatever window that is in: textures cannot be shared between
// windows. It draws nothing, and does nothing while no card shows a picture.
//
// The exporter has a canvas of its own and knows nothing of this.
import QtQuick

import krave.canvas

Item {
    id: taker

    /// The preview's canvas.
    required property VisualizerCanvas picture

    /// A sheet is on its way from the graphics card.
    property bool busy: false
    /// One more is going to be taken.
    readonly property bool due: soon.running || again.running
    /// How many were. For the tests, which have no other way to see that this is at rest.
    property int taken: 0

    // Out of sight, and still something to take a texture of.
    visible: false

    /// Something may look different. Not at once: an edit is seldom alone.
    function kick() {
        // While playing there is always one coming.
        if (!soon.running && !(audioEngine.playing && again.running))
            soon.start()
    }

    function take() {
        if (taker.busy || exportController.exporting || !elementPictures.wanted
                || taker.Window.visibility === Window.Hidden)
            return
        const cells = elementPictures.cells()
        if (cells.length === 0)
            return
        const ticket = elementPictures.ticket()
        const size = elementPictures.cellSize(cells.length)
        const whole = elementPictures.sheetSize(cells.length)
        sheet.width = whole.width
        sheet.height = whole.height
        copies.model = cells.length
        for (let i = 0; i < cells.length; ++i) {
            const copy = copies.itemAt(i)
            const place = elementPictures.cellPlace(i, cells.length)
            copy.x = place.x
            copy.y = place.y
            copy.width = size.width
            copy.height = size.height
            // Looked up every time: after the graph is rewired, the same row is another item.
            copy.sourceItem = (cells[i].loose ? loose : taker.picture).layerItem(cells[i].row)
            copy.scheduleUpdate()
        }
        taker.busy = sheet.grabToImage(result => {
            taker.busy = false
            taker.taken++
            const changed = elementPictures.store(result.image, cells, ticket,
                                                  audioEngine.playing)
            // The bars sink for a while after a pause or a seek. It is over when two in a
            // row are the same.
            if (changed || audioEngine.playing)
                again.restart()
        }, Qt.size(sheet.width, sheet.height))
    }

    Timer {
        id: soon
        interval: 150
        onTriggered: taker.take()
    }
    Timer {
        id: again
        interval: 500
        onTriggered: taker.take()
    }

    Connections {
        target: nodeGraph
        function onGraphChanged() { taker.kick() }
    }
    Connections {
        target: project
        function onCanvasChanged() { taker.kick() }
    }
    Connections {
        target: elementPictures
        function onWantedChanged() { taker.kick() }
    }
    Connections {
        target: audioEngine
        function onPlayingChanged() { taker.kick() }
        function onPositionChanged() { taker.kick() }
    }
    Connections {
        target: exportController
        function onExportingChanged() { taker.kick() }
    }

    // A sheet that was asked for in a window this has left will not come.
    Window.onWindowChanged: {
        taker.busy = false
        taker.kick()
    }
    Window.onVisibilityChanged: taker.kick()

    // What is not connected to the Output, which the preview therefore does not have.
    VisualizerCanvas {
        id: loose

        visible: false
        width: taker.picture.width
        height: taker.picture.height
        projectHeight: taker.picture.projectHeight
        layers: elementPictures.wanted ? nodeGraph.looseList : null
    }

    Item {
        id: sheet

        Repeater {
            id: copies

            delegate: ShaderEffectSource {
                live: false
                // The canvas is drawn anew at this size and not scaled down to it, so a line
                // thinner than one of these pixels would come and go without this.
                samples: 4
                textureSize: Qt.size(width, height)
            }
        }
    }
}
