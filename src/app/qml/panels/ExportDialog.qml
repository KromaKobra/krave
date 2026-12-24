import QtQuick
import QtQuick.Dialogs
import QtQuick.Layouts
import Quilt.Controls

import krave
import "../controls"

AppDialog {
    id: root

    title: qsTr("Export video")
    width: 460
    // While it is running this is the only place that says so and the only way to stop
    // it, so it stays until the export is over.
    closePolicy: exportController.exporting
                 ? AppDialog.NoAutoClose
                 : (AppDialog.CloseOnEscape | AppDialog.CloseOnPressOutside)

    readonly property var resolutionPresets: [
        { text: "1280 × 720",             value: "1280x720" },
        { text: "1920 × 1080",            value: "1920x1080" },
        { text: "2560 × 1440",            value: "2560x1440" },
        { text: "3840 × 2160",            value: "3840x2160" },
        { text: qsTr("1080 × 1080 — square"),   value: "1080x1080" },
        { text: qsTr("1080 × 1920 — vertical"), value: "1080x1920" }
    ]

    /// The preset matching the current size, so hand-typed dimensions leave the
    /// dropdown showing nothing rather than lying about which preset is active.
    readonly property string currentPreset: exportController.width + "x" + exportController.height

    function formatEta(seconds) {
        if (!(seconds >= 0))
            return qsTr("estimating…")
        const total = Math.round(seconds)
        if (total < 60)
            return qsTr("%1s remaining").arg(total)
        return qsTr("%1m %2s remaining").arg(Math.floor(total / 60)).arg(total % 60)
    }

    contentItem: ColumnLayout {
        spacing: root.theme.metrics.spacing

        Column {
            Layout.fillWidth: true
            // Rows leave room at the left for the inspector's "modified" dot. There is none
            // here, and the labels should line up with the title above them.
            Layout.leftMargin: -root.theme.metrics.gutter
            enabled: !exportController.exporting

            PropertyRow {
                label: qsTr("Preset")

                ComboBox {
                    model: root.resolutionPresets
                    value: root.currentPreset
                    onEdited: value => {
                        const parts = String(value).split("x")
                        exportController.width = parseInt(parts[0])
                        exportController.height = parseInt(parts[1])
                    }
                }
            }
            PropertyRow {
                label: qsTr("Resolution")
                fill: true

                RowLayout {
                    spacing: root.theme.metrics.spacing

                    // Hard limits, not the soft range a slider has: a size outside them is
                    // one the encoder refuses.
                    NumberField {
                        Layout.fillWidth: true
                        Accessible.name: qsTr("Width")
                        lead: "W"
                        integer: true
                        minimum: 16
                        maximum: 7680
                        suffix: " px"
                        value: exportController.width
                        onEdited: value => exportController.width = value
                    }
                    NumberField {
                        Layout.fillWidth: true
                        Accessible.name: qsTr("Height")
                        lead: "H"
                        integer: true
                        minimum: 16
                        maximum: 4320
                        suffix: " px"
                        value: exportController.height
                        onEdited: value => exportController.height = value
                    }
                }
            }
            PropertyRow {
                label: qsTr("Frame rate")
                fill: true

                RowLayout {
                    spacing: root.theme.metrics.spacing

                    SegmentedButton {
                        Layout.fillWidth: true
                        model: [
                            { text: "24", value: 24 },
                            { text: "30", value: 30 },
                            { text: "60", value: 60 }
                        ]
                        value: exportController.fps
                        onEdited: value => exportController.fps = value
                    }
                    NumberField {
                        Layout.preferredWidth: 84
                        Accessible.name: qsTr("Frames per second")
                        integer: true
                        minimum: 1
                        maximum: 240
                        suffix: " fps"
                        value: exportController.fps
                        onEdited: value => exportController.fps = value
                    }
                }
            }
            PropertyRow {
                label: qsTr("Format")

                ComboBox {
                    model: [
                        { text: qsTr("MP4 — H.264 (widely compatible)"), value: "h264" },
                        { text: qsTr("MOV — ProRes 422 HQ (editing)"), value: "prores" }
                    ]
                    value: exportController.videoCodec
                    onEdited: value => exportController.videoCodec = value
                }
            }
            PropertyRow {
                visible: exportController.videoCodec === "h264"
                label: qsTr("Quality")
                description: qsTr("The encoder's CRF. Lower is better, and a larger file.")

                NumberField {
                    integer: true
                    from: 12
                    to: 30
                    // x264's own limits. The old slider let a typed value past them, and
                    // the export then failed with whatever ffmpeg had to say about it.
                    minimum: 0
                    maximum: 51
                    suffix: " CRF"
                    value: exportController.quality
                    onEdited: value => exportController.quality = value
                }
            }
            PropertyRow {
                label: qsTr("Audio")

                CheckBox {
                    text: qsTr("Embed the original track")
                    checked: exportController.includeAudio
                    onEdited: value => exportController.includeAudio = value
                }
            }
        }

        // ------------------------------------------------------------ summary
        Label {
            Layout.fillWidth: true
            visible: !exportController.exporting
            wrapMode: Text.WordWrap
            textStyle: "hint"
            text: {
                if (!audioEngine.hasTrack)
                    return qsTr("Import an audio track first.")
                const frames = Math.ceil(audioEngine.duration * exportController.fps)
                return qsTr("%1 frames at %2 fps — %3s of audio")
                    .arg(frames)
                    .arg(exportController.fps)
                    .arg(audioEngine.duration.toFixed(1))
            }
        }

        // ----------------------------------------------------------- progress
        ProgressBar {
            Layout.fillWidth: true
            visible: exportController.exporting
            value: exportController.progress
        }
        RowLayout {
            Layout.fillWidth: true
            visible: exportController.exporting

            Label {
                text: qsTr("Frame %1 of %2")
                    .arg(exportController.framesDone)
                    .arg(exportController.totalFrames)
                textStyle: "mono"
            }
            Item { Layout.fillWidth: true }
            Label {
                text: root.formatEta(exportController.etaSeconds)
                textStyle: "secondary"
            }
        }

        Label {
            Layout.fillWidth: true
            visible: text.length > 0
            text: exportController.statusText
            color: exportController.lastError.length > 0 ? root.theme.palette.error
                                                         : root.theme.palette.textSecondary
            wrapMode: Text.WordWrap
        }
    }

    actions: [
        Button {
            visible: exportController.exporting
            text: qsTr("Cancel export")
            onClicked: exportController.cancel()
        },
        Button {
            visible: !exportController.exporting
            text: qsTr("Close")
            flat: true
            onClicked: root.close()
        },
        Button {
            visible: !exportController.exporting
            text: qsTr("Export…")
            iconName: "export"
            primary: true
            enabled: audioEngine.hasTrack && ffmpegAvailable
            onClicked: saveDialog.open()
        }
    ]

    FileDialog {
        id: saveDialog
        title: qsTr("Export video to…")
        fileMode: FileDialog.SaveFile
        defaultSuffix: exportController.suggestedExtension()
        currentFile: audioEngine.hasTrack
                     ? "file:///" + audioEngine.trackTitle + "."
                       + exportController.suggestedExtension()
                     : ""
        nameFilters: exportController.videoCodec === "prores"
                     ? [qsTr("QuickTime movie (*.mov)")]
                     : [qsTr("MP4 video (*.mp4)"), qsTr("QuickTime movie (*.mov)")]
        onAccepted: exportController.start(selectedFile)
    }
}
