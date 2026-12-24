import QtQuick
import Quilt.Style

import krave

// The node types that can be added, as a menu.
//
// Used twice: from the button under the graph, and inside the title bar's Graph menu.
Menu {
    id: menu

    signal picked(string typeId)

    // The C++ port table decides what may be created, so the essential Output and Audio
    // nodes cannot appear here by accident -- and NodeTypes.qml only has to supply the
    // icon and the blurb.
    Instantiator {
        model: nodeGraph.creatableTypes()

        delegate: MenuItem {
            id: item

            required property string modelData

            text: NodeTypes.title(item.modelData)
            // Quilt lines labels up past this much when a row in the menu has a tick; an
            // icon wants the same room, a little wider.
            leftPadding: 32
            onTriggered: menu.picked(item.modelData)

            Icon {
                x: 10
                anchors.verticalCenter: parent.verticalCenter
                name: NodeTypes.icon(item.modelData)
                color: item.highlighted ? item.theme.palette.accent
                                        : item.theme.palette.textSecondary
            }
            Tip {
                text: NodeTypes.hint(item.modelData)
                shown: item.hovered
            }
        }

        onObjectAdded: (index, object) => menu.insertItem(index, object as MenuItem)
        onObjectRemoved: (index, object) => menu.removeItem(object as MenuItem)
    }
}
