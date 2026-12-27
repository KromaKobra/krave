import QtQuick
import Quilt.Style
import Quilt.Controls

// Buttons that each fill in several settings of a node at once.
//
// A style is nothing but values for the settings under it. The one that is lit is the one whose
// values the node has, so there is nothing to save about it, and it goes out as soon as one of
// the settings is changed by hand.
Item {
    id: root

    /// Null only while the selection is going away.
    required property var node

    /// What every style starts from: a value for each of the settings.
    required property var start
    /// [{ key, text, changes }], with what each changes about that.
    required property var styles
    /// In front of every setting's name, for a node that has them more than once.
    property string prefix: ""

    /// The key of the style the settings amount to, or "" when they are none of them.
    readonly property string current: {
        if (!root.node)
            return ""
        const match = root.styles.find(style => {
            const values = root.valuesOf(style)
            return Object.keys(values).every(name => root.node[root.prefix + name] === values[name])
        })
        return match ? match.key : ""
    }

    function valuesOf(style) {
        return Object.assign({}, root.start, style.changes)
    }

    /// All in one go, which makes it one undo.
    function apply(key) {
        const style = root.styles.find(style => style.key === key)
        if (!root.node || !style)
            return
        const values = root.valuesOf(style)
        for (const name in values)
            root.node[root.prefix + name] = values[name]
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
