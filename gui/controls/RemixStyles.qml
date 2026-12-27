import QtQuick
import Quilt.Style
import Quilt.Controls

// The usual remixes, one click each.
//
// A style is nothing but values for the settings under it. The one that is lit is the one whose
// values the node has, so there is nothing to save about it, and it goes out as soon as one of
// the settings is changed by hand.
Item {
    id: root

    /// The Audio node. Null only while the selection is going away.
    required property var node

    /// What every style starts from: the track as it was imported.
    readonly property var original: ({
        speed: 1, keepPitch: false, pitch: 0,
        eqBass: 0, eqLowMids: 0, eqMids: 0, eqHighMids: 0, eqTreble: 0
    })
    /// What each of them changes about that.
    readonly property var styles: [
        { key: "original", text: qsTr("Original"), changes: {} },
        { key: "nightcore", text: qsTr("Nightcore"), changes: { speed: 1.25 } },
        { key: "slowed", text: qsTr("Slowed"), changes: { speed: 0.85 } },
        { key: "slowedBass", text: qsTr("Slowed + bass"), changes: { speed: 0.85, eqBass: 8 } },
        { key: "bass", text: qsTr("Bass boosted"), changes: { eqBass: 8 } }
    ]

    /// The key of the style the settings amount to, or "" when they are none of them.
    readonly property string current: {
        if (!root.node)
            return ""
        const match = root.styles.find(style => {
            const values = root.valuesOf(style)
            return Object.keys(values).every(name => root.node[name] === values[name])
        })
        return match ? match.key : ""
    }

    function valuesOf(style) {
        return Object.assign({}, root.original, style.changes)
    }

    /// All in one go, which makes it one undo and one remix.
    function apply(key) {
        const style = root.styles.find(style => style.key === key)
        if (!root.node || !style)
            return
        const values = root.valuesOf(style)
        for (const name in values)
            root.node[name] = values[name]
    }

    width: parent ? parent.width : 0
    height: flow.height + Theme.metrics.spacing * 2

    Flow {
        id: flow

        x: Theme.metrics.gutter
        y: Theme.metrics.spacing
        width: root.width - x - Theme.metrics.panelPadding
        spacing: Theme.metrics.spacingSmall

        Repeater {
            model: root.styles

            delegate: Button {
                required property var modelData

                objectName: modelData.key
                text: modelData.text
                styleName: "choice"
                checkable: true
                checked: root.current === modelData.key
                onClicked: root.apply(modelData.key)
            }
        }
    }
}
