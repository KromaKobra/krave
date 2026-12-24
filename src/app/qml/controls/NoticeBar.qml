import QtQuick
import QtQuick.Layouts
import Quilt.Style
import Quilt.Controls

// A quiet one-line warning strip across the top of the window.
//
// For things the user should know about but did not ask about -- a session file
// that named a track which has since been deleted. A modal dialog on every launch
// would be out of proportion to that; this states it, stays out of the way, and
// goes away when dismissed.
//
// Collapses to nothing when there is no message, so a normal launch is unaffected.
Part {
    id: root

    property string text: ""
    property bool dismissed: false

    kind: Part.Button
    name: "notice"
    theme: ThemeScope.instance
    visible: text !== "" && !dismissed
    implicitHeight: visible ? row.implicitHeight + theme.metrics.spacingSmall * 2 : 0

    RowLayout {
        id: row

        anchors.fill: parent
        anchors.leftMargin: root.theme.metrics.spacingLarge
        anchors.rightMargin: root.theme.metrics.spacingSmall
        spacing: root.theme.metrics.spacing

        Icon {
            name: "warning"
            theme: root.theme
            color: root.ink
        }
        Label {
            Layout.fillWidth: true
            text: root.text
            color: root.ink
            wrapMode: Text.WordWrap
        }
        IconButton {
            iconName: "close"
            color: root.ink
            tip: qsTr("Dismiss")
            onClicked: root.dismissed = true
        }
    }
}
