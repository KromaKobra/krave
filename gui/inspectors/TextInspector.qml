import QtQuick
import Quilt.Controls

// Content, typography and movement for a text layer.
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

        FontRows { node: root.node }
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
        ColorRow {
            node: root.node; name: "color"
            label: qsTr("Colour")
            info: qsTr("The colour the text is drawn in.")
        }
    }

    Section {
        title: qsTr("Glitch")
        key: "text.glitch"

        SwitchRow {
            node: root.node; name: "glitchEnabled"
            label: qsTr("Glitch")
            info: qsTr("Tears the line into slices for a moment and pulls its colours apart.")
        }
        NumberRow {
            node: root.node; name: "glitchAmount"
            label: qsTr("Glitch amount")
            info: qsTr("How violent it is. 0 is off.")
            details: qsTr("To glitch on the kick, set this to 0 and link it to a separator that "
                          + "hears the kick. Without a link the text glitches by itself now and "
                          + "then.\n\n"
                          + "What it does belongs to the moment in the track: the same second always "
                          + "looks the same, in the preview, after a seek and in the export. All "
                          + "texts are hit together.")
            from: 0; to: 1; step: 0.01
            minimum: 0; maximum: 1
            visible: root.node?.glitchEnabled === true
        }
        NumberRow {
            node: root.node; name: "glitchOften"
            label: qsTr("How often")
            info: qsTr("The share of moments that may glitch. 0.25 lets through about one hit in "
                       + "four, and 1 all of them.")
            from: 0; to: 1; step: 0.01
            minimum: 0; maximum: 1
            visible: root.node?.glitchEnabled === true
        }
        NumberRow {
            node: root.node; name: "glitchSplit"
            label: qsTr("Colour split")
            info: qsTr("How far red and blue come away from the letters, as a fraction of the "
                       + "font size. Thin letters are easier to read with less.")
            from: 0; to: 0.5; step: 0.01
            minimum: 0; maximum: 0.5
            visible: root.node?.glitchEnabled === true
        }
    }

    Section {
        title: qsTr("Light sweep")
        key: "text.sweep"

        SwitchRow {
            node: root.node; name: "sweepEnabled"
            label: qsTr("Light sweep")
            info: qsTr("A streak of light that crosses the letters every few seconds.")
        }
        NumberRow {
            node: root.node; name: "sweepEvery"
            label: qsTr("Every")
            info: qsTr("The time from one streak to the next.")
            from: 0.5; to: 30; step: 0.1; unit: "s"
            minimum: 0.1
            visible: root.node?.sweepEnabled === true
        }
        NumberRow {
            node: root.node; name: "sweepTakes"
            label: qsTr("Takes")
            info: qsTr("How long a streak needs to get across.")
            from: 0.1; to: 10; step: 0.1; unit: "s"
            minimum: 0.05
            visible: root.node?.sweepEnabled === true
        }
        NumberRow {
            node: root.node; name: "sweepWidth"
            label: qsTr("Streak width")
            info: qsTr("How far the light reaches to each side, as a fraction of the line.")
            from: 0.02; to: 1; step: 0.01
            minimum: 0.01
            visible: root.node?.sweepEnabled === true
        }
        ColorRow {
            node: root.node; name: "sweepColor"
            label: qsTr("Streak colour")
            info: qsTr("The colour of the light. White does not show on white text.")
            visible: root.node?.sweepEnabled === true
        }
        NumberRow {
            node: root.node; name: "sweepGlow"
            label: qsTr("Streak glow")
            info: qsTr("How much light there is around the letters the streak is on.")
            from: 0; to: 1; step: 0.01
            minimum: 0; maximum: 1
            visible: root.node?.sweepEnabled === true
        }
    }
}
