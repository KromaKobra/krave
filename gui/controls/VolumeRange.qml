import QtQuick
import Quilt.Style
import Quilt.Controls

import krave

// A live volume meter with two handles on it: the volume that counts as quiet, and the
// volume that counts as loud.
//
// The meter is the point. Which numbers suit a track cannot be guessed, but it can be seen:
// put one handle where the level sits between beats, and the other where it reaches on one.
//
// It holds nothing itself. The handles are where `quietAt` and `loudAt` say, and a drag asks
// for new ones with `edited`.
Item {
    id: root

    readonly property ThemeInstance theme: ThemeScope.instance

    /// The volume right now, 0..1.
    property real level: 0
    property real quietAt: 0
    property real loudAt: 1

    /// The three signals of a Quilt value control: from the press to the letting go is one
    /// edit, however many times `edited` comes in between.
    signal editStarted()
    signal edited(real quietAt, real loudAt)
    signal editFinished()

    /// Read by PropertyRow: stretch to the width of the field column.
    readonly property bool fillsRow: true
    readonly property alias track: track

    // Neither handle can pass the other, or end up off the end.
    function moveQuiet(value) {
        root.edited(Math.max(0, Math.min(value, root.loudAt)), root.loudAt)
    }
    function moveLoud(value) {
        root.edited(root.quietAt, Math.min(1, Math.max(value, root.quietAt)))
    }

    implicitWidth: 160
    implicitHeight: track.height + numbers.height + root.theme.metrics.spacingTiny
    height: implicitHeight

    Rectangle {
        id: track

        width: parent.width
        height: Math.round(root.theme.metrics.controlHeight * 0.6)
        radius: root.theme.metrics.controlRadius
        color: root.theme.palette.canvas
        clip: true

        // The part of the volume that does something.
        Rectangle {
            x: root.quietAt * track.width
            width: Math.max(0, root.loudAt - root.quietAt) * track.width
            height: parent.height
            color: root.theme.palette.controlFill
        }
        Rectangle {
            width: Math.max(0, Math.min(1, root.level)) * track.width
            height: parent.height
            color: Theme.alpha(Appearance.colors.portColor("audio"), 0.7)
        }
    }

    component Handle: Rectangle {
        property real at: 0

        // Kept inside the ends, so that a handle at 0 or 1 is all there to take hold of.
        x: Math.max(0, Math.min(track.width - width, at * track.width - width / 2))
        y: -1
        width: 3
        height: track.height + 2
        radius: 1
        color: root.theme.palette.text
    }
    Handle { at: root.quietAt }
    Handle { at: root.loudAt }

    MouseArea {
        id: area

        /// Which handle this drag has: "quiet" or "loud".
        property string held: ""

        function valueAt(x) {
            // To two places, so that what is set is what the numbers underneath say.
            return Math.round(x / track.width * 100) / 100
        }
        function move(x) {
            if (area.held === "quiet")
                root.moveQuiet(area.valueAt(x))
            else
                root.moveLoud(area.valueAt(x))
        }

        anchors.fill: track
        cursorShape: Qt.SizeHorCursor
        // Or the inspector takes a drag that wanders up or down for a scroll.
        preventStealing: true

        onPressed: mouse => {
            const at = mouse.x / track.width
            const toQuiet = Math.abs(at - root.quietAt)
            const toLoud = Math.abs(at - root.loudAt)
            // One on top of the other: the one that can go the way the press is off to. At
            // the top end that is always the quiet one.
            if (toQuiet === toLoud)
                area.held = at < root.quietAt || root.loudAt >= 1 ? "quiet" : "loud"
            else
                area.held = toQuiet < toLoud ? "quiet" : "loud"
            root.editStarted()
            area.move(mouse.x)
        }
        onPositionChanged: mouse => {
            if (pressed)
                area.move(mouse.x)
        }
        onReleased: root.editFinished()
        onCanceled: root.editFinished()
    }

    Item {
        id: numbers

        y: track.height + root.theme.metrics.spacingTiny
        width: parent.width
        height: quietNumber.implicitHeight

        Label {
            id: quietNumber
            x: Math.max(0, Math.min(root.quietAt * parent.width - width / 2,
                                    loudNumber.x - width - root.theme.metrics.spacingSmall))
            text: root.quietAt.toFixed(2)
            textStyle: "monoSmall"
        }
        Label {
            id: loudNumber
            x: Math.max(quietNumber.implicitWidth + root.theme.metrics.spacingSmall,
                        Math.min(parent.width - width, root.loudAt * parent.width - width / 2))
            text: root.loudAt.toFixed(2)
            textStyle: "monoSmall"
        }
    }
}
