import QtQuick
import Quilt.Controls

// Content and typography for a text layer.
LayerInspector {
    id: root

    Section {
        title: qsTr("Content")
        key: "text.content"

        TextRow {
            node: root.node; name: "text"
            label: qsTr("Text")
            info: qsTr("What is written on the canvas.")
            placeholder: qsTr("Track title")
        }
        PropertyRow {
            fill: true

            Button {
                text: qsTr("Use track title")
                iconName: "link"
                enabled: audioEngine.hasTrack && root.node !== null
                onClicked: root.node.text = audioEngine.trackTitle
            }
        }
    }

    Section {
        title: qsTr("Type")
        key: "text.type"

        NumberRow {
            node: root.node; name: "fontScale"
            label: qsTr("Font size")
            info: qsTr("Text size as a fraction of canvas height, so it scales "
                       + "with the export resolution instead of shrinking.")
            from: 0.01; to: 0.3; step: 0.001
        }
        ChoiceRow {
            node: root.node; name: "alignment"
            label: qsTr("Alignment")
            info: qsTr("How the text sits within the node's box.")
            options: [
                { text: qsTr("Left"), value: "left" },
                { text: qsTr("Centre"), value: "center" },
                { text: qsTr("Right"), value: "right" }
            ]
        }
        CheckRow {
            node: root.node; name: "bold"
            label: qsTr("Bold")
            info: qsTr("Draws the text in the font's bold weight.")
        }
        ColorRow {
            node: root.node; name: "color"
            label: qsTr("Colour")
            info: qsTr("The colour the text is drawn in.")
        }
    }
}
