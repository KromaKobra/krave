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
        // Return is the end of it, so let go of the keyboard. A text field with the cursor in
        // it keeps Ctrl+Z to itself, and would go on doing so with nothing left to take back.
        onAccepted: field.focus = false
    }
}
