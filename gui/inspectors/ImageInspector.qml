import QtQuick
import QtQuick.Dialogs
import Quilt.Style
import Quilt.Controls

// File choice, fill mode and crop for an image node.
//
// The FileDialog lives here rather than in PropertyPanel: it is the only thing
// that opens it, and keeping it alongside its button means the panel has no id
// for this block to reach up into.
LayerInspector {
    id: root

    readonly property string source: root.node?.source ?? ""

    Section {
        title: qsTr("File")
        key: "image.file"

        PropertyRow {
            label: qsTr("Picture")
            description: qsTr("The file this node draws.")
            fill: true

            Row {
                id: pick
                spacing: 4

                Button {
                    width: pick.width - (clear.visible ? clear.width + pick.spacing : 0)
                    iconName: "image"
                    text: root.source === "" ? qsTr("Choose…") : qsTr("Change…")
                    onClicked: imageDialog.open()
                }
                IconButton {
                    id: clear
                    visible: root.source !== ""
                    iconName: "close"
                    tip: qsTr("Clear image")
                    onClicked: root.node.source = ""
                }
            }
        }
        InspectorNote {
            visible: root.source !== ""
            // Paths are stored absolute and are usually far too long to read; the file
            // name is the part that identifies the picture.
            text: decodeURIComponent(root.source.split("/").pop())
            elide: Text.ElideMiddle
        }
        // A picture that used to be there and is not any more would otherwise just draw
        // nothing, which reads as "I set it wrong" rather than "it moved".
        InspectorNote {
            visible: root.source !== "" && thumbnail.status === Image.Error
            warning: true
            text: qsTr("This file is missing or cannot be read.")
        }
        ChoiceRow {
            node: root.node; name: "fillMode"
            label: qsTr("Fill mode")
            info: qsTr("How the image meets its box: Crop fills it and loses the "
                       + "overhang, Fit shows all of it and leaves bars, Stretch "
                       + "distorts it to fit exactly.")
            options: [
                { text: qsTr("Crop"), value: "crop" },
                { text: qsTr("Fit"), value: "fit" },
                { text: qsTr("Stretch"), value: "stretch" }
            ]
        }
    }

    Section {
        title: qsTr("Crop")
        key: "image.crop"

        // The whole source with the crop rectangle drawn over it, so the four numbers below
        // are something you aim rather than something you solve.
        Item {
            width: parent.width
            height: visible ? 128 : 0
            visible: root.source !== "" && thumbnail.status === Image.Ready

            Image {
                id: thumbnail

                anchors { fill: parent; margins: 4 }
                source: root.source
                fillMode: Image.PreserveAspectFit
                // A preview, not the render: decoding the full file here would cost
                // as much as the canvas does.
                sourceSize { width: 480; height: 480 }
            }

            // Scaled to the thumbnail's PAINTED rect, not its item rect: with
            // PreserveAspectFit the two differ on any non-matching aspect, and the
            // outline would sit off the picture it is describing.
            Rectangle {
                readonly property real fitX: thumbnail.x
                    + (thumbnail.width - thumbnail.paintedWidth) / 2
                readonly property real fitY: thumbnail.y
                    + (thumbnail.height - thumbnail.paintedHeight) / 2

                color: "transparent"
                border.width: 1
                border.color: Theme.palette.accent

                x: fitX + (root.node?.cropX ?? 0) * thumbnail.paintedWidth
                y: fitY + (root.node?.cropY ?? 0) * thumbnail.paintedHeight
                width: (root.node?.cropW ?? 1) * thumbnail.paintedWidth
                height: (root.node?.cropH ?? 1) * thumbnail.paintedHeight
            }
        }
        NumberRow {
            node: root.node; name: "cropX"
            label: qsTr("Left")
            info: qsTr("Where the kept region starts across the source image, as a "
                       + "fraction of its width.")
            from: 0; to: 1
        }
        NumberRow {
            node: root.node; name: "cropY"
            label: qsTr("Top")
            info: qsTr("Where the kept region starts down the source image, as a "
                       + "fraction of its height.")
            from: 0; to: 1
        }
        NumberRow {
            node: root.node; name: "cropW"
            label: qsTr("Width")
            info: qsTr("How much of the source's width to keep. 1 is the whole "
                       + "picture; a smaller value zooms in.")
            from: 0.01; to: 1
        }
        NumberRow {
            node: root.node; name: "cropH"
            label: qsTr("Height")
            info: qsTr("How much of the source's height to keep. 1 is the whole "
                       + "picture; a smaller value zooms in.")
            from: 0.01; to: 1
        }

    }

    FileDialog {
        id: imageDialog
        title: qsTr("Choose an image")
        nameFilters: [qsTr("Images (*.png *.jpg *.jpeg *.bmp *.webp)")]
        onAccepted: root.node.source = selectedFile
    }
}
