import QtQuick
import Quilt.Controls

// A line of text. `live`, so the canvas and the graph follow every keystroke; Esc still
// puts back what was there.
NodeRow {
    id: row

    property alias placeholder: field.placeholderText

    TextField {
        id: field
        live: true
        text: row.held ?? ""
        onEdited: value => row.write(value)
    }
}
