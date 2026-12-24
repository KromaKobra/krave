import QtQuick
import Quilt.Controls

// One of several options, from a list.
NodeRow {
    id: row

    /// [{ text, value }]
    property alias options: field.model

    ComboBox {
        id: field
        value: row.held
        defaultValue: row.initial
        onEdited: value => row.write(value)
    }
}
