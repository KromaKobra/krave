import QtQuick
import Quilt.Style

// A Command in a menu, showing its keys.
MenuItem {
    id: item

    required property Command command

    action: item.command
    shortcutText: keys.nativeText

    // Never fires: it is here because only a Shortcut knows how this platform writes a
    // key sequence. Quilt's MenuItem does the same for an ordinary Action.
    Shortcut {
        id: keys
        enabled: false
        sequences: item.command.keys.length > 0 ? [item.command.keys[0]] : []
    }
}
