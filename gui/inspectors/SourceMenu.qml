import QtQuick
import Quilt.Style

import krave

// The audio sources a setting can be linked to: the track, and every Separator.
//
// Each with the range it listens to. Two separators called "Separator" is the ordinary
// case, since that is what they are called until somebody renames them.
Menu {
    id: menu

    signal picked(int nodeId)

    /// [{ id, text }]
    property var sources: []

    // Looked up once, as the menu opens. Bound, it would have to follow every name and both
    // cuts of every separator, for a list that is on screen for a second.
    function refresh() {
        const found = []
        for (let row = 0; row < nodeGraph.count; ++row) {
            const node = nodeGraph.nodeAt(row)
            if (nodeGraph.outputKindFor(node.typeId) !== "audio")
                continue
            // A low cut may be negative, which insets the first bar from the edge of the
            // picture. Nothing is heard down there.
            const range = node.minHz === undefined
                ? qsTr("whole track")
                : qsTr("%1–%2 Hz").arg(Math.max(0, Math.round(node.minHz)))
                                  .arg(Math.round(node.maxHz))
            found.push({ id: node.nodeId, text: qsTr("%1 · %2").arg(node.name).arg(range) })
        }
        menu.sources = found
    }

    Component.onCompleted: menu.refresh()

    Instantiator {
        model: menu.sources

        delegate: MenuItem {
            required property var modelData

            text: modelData.text
            onTriggered: menu.picked(modelData.id)
        }

        onObjectAdded: (index, object) => menu.insertItem(index, object as MenuItem)
        onObjectRemoved: (index, object) => menu.removeItem(object as MenuItem)
    }
}
