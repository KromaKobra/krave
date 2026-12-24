import QtQuick
import Quilt.Style
import Quilt.Controls

// A line of explanation between rows, lined up with their labels.
Item {
    id: root

    property alias text: label.text
    property alias elide: label.elide
    /// Something is wrong, rather than merely worth knowing.
    property bool warning: false

    width: parent ? parent.width : 0
    // Follows `visible` so that a hidden note leaves no gap in the Column it is in.
    height: visible ? label.implicitHeight + Theme.metrics.spacing : 0

    Icon {
        id: icon
        x: Theme.metrics.gutter
        y: 4
        visible: root.warning
        name: "warning"
        color: Theme.palette.warning
    }
    Label {
        id: label
        x: Theme.metrics.gutter + (root.warning ? icon.width + 6 : 0)
        y: 4
        width: root.width - x - Theme.metrics.panelPadding
        textStyle: "hint"
        color: root.warning ? Theme.palette.warning : Theme.palette.textTertiary
        wrapMode: elide === Text.ElideNone ? Text.WordWrap : Text.NoWrap
    }
}
