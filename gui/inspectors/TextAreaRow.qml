import QtQuick
import Quilt.Style
import Quilt.Controls

// Text of several lines. It grows with the text up to a point and then scrolls. As in a TextRow,
// what is typed is there at once, and Esc puts back what was there.
//
// Under its label rather than beside it, and as wide as the panel: whole sentences in half the
// width would break three times each.
NodeRow {
    id: row

    property alias placeholder: field.placeholderText
    property alias minimumLines: field.minimumLines
    property alias maximumLines: field.maximumLines

    readonly property real labelHeight: Theme.metrics.rowHeight

    fill: false
    implicitHeight: row.labelHeight + field.implicitHeight + 4

    TextArea {
        id: field

        // Its parent is where a PropertyRow has room for a control, beside the label. The row
        // puts it in the middle of its own height, which leaves half a label to go down.
        x: Theme.metrics.gutter - (parent ? parent.x : 0)
        width: row.width - Theme.metrics.gutter - Theme.metrics.panelPadding
        height: implicitHeight
        transform: Translate { y: row.labelHeight / 2 }

        live: true
        text: row.held ?? ""
        onEdited: value => row.write(value)
    }
}
