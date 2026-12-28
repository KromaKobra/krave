import QtQuick

// Everything the user can tell the editor to do, once.
//
// The menus, the title bar's buttons and the keyboard all go through these, so they cannot
// drift apart: a command that is greyed out in the menu is dead on the keyboard too.
//
// What a command needs from the window -- a dialog, the graph's view -- it asks for with a
// signal. Main.qml has the answers.
QtObject {
    id: root

    /// Something is about to replace the project or close it. `then` does that, and is to be
    /// called once it is settled what happens to changes that have not been saved.
    signal leaveRequested(var then)
    signal quitRequested()
    signal openDialogRequested()
    signal saveDialogRequested()
    signal importDialogRequested()
    signal exportDialogRequested()
    signal remixRequested()
    signal renameRequested(int nodeId)
    signal pasteRequested()
    signal arrangeRequested()
    signal fitGraphRequested()
    signal zoomGraphToFullRequested()

    // Nothing may change the document while it is being exported. The export dialog is
    // modal, which is enough for its own window, but a panel popped out into another one
    // is not behind it -- and a topology change resets a RenderList that two live scene
    // graphs are iterating.
    readonly property bool unlocked: !exportController.exporting
    /// The one that is selected, or 0 with none or several.
    readonly property int selectedId: nodeGraph.selectedNodeId

    // ------------------------------------------------------------------- file
    readonly property Command newProject: Command {
        text: qsTr("New")
        keys: [StandardKey.New]
        enabled: root.unlocked
        onTriggered: root.leaveRequested(() => project.newProject())
    }
    readonly property Command open: Command {
        text: qsTr("Open…")
        keys: [StandardKey.Open]
        enabled: root.unlocked
        // Asked before choosing a file rather than after, so that nobody picks one only to
        // be asked about another.
        onTriggered: root.leaveRequested(() => root.openDialogRequested())
    }
    readonly property Command save: Command {
        text: qsTr("Save")
        keys: [StandardKey.Save]
        // A project that has never been saved has no path to save to, and says so.
        onTriggered: if (!project.saveCurrent()) root.saveDialogRequested()
    }
    readonly property Command saveAs: Command {
        text: qsTr("Save as…")
        keys: [StandardKey.SaveAs]
        onTriggered: root.saveDialogRequested()
    }
    readonly property Command importAudio: Command {
        text: qsTr("Import audio…")
        keys: ["Ctrl+I"]
        enabled: root.unlocked && !audioEngine.loading
        onTriggered: root.importDialogRequested()
    }
    readonly property Command exportVideo: Command {
        text: qsTr("Export video…")
        keys: ["Ctrl+E"]
        enabled: root.unlocked && audioEngine.hasTrack && ffmpegAvailable
        onTriggered: root.exportDialogRequested()
    }
    readonly property Command quit: Command {
        text: qsTr("Quit")
        keys: [StandardKey.Quit]
        enabled: root.unlocked
        onTriggered: root.leaveRequested(() => root.quitRequested())
    }

    // ------------------------------------------------------------------- edit
    //
    // Undo and redo are not `typable`. A text cursor takes Ctrl+Z for itself before any shortcut sees it,
    // and a number field that is only focused must not hold them back: that is where the
    // keyboard still is after a number has been entered.
    readonly property Command undo: Command {
        text: qsTr("Undo")
        keys: [StandardKey.Undo]
        enabled: root.unlocked && history.canUndo
        onTriggered: history.undo()
    }
    readonly property Command redo: Command {
        text: qsTr("Redo")
        // Both by name: StandardKey.Redo is one or the other, depending on the desktop.
        keys: ["Ctrl+Shift+Z", "Ctrl+Y"]
        enabled: root.unlocked && history.canRedo
        onTriggered: history.redo()
    }
    // These two are `typable`: a number field that is only focused copies and pastes its number.
    readonly property Command copyNodes: Command {
        text: nodeGraph.selectedIds.length > 1 ? qsTr("Copy nodes") : qsTr("Copy node")
        keys: [StandardKey.Copy]
        typable: true
        // There is one Output and one Audio node, so neither is ever copied.
        enabled: nodeGraph.selectedIds.some(id => nodeGraph.canRemove(id))
        onTriggered: nodeClipboard.copy(nodeGraph.selectedIds)
    }
    readonly property Command pasteNodes: Command {
        text: qsTr("Paste nodes")
        keys: [StandardKey.Paste]
        typable: true
        enabled: root.unlocked && nodeClipboard.hasNodes
        onTriggered: root.pasteRequested()
    }
    readonly property Command deleteNodes: Command {
        text: nodeGraph.selectedIds.length > 1 ? qsTr("Delete nodes") : qsTr("Delete node")
        keys: [StandardKey.Delete]
        typable: true
        // The Output and the Audio node stay, whatever else is selected with them.
        enabled: root.unlocked && nodeGraph.selectedIds.some(id => nodeGraph.canRemove(id))
        onTriggered: nodeGraph.removeNodes(nodeGraph.selectedIds)
    }
    // Not `typable` either: in a text field it selects the text.
    readonly property Command selectAll: Command {
        text: qsTr("Select all nodes")
        keys: [StandardKey.SelectAll]
        onTriggered: nodeGraph.selectAll()
    }

    // ------------------------------------------------------------------ graph
    readonly property Command rename: Command {
        text: qsTr("Rename node…")
        keys: ["F2"]
        typable: true
        enabled: root.unlocked && root.selectedId !== 0
        onTriggered: root.renameRequested(root.selectedId)
    }
    readonly property Command arrange: Command {
        text: qsTr("Arrange in rows")
        enabled: root.unlocked
        onTriggered: root.arrangeRequested()
    }
    readonly property Command fitGraph: Command {
        text: qsTr("Fit all")
        keys: ["F"]
        typable: true
        onTriggered: root.fitGraphRequested()
    }
    readonly property Command zoomGraphToFull: Command {
        text: qsTr("Zoom to 100%")
        keys: ["1"]
        typable: true
        onTriggered: root.zoomGraphToFullRequested()
    }

    // --------------------------------------------------------------- playback
    readonly property Command playPause: Command {
        text: audioEngine.playing ? qsTr("Pause") : qsTr("Play")
        keys: ["Space"]
        typable: true
        enabled: root.unlocked && audioEngine.hasTrack
        onTriggered: audioEngine.togglePlay()
    }
    readonly property Command stop: Command {
        text: qsTr("Stop")
        enabled: root.unlocked && audioEngine.hasTrack
        onTriggered: audioEngine.stop()
    }
    readonly property Command backToStart: Command {
        text: qsTr("Back to start")
        enabled: root.unlocked && audioEngine.hasTrack
        onTriggered: audioEngine.seek(0)
    }

    // Without a track as well: a remix is part of the project, and one can be made ready first.
    readonly property Command remix: Command {
        text: qsTr("Remix the track")
        keys: ["R"]
        typable: true
        enabled: root.unlocked
        onTriggered: root.remixRequested()
    }

    /// Every command with keys, for CommandShortcuts. One that is left out of here still
    /// works from its menu, and its keys silently do nothing -- tst_ui checks that none is.
    readonly property list<Command> all: [
        newProject, open, save, saveAs, importAudio, exportVideo, quit,
        undo, redo, copyNodes, pasteNodes, deleteNodes, selectAll, rename, fitGraph,
        zoomGraphToFull, playPause, remix
    ]
}
