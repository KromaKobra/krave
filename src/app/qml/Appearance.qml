pragma Singleton

import QtQuick

import "theme"

// Owns the theme.
//
// A singleton because the theme has to outlive every window that is drawn with it. Panels
// can be popped out into windows of their own, and those are destroyed after the main
// window's contents on the way out; a theme that lived in Main.qml would be gone first,
// and each of them would log a page of null reads as it closed.
//
// Main.qml hands `theme` to Quilt. Everything else reads `Theme` and `ThemeScope` from
// Quilt.Style, and comes here only for the colours Quilt has no role for.
QtObject {
    id: root

    readonly property KraveTheme theme: KraveTheme { }
    readonly property KraveColors colors: root.theme.dark as KraveColors
}
