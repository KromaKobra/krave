import QtQuick
import Quilt.Style

// One thing the user can tell the editor to do.
//
// A Quilt Action, with the keys kept beside it instead of in `shortcut`. Qt fires an
// Action's own shortcut only in the window its menu is in, and a panel can be popped out
// into a window that has no menus. So the keys are data here, and CommandShortcuts turns
// them into real shortcuts in every window the editor has open.
Action {
    /// Key sequences: strings, or StandardKey values. The first is the one menus show.
    property var keys: []
    /// The keys mean something to a text field too (Space, Delete, F), so they stand down
    /// while one is being typed into.
    property bool typable: false
}
