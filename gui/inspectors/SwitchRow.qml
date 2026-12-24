import QtQuick
import Quilt.Controls

// Turns a whole feature of the node on or off, with the rows under it depending on it.
// For a detail that is merely yes or no, CheckRow.
NodeRow {
    id: row

    Switch {
        checked: row.held ?? false
        defaultValue: row.initial
        onEdited: value => row.write(value)
    }
}
