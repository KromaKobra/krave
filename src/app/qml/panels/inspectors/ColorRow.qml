import QtQuick
import Quilt.Controls

// A colour, with its opacity.
NodeRow {
    id: row

    ColorField {
        value: row.held ?? "#000000"
        defaultValue: row.initial
        onEdited: value => row.write(value)
    }
}
