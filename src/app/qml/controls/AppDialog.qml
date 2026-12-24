import QtQuick
import QtQuick.Templates as T
import Quilt.Style
import Quilt.Controls

// A modal box: a title, the content, and a row of buttons.
//
// Quilt has everything a dialog is made of but no dialog, so this is Qt's template dressed
// in the theme's "dialog" part. The dimming behind it is Quilt's: its ApplicationWindow
// does that for any modal popup.
//
//     AppDialog {
//         title: qsTr("Export video")
//         contentItem: Column { … }
//         actions: [ Button { text: qsTr("Close"); onClicked: … } ]
//     }
T.Dialog {
    id: control

    readonly property ThemeInstance theme: ThemeScope.instance

    /// The buttons, right-aligned along the bottom, the main one last.
    property alias actions: actionRow.data

    anchors.centerIn: T.Overlay.overlay
    modal: true
    focus: true
    padding: control.theme.metrics.spacingHuge
    topPadding: control.theme.metrics.spacingSmall
    bottomPadding: control.theme.metrics.spacing

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding,
                            implicitHeaderWidth, implicitFooterWidth)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding
                             + implicitHeaderHeight + implicitFooterHeight)

    header: Item {
        implicitHeight: 52

        Label {
            anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter
                      leftMargin: control.leftPadding; rightMargin: control.rightPadding }
            text: control.title
            textStyle: "heading"
            elide: Text.ElideRight
        }
    }

    footer: Item {
        implicitHeight: actionRow.implicitHeight + control.theme.metrics.spacingLarge * 2
        implicitWidth: actionRow.implicitWidth + control.leftPadding + control.rightPadding

        Row {
            id: actionRow
            anchors { right: parent.right; rightMargin: control.rightPadding
                      verticalCenter: parent.verticalCenter }
            spacing: control.theme.metrics.spacing
        }
    }

    background: Part {
        kind: Part.Popup
        name: "dialog"
        theme: control.theme
    }

    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: control.theme.motion.duration }
    }
    exit: Transition {
        NumberAnimation { property: "opacity"; from: 1; to: 0; duration: control.theme.motion.durationFast }
    }
}
