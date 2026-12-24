import QtQuick
import Quilt
import Quilt.Controls

// The window a panel gets when it is popped out: the canvas on a second screen, say.
//
// Quilt makes and destroys these. It is dressed like the main window, and it has the same
// shortcuts, so Space still plays while the canvas has the keyboard.
DockWindow {
    id: window

    required property Commands commands

    flags: Qt.Window | Qt.FramelessWindowHint
    title: qsTr("%1 — Krave").arg(window.dockArea.title)

    menuBar: TitleBar { }

    CommandShortcuts { commands: window.commands }
}
