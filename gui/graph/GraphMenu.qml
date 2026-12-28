import QtQuick
import Quilt.Style

import krave
import "../panels"
import "../shell"

// What a right-click on the graph's background offers: things about the graph as a whole.
Menu {
    id: menu

    required property Commands commands
    /// The graph this is the menu of.
    required property GraphCanvas canvas

    /// Add a node where the menu was opened.
    signal addRequested(string typeId)
    /// Paste the copied nodes where the menu was opened.
    signal pasteRequested()

    // A line that is on or off, and kept in GraphSettings.
    component SettingItem: MenuItem {
        required property string setting

        checkable: true
        checked: GraphSettings[setting]
        onTriggered: GraphSettings[setting] = !GraphSettings[setting]
    }

    // One of the looks, ticked when it is the one in use. Not `checkable`: that would let a
    // click take the tick off again, and there is always one.
    component LookItem: MenuItem {
        required property string look

        checked: menu.canvas.look === look
        onTriggered: menu.canvas.setLook(look)
    }

    AddNodeMenu {
        title: qsTr("Add node")
        onPicked: typeId => menu.addRequested(typeId)
    }
    // Not the command itself, which finds a place of its own.
    MenuItem {
        text: qsTr("Paste here")
        enabled: menu.commands.pasteNodes.enabled
        onTriggered: menu.pasteRequested()
    }
    MenuSeparator { }
    MenuItem { text: qsTr("Node look"); enabled: false }
    LookItem { text: qsTr("Names only"); look: "names" }
    LookItem { text: qsTr("Small pictures"); look: "small" }
    LookItem { text: qsTr("Big pictures"); look: "big" }
    MenuSeparator { }
    SettingItem { text: qsTr("Snap to grid"); setting: "snap" }
    SettingItem { text: qsTr("Squared pipes"); setting: "squaredPipes" }
    SettingItem { text: qsTr("Overview map"); setting: "overviewMap" }
    MenuSeparator { }
    CommandItem { command: menu.commands.arrange }
    CommandItem { command: menu.commands.fitGraph }
    CommandItem { command: menu.commands.zoomGraphToFull }
}
