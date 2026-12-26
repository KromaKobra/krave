import QtQuick
import Quilt.Controls

// A PropertyRow whose control edits the document.
//
// A drag writes sixty values a second and is one thing to undo. Every Quilt control says when
// an edit starts and ends, and this passes that on, so that no row has to remember to.
PropertyRow {
    id: row

    // A property rather than a child: a PropertyRow takes its first child for the control.
    readonly property Connections gestures: Connections {
        target: row.control
        function onEditStarted() { history.begin(row) }
        function onEditFinished() { history.end(row) }
    }
}
