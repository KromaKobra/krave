import QtQuick
import Quilt.Controls

// A number. Drag it, step it, or type it.
//
// `from` and `to` are the range a drag covers, and only a suggestion: a typed value may go
// past them. Whoever types 6 into a 0..4 gamma means it.
NodeRow {
    id: row

    property alias from: field.from
    property alias to: field.to
    property alias step: field.step
    property alias integer: field.integer
    property string unit: ""

    NumberField {
        id: field
        step: 0.01
        suffix: row.unit === "" || row.unit === "°" ? row.unit : " " + row.unit
        value: row.held ?? 0
        defaultValue: row.initial
        onEdited: value => row.write(value)
    }
}
