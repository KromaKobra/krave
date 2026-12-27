import QtQuick
import Quilt.Controls

import "../controls"

// The remix: how fast the track plays, how high, and how its bass and treble are set.
//
// On the Audio node because everything after it, the bars as much as the speakers and the
// exported video, gets the sound these settings make.
NodeInspector {
    id: root

    function clock(seconds) {
        const total = Math.round(seconds)
        return Math.floor(total / 60) + ":" + String(total % 60).padStart(2, "0")
    }

    Section {
        title: qsTr("Remix")
        key: "audio.remix"

        RemixStyles { node: root.node }

        NumberRow {
            node: root.node; name: "speed"
            label: qsTr("Speed")
            info: qsTr("How fast the track plays. The video gets shorter or longer with it.")
            // So that 1 is in the middle: half as fast is as far from it as twice.
            from: 0.5; to: 2; step: 0.01; logarithmic: true; unit: "×"
            minimum: 0.25; maximum: 4
        }
        CheckRow {
            node: root.node; name: "keepPitch"
            label: qsTr("Keep the pitch")
            info: qsTr("Change the speed without making the music sound higher or lower.")
            details: qsTr("Off, a faster track is also a higher one, the way a record played "
                          + "too fast is. That is the sound of nightcore, and of slowed "
                          + "versions the other way round.\n\n"
                          + "On, the pitch stays where it was and only the tempo changes. "
                          + "The sound has to be taken apart and put together again for "
                          + "that, which softens drums a little, and more so the further "
                          + "the speed is from 1.")
        }
        NumberRow {
            node: root.node; name: "pitch"
            label: qsTr("Pitch")
            info: qsTr("Makes the music higher or lower without changing its length. "
                       + "12 semitones are an octave.")
            details: qsTr("This comes on top of what the speed does. With Keep the pitch off "
                          + "and a speed of 1.25, the music is already 3.9 semitones higher, "
                          + "and 2 here makes that 5.9.")
            from: -12; to: 12; step: 0.5; unit: "st"
            minimum: -24; maximum: 24
        }
        InspectorNote {
            readonly property real higher: root.node ? Math.round(root.node.semitones * 10) / 10 : 0
            readonly property real speed: root.node ? root.node.speed : 1

            readonly property string pitchText:
                higher === 0 ? qsTr("Sounds as high as the original.")
                : higher > 0 ? qsTr("Sounds %1 semitones higher.").arg(higher)
                             : qsTr("Sounds %1 semitones lower.").arg(-higher)
            // The lengths there are, rather than ones worked out from the speed.
            readonly property string lengthText:
                audioEngine.hasTrack && audioEngine.duration !== audioEngine.originalDuration
                ? qsTr("Plays in %1 instead of %2.").arg(root.clock(audioEngine.duration))
                                                    .arg(root.clock(audioEngine.originalDuration))
                : ""

            visible: higher !== 0 || speed !== 1
            text: lengthText === "" ? pitchText : pitchText + " " + lengthText
        }
    }

    Section {
        title: qsTr("Equalizer")
        key: "audio.equalizer"

        NumberRow {
            node: root.node; name: "eqBass"
            label: qsTr("Bass")
            info: qsTr("Everything below about 110 Hz: kick drums and bass lines.")
            details: qsTr("Peaks that would come out too loud are turned down on their own, so "
                          + "a strong boost does not crackle. What it does do is push the rest "
                          + "of the music back whenever the bass hits.")
            from: -12; to: 12; step: 0.5; unit: "dB"
            minimum: -24; maximum: 24
        }
        NumberRow {
            node: root.node; name: "eqLowMids"
            label: qsTr("Low mids")
            info: qsTr("Around 300 Hz: warmth. Lower it when a boosted bass sounds muddy.")
            from: -12; to: 12; step: 0.5; unit: "dB"
            minimum: -24; maximum: 24
        }
        NumberRow {
            node: root.node; name: "eqMids"
            label: qsTr("Mids")
            info: qsTr("Around 1000 Hz: the body of voices, guitars and synths.")
            from: -12; to: 12; step: 0.5; unit: "dB"
            minimum: -24; maximum: 24
        }
        NumberRow {
            node: root.node; name: "eqHighMids"
            label: qsTr("High mids")
            info: qsTr("Around 3500 Hz: how clear and how close voices sound.")
            from: -12; to: 12; step: 0.5; unit: "dB"
            minimum: -24; maximum: 24
        }
        NumberRow {
            node: root.node; name: "eqTreble"
            label: qsTr("Treble")
            info: qsTr("Everything above about 8000 Hz: cymbals and air.")
            from: -12; to: 12; step: 0.5; unit: "dB"
            minimum: -24; maximum: 24
        }
    }
}
