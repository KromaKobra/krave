import QtQuick
import QtQuick.Dialogs
import Quilt.Controls

// The words of a song: where they come from, how they are set, and how a line comes on and
// goes off.
//
// A NodeInspector with a layer's sections and not a LayerInspector, which would have them first.
// Without words this node draws nothing, so the words come before anything else.
NodeInspector {
    id: root

    /// What was wrong with the last file, until the words change or another node is shown.
    property string error: ""

    readonly property int lineCount: root.node ? root.node.lineCount : 0
    readonly property int untimedLines: root.node ? root.node.untimedLines : 0
    readonly property string words: root.node ? root.node.lyrics : ""

    /// When the last of the words are over, in seconds of the track as it was imported.
    readonly property real lastTime: root.node ? root.node.lastTime + root.node.delay : 0

    function importFrom(file) {
        // Not in one step: a file that can be read clears the message by changing the words.
        const wrong = root.node.readFile(file)
        root.error = wrong
    }

    function time(seconds) {
        const whole = Math.max(0, Math.floor(seconds))
        return Math.floor(whole / 60) + ":" + String(whole % 60).padStart(2, "0")
    }

    onNodeChanged: root.error = ""
    onWordsChanged: root.error = ""

    Section {
        title: qsTr("Lyrics")
        key: "lyrics.words"

        PropertyRow {
            label: qsTr("File")
            description: qsTr("Reads the words and their times from an .lrc file into the project. "
                              + "The project does not need the file afterwards.")
            fill: true

            Button {
                iconName: "import"
                text: qsTr("Import .lrc…")
                onClicked: lyricsDialog.open()
            }
        }
        InspectorNote {
            visible: root.error !== ""
            warning: true
            text: root.error
        }
        TextAreaRow {
            node: root.node; name: "lyrics"
            label: qsTr("Words")
            info: qsTr("Each line with the time it comes on. Correct the words or the times here, "
                       + "or paste them in.")
            details: qsTr("This is the text of an .lrc file. A line looks like this:\n\n"
                          + "[01:23.45]The words\n\n"
                          + "It comes on 1 minute and 23.45 seconds into the track, as it was "
                          + "imported: a remix that is faster takes the words along.\n\n"
                          + "A time with nothing after it ends the line before. Two lines with the "
                          + "same time are shown together, for a translation. [offset:500] has "
                          + "every line come on half a second sooner.")
            placeholder: "[00:12.00]First line\n[00:15.50]Second line"
            minimumLines: 5
            maximumLines: 12
        }
        InspectorNote {
            visible: root.words.trim() === ""
            text: qsTr("Import an .lrc file, or paste words with their times. Until then there is "
                       + "nothing to show.")
        }
        InspectorNote {
            visible: root.lineCount > 0
            text: {
                if (root.lineCount === 1)
                    return qsTr("1 line, at %1.").arg(root.time(root.node.firstTime))
                return root.lineCount > 1
                    ? qsTr("%1 lines, %2 to %3.").arg(root.lineCount)
                          .arg(root.time(root.node.firstTime)).arg(root.time(root.node.lastTime))
                    : ""
            }
        }
        InspectorNote {
            visible: root.untimedLines > 0
            warning: true
            text: {
                if (root.lineCount === 0) {
                    return qsTr("There are no times in these words, so none of them are shown. A "
                                + "line needs one in front: [01:23.45]The words")
                }
                return root.untimedLines === 1
                    ? qsTr("1 line has no time and is not shown.")
                    : qsTr("%1 lines have no time and are not shown.").arg(root.untimedLines)
            }
        }
        // It looks right at first and is wrong later, so say it now. A second of grace, because
        // the last time in a file is often the end of the track.
        InspectorNote {
            visible: root.lineCount > 0 && audioEngine.hasTrack
                     && root.lastTime > audioEngine.originalDuration + 1
            warning: true
            text: qsTr("The words go on to %1, after the track ends at %2. They may be timed for "
                       + "another version of the song.")
                      .arg(root.time(root.lastTime))
                      .arg(root.time(audioEngine.originalDuration))
        }
        NumberRow {
            node: root.node; name: "delay"
            label: qsTr("Delay")
            info: qsTr("Moves every line: above 0 they come on later, below 0 sooner.")
            details: qsTr("For a file that was timed for another version of the song, with a longer "
                          + "introduction, say.\n\n"
                          + "In seconds of the track as it was imported. A remix that is faster "
                          + "makes the delay shorter along with everything else.")
            from: -10; to: 10; step: 0.05; unit: "s"
        }
        NumberRow {
            node: root.node; name: "longestLine"
            label: qsTr("Longest line")
            info: qsTr("How long a line stays when the next one is a long way off. An empty line "
                       + "with a time ends the one before it sooner.")
            from: 0.5; to: 20; step: 0.1; unit: "s"
            minimum: 0
        }
        NumberRow {
            node: root.node; name: "lineGap"
            label: qsTr("Gap between lines")
            info: qsTr("How long before the next line this one is gone.")
            from: 0; to: 1; step: 0.01; unit: "s"
            minimum: 0
        }
    }

    Section {
        title: qsTr("Type")
        key: "lyrics.type"

        FontRows { node: root.node }
        NumberRow {
            node: root.node; name: "fontScale"
            label: qsTr("Font size")
            info: qsTr("Text size as a fraction of canvas height, so it scales "
                       + "with the export resolution instead of shrinking.")
            from: 0.01; to: 0.3; step: 0.001
        }
        NumberRow {
            node: root.node; name: "letterSpacing"
            label: qsTr("Letter spacing")
            info: qsTr("Room between the letters, as a fraction of the font size.")
            from: -0.1; to: 0.5; step: 0.005
        }
        ChoiceRow {
            node: root.node; name: "capitals"
            label: qsTr("Capitals")
            info: qsTr("Which letters are capitals: as the words are written, all, or none.")
            options: [
                { text: qsTr("As written"), value: "asWritten" },
                { text: qsTr("All"), value: "upper" },
                { text: qsTr("None"), value: "lower" }
            ]
        }
        ChoiceRow {
            node: root.node; name: "alignment"
            label: qsTr("Alignment")
            info: qsTr("How the line sits within the node's box.")
            options: [
                { text: qsTr("Left"), value: "left" },
                { text: qsTr("Centre"), value: "center" },
                { text: qsTr("Right"), value: "right" }
            ]
        }
        ChoiceRow {
            node: root.node; name: "tooLong"
            label: qsTr("Too long")
            info: qsTr("What becomes of a line that is wider than the node's box: it is made "
                       + "smaller until it fits, or goes on in another row.")
            options: [
                { text: qsTr("Shrink"), value: "shrink" },
                { text: qsTr("Wrap"), value: "wrap" }
            ]
        }
        ColorRow {
            node: root.node; name: "color"
            label: qsTr("Colour")
            info: qsTr("The colour of the letters.")
        }
    }

    // The rows of these two have the section's name in theirs, because they are also what a dashed
    // line in the graph is labelled with, where there is no section to go by.
    Section {
        title: qsTr("Glow")
        key: "lyrics.glow"

        SwitchRow {
            node: root.node; name: "glowEnabled"
            label: qsTr("Glow")
            info: qsTr("Light in a colour of its own around the letters.")
        }
        ColorRow {
            node: root.node; name: "glowColor"
            label: qsTr("Glow colour")
            info: qsTr("The colour of the light. One from the picture behind it suits best.")
            visible: root.node?.glowEnabled === true
        }
        NumberRow {
            node: root.node; name: "glowSize"
            label: qsTr("Glow size")
            info: qsTr("How far the light reaches, as a fraction of canvas height.")
            from: 0; to: 0.05; step: 0.001
            minimum: 0
            visible: root.node?.glowEnabled === true
        }
        NumberRow {
            node: root.node; name: "glowStrength"
            label: qsTr("Glow strength")
            info: qsTr("How solid the light is close to the letters.")
            from: 0; to: 6; step: 0.1
            minimum: 0
            visible: root.node?.glowEnabled === true
        }
    }

    Section {
        title: qsTr("Shadow")
        key: "lyrics.shadow"

        SwitchRow {
            node: root.node; name: "shadowEnabled"
            label: qsTr("Shadow")
            info: qsTr("A soft shadow behind the letters, which keeps them readable over a "
                       + "bright picture.")
        }
        ColorRow {
            node: root.node; name: "shadowColor"
            label: qsTr("Shadow colour")
            info: qsTr("The colour of the shadow. Its opacity is how dark it gets.")
            visible: root.node?.shadowEnabled === true
        }
        NumberRow {
            node: root.node; name: "shadowSize"
            label: qsTr("Shadow size")
            info: qsTr("How soft its edge is, as a fraction of canvas height.")
            from: 0; to: 0.05; step: 0.001
            minimum: 0
            visible: root.node?.shadowEnabled === true
        }
        NumberRow {
            node: root.node; name: "shadowX"
            label: qsTr("Shadow X")
            info: qsTr("How far to the right it falls, as a fraction of canvas height. Below 0 is "
                       + "to the left.")
            from: -0.05; to: 0.05; step: 0.001
            visible: root.node?.shadowEnabled === true
        }
        NumberRow {
            node: root.node; name: "shadowY"
            label: qsTr("Shadow Y")
            info: qsTr("How far down it falls, as a fraction of canvas height. Below 0 is up.")
            from: -0.05; to: 0.05; step: 0.001
            visible: root.node?.shadowEnabled === true
        }
    }

    LyricsMotionSection { node: root.node; way: "in" }
    LyricsMotionSection { node: root.node; way: "out" }

    LayerSection { node: root.node }
    PlacementSection { node: root.node }
    WiggleSection { node: root.node }

    FileDialog {
        id: lyricsDialog
        title: qsTr("Choose the lyrics")
        nameFilters: [qsTr("Lyrics (*.lrc *.txt)"), qsTr("All files (*)")]
        onAccepted: root.importFrom(selectedFile)
    }
}
