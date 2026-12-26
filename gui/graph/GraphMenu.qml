import QtQuick
import Quilt.Style

import krave
import "../panels"
import "../shell"

// What a right-click on the graph's background offers: things about the graph as a whole.
Menu {
    id: menu

    required property Commands commands

    /// Add a node where the menu was opened.
    signal addRequested(string typeId)

    // A line that is on or off, and kept in GraphSettings.
    component SettingItem: MenuItem {
        required property string setting

        checkable: true
        checked: GraphSettings[setting]
        onTriggered: GraphSettings[setting] = !GraphSettings[setting]
    }

    AddNodeMenu {
        title: qsTr("Add node")
        onPicked: typeId => menu.addRequested(typeId)
    }
    MenuSeparator { }
    SettingItem { text: qsTr("Snap to grid"); setting: "snap" }
    SettingItem { text: qsTr("Squared pipes"); setting: "squaredPipes" }
    SettingItem { text: qsTr("Overview map"); setting: "overviewMap" }
    MenuSeparator { }
    CommandItem { command: menu.commands.arrange }
    CommandItem { command: menu.commands.fitGraph }
    CommandItem { command: menu.commands.zoomGraphToFull }
}
