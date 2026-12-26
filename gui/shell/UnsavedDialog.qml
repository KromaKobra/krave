import QtQuick
import Quilt.Controls

import "../controls"

// "Save changes?", for whatever is about to replace or close a project that has some.
//
//     unsavedDialog.ask(() => project.newProject())
//
// It only asks. How a project gets saved, and that `then` has to wait until it has been, is
// the window's business.
AppDialog {
    id: root

    /// What the user was on the way to doing.
    property var then: null

    signal saveRequested(var then)

    function ask(then) {
        root.then = then
        root.open()
        // The one to press by just pressing Return. The other two are never a surprise.
        save.forceActiveFocus(Qt.TabFocusReason)
    }

    title: qsTr("Save changes?")
    width: 440

    contentItem: Label {
        text: qsTr("%1 has changes that haven't been saved.").arg(project.displayName)
        textStyle: "secondary"
        lineHeight: 1.35
        wrapMode: Text.WordWrap
    }

    actions: [
        Button {
            objectName: "cancel"
            text: qsTr("Cancel")
            flat: true
            onClicked: root.close()
        },
        Button {
            objectName: "discard"
            text: qsTr("Don't save")
            onClicked: {
                root.close()
                root.then()
            }
        },
        Button {
            id: save
            objectName: "save"
            text: qsTr("Save")
            primary: true
            Keys.onReturnPressed: save.click()
            Keys.onEnterPressed: save.click()
            onClicked: {
                root.close()
                root.saveRequested(root.then)
            }
        }
    ]
}
