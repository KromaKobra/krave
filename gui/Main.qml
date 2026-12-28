import QtQuick
import QtQuick.Dialogs
import Quilt
import Quilt.Style
import Quilt.Controls

import krave
import "controls"
import "panels"
import "shell"

// The editor's window: a title bar over four panels, which the user can move, stack, close
// and pop out into windows of their own.
//
// Composition only. What the user can do is in shell/Commands.qml; what each panel shows is
// in panels/. This file puts them in one window and answers the commands that need a dialog.
ApplicationWindow {
    id: window

    width: 1500
    height: 940
    // The panels know how small they can be. Together they can ask for more than a small
    // screen has, and a squeezed window beats one whose far side cannot be reached.
    minimumWidth: Math.max(760, Math.min(Screen.width, dock.minimumWidth))
    minimumHeight: Math.max(480, Math.min(Screen.height,
                                          dock.minimumHeight + titleBar.height + notice.height))
    visible: true
    frameless: true

    title: qsTr("Krave — %1%2")
        .arg(project.displayName)
        .arg(project.modified ? " •" : "")

    // For every window, the popped-out ones included.
    Component.onCompleted: Theme.spec = Appearance.theme

    function showError(message) {
        errorDialog.message = message
        errorDialog.open()
    }

    // --------------------------------------------------------- unsaved changes
    //
    // New, Open, Quit and closing the window all come through leave().

    /// Set on the way out for good. Quitting closes the window, which would ask once more.
    property bool leaving: false

    function leave(then) {
        if (!project.modified) {
            then()
            return
        }
        // It may have been asked for in a panel in another window, on top of this one.
        window.raise()
        window.requestActivate()
        unsavedDialog.ask(then)
    }

    /// Save, and go on with `then` only if that worked.
    function saveThen(then) {
        if (project.filePath === "") {
            saveDialog.then = then
            saveDialog.open()
        } else if (project.saveCurrent()) {
            then()
        } else {
            window.showError(project.lastError)
        }
    }

    onClosing: close => {
        if (window.leaving || !project.modified)
            return
        close.accepted = false
        window.leave(() => {
            window.leaving = true
            window.close()
        })
    }

    Commands {
        id: editorCommands

        onLeaveRequested: then => window.leave(then)
        onQuitRequested: {
            window.leaving = true
            Qt.quit()
        }
        onOpenDialogRequested: openDialog.open()
        onSaveDialogRequested: saveDialog.open()
        onImportDialogRequested: audioDialog.open()
        onExportDialogRequested: exportDialog.open()
        // The name is asked for in the graph, and what is asked in a closed panel is not
        // seen. NodeGraphPanel hears this one itself.
        onRenameRequested: graphPanel.open()
        // Likewise.
        onPasteRequested: graphPanel.open()
        // The settings of the remix are the Audio node's.
        onRemixRequested: {
            propertiesPanel.open()
            nodeGraph.selectedNodeId = nodeGraph.audioNode.nodeId
        }
    }

    CommandShortcuts { commands: editorCommands }

    menuBar: EditorTitleBar {
        id: titleBar

        commands: editorCommands
        dock: dock
        stage: stage
        onAddNodeRequested: typeId => {
            graphPanel.open()
            graph.addNode(typeId)
        }
    }

    // Whatever the session restore could not bring back. Empty on a normal launch, and
    // zero-height when empty.
    header: NoticeBar {
        id: notice
        text: sessionWarning
    }

    // ------------------------------------------------------------------ panels
    //
    // The contents are switched off during an export, not only covered by the dialog. The
    // dialog is modal in its own window, and a popped-out panel is in another -- where a
    // topology change would reset a RenderList that two live scene graphs are iterating.
    DockArea {
        id: dock

        anchors.fill: parent
        autoSaveKey: "editor"
        // The id is not `commands`: in here that name is the window's own property, and the
        // binding would be to itself.
        windowComponent: Component {
            PanelWindow { commands: editorCommands }
        }

        DockPanel {
            id: graphPanel
            panelId: "graph"
            title: qsTr("Node graph")
            area: Dock.Left
            areaSize: 0.26
            minimumWidth: 280
            minimumHeight: 200

            NodeGraphPanel {
                id: graph
                anchors.fill: parent
                commands: editorCommands
                enabled: editorCommands.unlocked
            }
        }
        DockPanel {
            panelId: "canvas"
            title: qsTr("Canvas")
            area: Dock.Center
            // The one panel the editor is no use without. It can still be popped out.
            closable: false
            background: Appearance.colors.stage
            minimumWidth: 320
            minimumHeight: 240

            CanvasStage {
                id: stage
                anchors.fill: parent
                pointedId: graph.pointedId
                onNodePicked: nodeId => graph.reveal(nodeId)
            }
        }
        DockPanel {
            id: propertiesPanel
            panelId: "properties"
            title: qsTr("Properties")
            area: Dock.Right
            areaSize: 0.23
            minimumWidth: 260
            minimumHeight: 200

            PropertyPanel {
                anchors.fill: parent
                enabled: editorCommands.unlocked
            }
        }
        // Declared last so that it runs under all three.
        DockPanel {
            panelId: "timeline"
            title: qsTr("Timeline")
            area: Dock.Bottom
            areaSize: 0.17
            minimumWidth: 420
            minimumHeight: 104

            TimelinePanel {
                anchors.fill: parent
                commands: editorCommands
                enabled: editorCommands.unlocked
            }
        }
    }

    // ----------------------------------------------------------------- dialogs
    FileDialog {
        id: audioDialog
        title: qsTr("Import audio track")
        nameFilters: [
            qsTr("Audio files (*.mp3 *.wav *.flac *.aac *.m4a *.ogg *.opus *.wma)"),
            qsTr("All files (*)")
        ]
        onAccepted: audioEngine.importFile(selectedFile)
    }

    FileDialog {
        id: openDialog
        title: qsTr("Open visualizer project")
        // .mvproj is what a .krv was called before; what is in one is the same.
        nameFilters: [qsTr("Visualizer projects (*.krv *.mvproj *.json)")]
        onAccepted: {
            if (!project.load(selectedFile))
                window.showError(project.lastError)
        }
    }

    FileDialog {
        id: saveDialog

        /// What to go on with once it is saved, if it was asked for on the way to something.
        property var then: null

        title: qsTr("Save visualizer project")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "krv"
        nameFilters: [qsTr("Visualizer projects (*.krv)")]
        onAccepted: {
            const then = saveDialog.then
            saveDialog.then = null
            if (!project.save(selectedFile))
                window.showError(project.lastError)
            else if (then)
                then()
        }
        onRejected: saveDialog.then = null
    }

    UnsavedDialog {
        id: unsavedDialog
        onSaveRequested: then => window.saveThen(then)
    }

    ExportDialog { id: exportDialog }

    // ------------------------------------------------------------------ errors
    NoteDialog {
        id: errorDialog
        title: qsTr("Something went wrong")
        width: Math.min(520, window.width - 120)
    }

    Connections {
        target: audioEngine
        function onErrorOccurred(message) { window.showError(message) }
    }
}
