import QtQuick

// The editor's keyboard shortcuts, for the window this is put in.
//
// One of these per window. They are window shortcuts on purpose: Qt holds those back while
// a modal dialog is open over the window, so Delete cannot reach a node from behind the
// export dialog. An application-wide shortcut would.
Item {
    id: root

    required property Commands commands

    // Shortcuts are matched before the focused item sees the key, so Space and Delete have
    // to stand down while it is being typed into, or they eat the keystroke.
    //
    // Two kinds of item are: a text input, which is anything with an input method, and a
    // Quilt number field, which is not one until the first key arrives and turns it into
    // one. `beginEdit` is how to tell the second.
    readonly property bool typing: {
        const item = root.Window.window ? root.Window.window.activeFocusItem : null
        return item !== null && (item.inputMethodComposing !== undefined
                                 || typeof item.beginEdit === "function")
    }

    Instantiator {
        model: root.commands.all

        delegate: Shortcut {
            required property Command modelData

            sequences: modelData.keys
            enabled: modelData.enabled && !(modelData.typable && root.typing)
            onActivated: modelData.trigger()
        }
    }
}
