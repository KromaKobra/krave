import QtQuick
import Quilt.Controls

// A yes/no detail of the node.
NodeRow {
    id: row

    CheckBox {
        checked: row.held ?? false
        defaultValue: row.initial
        onEdited: value => row.write(value)
    }
}
