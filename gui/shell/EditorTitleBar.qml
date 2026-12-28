import QtQuick
import Quilt
import Quilt.Controls

import krave
import "../panels"

// The main window's title bar: menus on the left, the document's name in the middle,
// status and the two buttons every session needs on the right.
//
// It owns no state and no actions. Those are Commands, which the keyboard shares.
TitleBar {
    id: bar

    required property Commands commands
    required property DockArea dock
    required property CanvasStage stage
    signal addNodeRequested(string typeId)

    icon: "qrc:/qt/qml/krave/assets/logo-64.png"

    // A panel's line in the View menu: ticked while it is open, in whichever window.
    component PanelItem: MenuItem {
        property DockPanel panel: null

        text: panel ? panel.title : ""
        checkable: true
        checked: panel !== null && panel.isOpen
        onTriggered: panel.isOpen ? panel.close() : panel.open()
    }

    Menu {
        title: qsTr("&File")

        CommandItem { command: bar.commands.newProject }
        CommandItem { command: bar.commands.open }
        MenuSeparator { }
        CommandItem { command: bar.commands.save }
        CommandItem { command: bar.commands.saveAs }
        MenuSeparator { }
        CommandItem { command: bar.commands.importAudio }
        CommandItem { command: bar.commands.exportVideo }
        MenuSeparator { }
        CommandItem { command: bar.commands.quit }
    }

    Menu {
        title: qsTr("&Edit")

        CommandItem { command: bar.commands.undo }
        CommandItem { command: bar.commands.redo }
        MenuSeparator { }
        CommandItem { command: bar.commands.copyNodes }
        CommandItem { command: bar.commands.pasteNodes }
        MenuSeparator { }
        CommandItem { command: bar.commands.selectAll }
        CommandItem { command: bar.commands.deleteNodes }
    }

    Menu {
        title: qsTr("&Graph")

        AddNodeMenu {
            title: qsTr("Add node")
            enabled: bar.commands.unlocked
            onPicked: typeId => bar.addNodeRequested(typeId)
        }
        CommandItem { command: bar.commands.rename }
        MenuSeparator { }
        CommandItem { command: bar.commands.arrange }
        CommandItem { command: bar.commands.fitGraph }
        CommandItem { command: bar.commands.zoomGraphToFull }
    }

    Menu {
        title: qsTr("&Playback")

        CommandItem { command: bar.commands.playPause }
        CommandItem { command: bar.commands.stop }
        CommandItem { command: bar.commands.backToStart }
        MenuSeparator { }
        CommandItem { command: bar.commands.remix }
    }

    Menu {
        title: qsTr("&View")

        PanelItem { panel: bar.dock.panel("graph") }
        PanelItem { panel: bar.dock.panel("properties") }
        PanelItem { panel: bar.dock.panel("timeline") }
        MenuItem {
            text: qsTr("Reset the panel layout")
            onTriggered: bar.dock.resetLayout()
        }
        MenuSeparator { }
        MenuItem {
            text: qsTr("Composition guides")
            checkable: true
            checked: bar.stage.guidesVisible
            onTriggered: bar.stage.guidesVisible = !bar.stage.guidesVisible
        }
    }

    trailing: [
        // Decoding runs in the background and can take a while on a long file, so it is
        // said here, where it stays in view whatever panel is open.
        Row {
            anchors.verticalCenter: parent.verticalCenter
            visible: audioEngine.loading
            spacing: bar.theme.metrics.spacingSmall
            rightPadding: bar.theme.metrics.spacing

            BusyIndicator {
                anchors.verticalCenter: parent.verticalCenter
                width: 14
                height: 14
                running: audioEngine.loading
                color: bar.theme.palette.accent
            }
            Label {
                anchors.verticalCenter: parent.verticalCenter
                textStyle: "secondary"
                text: audioEngine.loadProgress >= 0
                      ? qsTr("Decoding %1%").arg(Math.round(audioEngine.loadProgress * 100))
                      : qsTr("Decoding…")
            }
        },
        Row {
            anchors.verticalCenter: parent.verticalCenter
            visible: !ffmpegAvailable
            spacing: bar.theme.metrics.spacingSmall
            rightPadding: bar.theme.metrics.spacing

            Icon {
                anchors.verticalCenter: parent.verticalCenter
                name: "warning"
                color: bar.theme.palette.warning
            }
            Label {
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("ffmpeg not found — import and export are unavailable")
                color: bar.theme.palette.warning
            }
        },
        Button {
            text: qsTr("Import audio")
            iconName: "import"
            enabled: bar.commands.importAudio.enabled
            onClicked: bar.commands.importAudio.trigger()
        },
        Button {
            text: qsTr("Export video")
            iconName: "export"
            primary: true
            enabled: bar.commands.exportVideo.enabled
            onClicked: bar.commands.exportVideo.trigger()
        }
    ]
}
