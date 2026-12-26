import QtQuick
import Quilt.Style
import Quilt.Controls

// Small read-only label for metadata: canvas size, frame rate, a node's type.
Part {
    id: root

    property string text: ""
    /// Drawn in the accent, for the one that names what is being edited.
    property bool accent: false
    /// Text.QtRendering for one that is drawn scaled, where native text blurs.
    property alias renderType: label.renderType

    kind: Part.Button
    name: "tag"
    theme: ThemeScope.instance
    checked: root.accent
    implicitWidth: label.implicitWidth + theme.metrics.spacing * 2
    implicitHeight: label.implicitHeight + theme.metrics.spacingTiny * 2 + 2

    Label {
        id: label
        anchors.centerIn: parent
        text: root.text
        textStyle: "caption"
        color: root.ink
    }
}
