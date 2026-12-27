// Transport and timeline.
//
// The waveform is painted once per track from a precomputed min/max envelope
// (AudioEngine::waveform), never from the full PCM array. Playback progress is a
// clip rectangle over a second copy of that painting, so advancing the playhead
// costs no repaint at all.
import QtQuick
import QtQuick.Layouts
import Quilt.Style
import Quilt.Controls

import krave
import "../controls"
import "../shell"

Item {
    id: root

    required property Commands commands

    readonly property real duration: audioEngine.duration
    readonly property bool ready: audioEngine.hasTrack && duration > 0

    function formatTime(seconds) {
        if (!isFinite(seconds) || seconds < 0)
            seconds = 0
        const total = Math.floor(seconds)
        const m = Math.floor(total / 60)
        const s = total % 60
        const cs = Math.floor((seconds - total) * 100)
        return String(m).padStart(2, "0") + ":" + String(s).padStart(2, "0")
             + "." + String(cs).padStart(2, "0")
    }

    function formatClock(seconds) {
        const total = Math.round(seconds)
        return Math.floor(total / 60) + ":" + String(total % 60).padStart(2, "0")
    }

    /// Tick spacing that lands on a round number of seconds and leaves roughly
    /// `targetCount` labels across the strip.
    function tickStep(targetCount) {
        if (!ready || targetCount < 1)
            return 1
        const raw = duration / targetCount
        const steps = [0.5, 1, 2, 5, 10, 15, 30, 60, 120, 300, 600]
        for (let i = 0; i < steps.length; ++i) {
            if (raw <= steps[i])
                return steps[i]
        }
        return 900
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.metrics.spacingLarge
        anchors.topMargin: Theme.metrics.spacing
        spacing: Theme.metrics.spacing

        // ----------------------------------------------------------- transport
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.metrics.spacingSmall

            IconButton {
                iconName: "skip-back"
                enabled: root.commands.backToStart.enabled
                tip: qsTr("Back to start")
                onClicked: root.commands.backToStart.trigger()
            }
            IconButton {
                Layout.preferredWidth: 34
                Layout.preferredHeight: 34
                iconName: audioEngine.playing ? "pause" : "play"
                styleName: "playButton"
                enabled: root.commands.playPause.enabled
                tip: audioEngine.playing ? qsTr("Pause (Space)") : qsTr("Play (Space)")
                onClicked: root.commands.playPause.trigger()
            }
            IconButton {
                iconName: "stop"
                enabled: root.commands.stop.enabled
                tip: qsTr("Stop")
                onClicked: root.commands.stop.trigger()
            }

            Label {
                Layout.leftMargin: Theme.metrics.spacing
                text: root.formatTime(audioEngine.position)
                textStyle: "mono"
            }
            Label {
                // The ruler says it too. In a narrow panel the room is needed for the buttons.
                visible: root.width >= 540
                text: "/ " + root.formatTime(root.duration)
                textStyle: "mono"
                color: Theme.palette.textTertiary
            }

            Item { Layout.fillWidth: true }

            Tag {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.maximumWidth: implicitWidth
                visible: audioEngine.hasTrack
                text: audioEngine.trackTitle
            }
            // For the remix that takes a while. Most are there before this would be.
            BusyIndicator {
                visible: showing
                running: audioEngine.remixing && !audioEngine.loading
            }
            Button {
                Layout.rightMargin: Theme.metrics.spacing

                readonly property var settings: nodeGraph.audioNode
                readonly property real speed: settings ? settings.speed : 1

                objectName: "remixButton"
                // The speed, because it is why the track is not as long as it was.
                text: speed === 1 ? qsTr("Remix")
                                  : qsTr("Remix %1×").arg(Math.round(speed * 100) / 100)
                styleName: "choice"
                checkable: true
                checked: settings !== null && settings.remixed
                enabled: root.commands.remix.enabled
                Accessible.description: qsTr("Speed, pitch and equalizer")
                onClicked: root.commands.remix.trigger()
            }
            IconButton {
                iconName: audioEngine.volume > 0 ? "speaker" : "speaker-mute"
                tip: audioEngine.volume > 0 ? qsTr("Mute") : qsTr("Unmute")

                property real restoreVolume: 1

                onClicked: {
                    if (audioEngine.volume > 0) {
                        restoreVolume = audioEngine.volume
                        audioEngine.volume = 0
                    } else {
                        audioEngine.volume = restoreVolume > 0 ? restoreVolume : 1
                    }
                }
            }
            Slider {
                Layout.preferredWidth: 90
                Accessible.name: qsTr("Volume")
                value: audioEngine.volume
                onEdited: value => audioEngine.volume = value
            }
        }

        // ------------------------------------------------------------- ruler
        Item {
            id: ruler

            Layout.fillWidth: true
            Layout.preferredHeight: root.ready ? 14 : 0
            visible: root.ready

            readonly property real step: root.tickStep(Math.max(2, Math.round(width / 100)))

            Repeater {
                model: root.ready ? Math.floor(root.duration / ruler.step) + 1 : 0

                delegate: Item {
                    required property int index

                    readonly property real seconds: index * ruler.step
                    x: (seconds / root.duration) * ruler.width
                    height: ruler.height

                    Rectangle {
                        width: 1
                        height: 4
                        anchors.bottom: parent.bottom
                        color: Theme.alpha(Theme.palette.text, 0.22)
                    }

                    Label {
                        x: 4
                        // Drop the last label rather than let it run off the end.
                        visible: parent.x + x + implicitWidth <= ruler.width
                        text: root.formatClock(parent.seconds)
                        textStyle: "monoSmall"
                    }
                }
            }
        }

        // ---------------------------------------------------------- waveform
        Item {
            id: strip

            Layout.fillWidth: true
            Layout.fillHeight: true

            function timeToX(t) {
                return root.ready ? (t / root.duration) * width : 0
            }

            function xToTime(x) {
                return root.ready
                    ? Math.max(0, Math.min(root.duration, (x / width) * root.duration)) : 0
            }

            readonly property real playheadX: timeToX(audioEngine.position)

            Rectangle {
                anchors.fill: parent
                radius: Theme.metrics.controlRadius
                color: Theme.palette.canvas
                clip: true

                // Unplayed: a quiet neutral envelope.
                WaveformStrip {
                    anchors.fill: parent
                    fill: Theme.mix(Theme.palette.canvas, Theme.palette.text, 0.32)
                }

                // Played: the same envelope in the accent, revealed by a clip that
                // tracks the playhead. Moving it repaints nothing.
                Item {
                    width: Math.max(0, strip.playheadX)
                    height: parent.height
                    clip: true

                    WaveformStrip {
                        width: strip.width
                        height: parent.height
                        fill: Theme.mix(Theme.palette.accent, Theme.palette.text, 0.35)
                    }
                }
            }

            Rectangle {
                visible: root.ready
                width: 2
                radius: 1
                color: Theme.palette.accent
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                x: strip.playheadX - width / 2

                Rectangle {
                    width: 10
                    height: 10
                    radius: 5
                    color: Theme.palette.accent
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.top: parent.top
                    anchors.topMargin: -3
                }
            }

            Label {
                anchors.centerIn: parent
                visible: !audioEngine.hasTrack
                text: audioEngine.loading
                      ? qsTr("Decoding audio…")
                      : qsTr("Import an audio track to begin")
                textStyle: "hint"
            }

            MouseArea {
                id: scrubArea

                anchors.fill: parent
                enabled: root.ready
                cursorShape: root.ready ? Qt.PointingHandCursor : Qt.ArrowCursor

                // Scrubbing is silent: stop the sink once on press, move the playhead
                // freely while dragging, and pick playback back up on release. Seeking
                // while paused touches no audio device, so the drag stays smooth.
                property bool resumeAfterScrub: false

                function finishScrub() {
                    if (!resumeAfterScrub)
                        return
                    resumeAfterScrub = false
                    audioEngine.play()
                }

                onPressed: (mouse) => {
                    resumeAfterScrub = audioEngine.playing
                    if (resumeAfterScrub)
                        audioEngine.pause()
                    audioEngine.seek(strip.xToTime(mouse.x))
                }
                onPositionChanged: (mouse) => {
                    if (pressed)
                        audioEngine.seek(strip.xToTime(mouse.x))
                }
                onReleased: scrubArea.finishScrub()
                onCanceled: scrubArea.finishScrub()
            }
        }
    }
}
