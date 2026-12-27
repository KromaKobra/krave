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
    // Whole pixels, because a layout gives nothing else: a quarter of one too few cuts the text.
    implicitWidth: Math.ceil(label.implicitWidth) + theme.metrics.spacing * 2
    implicitHeight: label.implicitHeight + theme.metrics.spacingTiny * 2 + 2

    Label {
        id: label
        anchors.centerIn: parent
        // For one that is given less room than its text takes, like a long title in the timeline.
        width: Math.min(implicitWidth, root.width - root.theme.metrics.spacing * 2)
        elide: Text.ElideRight
        text: root.text
        textStyle: "caption"
        color: root.ink
    }
}
