pragma Singleton

import QtQuick

// The two typefaces, each the best one this machine has.
//
// Apart from Appearance because the theme reads them while Appearance is still being
// built, and a singleton that needs itself to finish never does.
QtObject {
    /// Inter if it is installed, otherwise the closest thing the platform ships.
    readonly property string sans: pick(
        ["Inter", "Inter Display", "Segoe UI Variable Text", "Segoe UI",
         "SF Pro Text", "Helvetica Neue"])
    readonly property string mono: pick(
        ["JetBrains Mono", "Cascadia Mono", "SF Mono", "Consolas", "Menlo",
         "DejaVu Sans Mono"])

    function pick(candidates) {
        const available = Qt.fontFamilies()
        for (let i = 0; i < candidates.length; ++i) {
            if (available.indexOf(candidates[i]) >= 0)
                return candidates[i]
        }
        return Qt.application.font.family
    }
}
