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
        // Given other options, Qt's ComboBox goes to the first of them. Quilt puts it back from
        // 1.2 on.
        onModelChanged: currentIndex = indexOfValue(value)
    }
}
