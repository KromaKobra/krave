import QtQuick
import Quilt.Controls

// A dialog that only says something: an error, or the long explanation of a setting.
AppDialog {
    id: root

    property string message: ""

    width: 440

    contentItem: Label {
        text: root.message
        textStyle: "secondary"
        lineHeight: 1.35
        wrapMode: Text.WordWrap
    }

    actions: [
        Button {
            text: qsTr("Close")
            onClicked: root.close()
        }
    ]
}
