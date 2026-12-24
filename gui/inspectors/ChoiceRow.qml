import QtQuick
import Quilt.Controls

// One of two or three options, all in view. For options too long for that, ComboRow.
NodeRow {
    id: row

    /// [{ text, value }]
    property alias options: field.model

    SegmentedButton {
        id: field
        value: row.held
        defaultValue: row.initial
        onEdited: value => row.write(value)
    }
}
