import QtQuick
import Quilt.Controls

// Random motion, for whatever has a place on the canvas: every drawn layer, and a Transform.
Section {
    id: root

    /// As on NodeInspector.
    required property var node

    title: qsTr("Wiggle")
    key: "wiggle"

    NumberRow {
        node: root.node; name: "wiggleX"
        label: qsTr("Wiggle X")
        info: qsTr("How far it wanders to either side, as a fraction of the canvas "
                   + "width. 0 is off.")
        details: qsTr("The motion is random but smooth, and it belongs to the moment in "
                      + "the track: the same second always looks the same, in the "
                      + "preview, after a seek and in the export. It stands still while "
                      + "the music is paused.\n\n"
                      + "Link this to a separator to make hits throw the layer about. A "
                      + "picture that fills the canvas needs to be a little bigger than "
                      + "it, or its edges come into view.")
        from: 0; to: 0.2; step: 0.001
    }
    NumberRow {
        node: root.node; name: "wiggleY"
        label: qsTr("Wiggle Y")
        info: qsTr("How far it wanders up and down, as a fraction of the canvas height. "
                   + "0 is off.")
        from: 0; to: 0.2; step: 0.001
    }
    NumberRow {
        node: root.node; name: "wiggleRotation"
        label: qsTr("Wiggle rotation")
        info: qsTr("How far it tilts to either side. A degree or two is plenty for a "
                   + "camera held by hand.")
        from: 0; to: 45; step: 0.1; unit: "°"
    }
    NumberRow {
        node: root.node; name: "wiggleSpeed"
        label: qsTr("Wiggle speed")
        info: qsTr("New directions a second. Below 1 drifts, above 4 shakes.")
        from: 0; to: 12; step: 0.05
    }
    NumberRow {
        node: root.node; name: "wiggleSeed"
        label: qsTr("Wiggle pattern")
        info: qsTr("Which random motion. Layers with the same number and speed move "
                   + "together; give one another number to set it loose.")
        from: 0; to: 99; step: 1; integer: true
    }
}
