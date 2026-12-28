import QtQuick
import Quilt.Controls

// Analysis settings for a separator node.
//
// The largest inspector by a wide margin: every knob that turns a stream of samples
// into the numbers the bars draw is here, because that is the whole purpose of the
// node. See Node.h for what each one does to the DSP -- and for why a separator reads
// the PCM at the root of its audio chain rather than its immediate input's bands.
NodeInspector {
    id: root

    Section {
        title: qsTr("Resolution")
        key: "separator.resolution"

        NumberRow {
            node: root.node; name: "bandCount"
            label: qsTr("Band count")
            info: qsTr("How many bands the spectrum is split into. Every spectrum node "
                       + "wired to this one draws this many bars.")
            from: 4; to: 256; integer: true; step: 1
        }
        NumberRow {
            node: root.node; name: "windowMs"
            label: qsTr("Window")
            info: qsTr("How much audio each measurement looks at. Longer separates "
                       + "close frequencies but responds more slowly.")
            details: qsTr("Frequency resolution and time resolution trade against "
                          + "each other, and this is the dial between them. A long "
                          + "window can tell two neighbouring partials apart but "
                          + "smears a fast transient across several frames; a short "
                          + "one catches the transient and blurs the pitches "
                          + "together.\n\n"
                          + "Percussive material wants a short window, sustained "
                          + "harmonic material a long one.")
            from: 10; to: 400; step: 5; unit: "ms"
        }
        NumberRow {
            node: root.node; name: "averageCount"
            label: qsTr("Windows averaged")
            info: qsTr("How many overlapping measurements are averaged per frame. "
                       + "Higher is steadier.")
            details: qsTr("A single FFT is a high-variance estimate: the floor "
                          + "between partials comes out looking like grass, and it "
                          + "moves every frame even on a steady tone.\n\n"
                          + "Averaging several overlapping windows cuts that noise "
                          + "and leaves the real peaks standing. It costs a little "
                          + "responsiveness — the average necessarily includes "
                          + "slightly older audio — but far less than lengthening "
                          + "the window would.")
            from: 1; to: 16; integer: true; step: 1
        }
    }

    Section {
        title: qsTr("Frequency")
        key: "separator.frequency"

        NumberRow {
            node: root.node; name: "minHz"
            label: qsTr("Low cut")
            info: qsTr("The lowest frequency given a band. Everything below it is "
                       + "left out of the display.")
            from: 10; to: 500; step: 5; unit: "Hz"
        }
        NumberRow {
            node: root.node; name: "maxHz"
            label: qsTr("High cut")
            info: qsTr("The highest frequency given a band. Most music has little "
                       + "left above 16 kHz.")
            from: 200; to: 22000; step: 100; unit: "Hz"
        }
        NumberRow {
            node: root.node; name: "hzLinearFactor"
            label: qsTr("Linear ←→ log spacing")
            info: qsTr("How the frequency range is divided between the bands: 0 is "
                       + "logarithmic, 1 is linear.")
            details: qsTr("Logarithmic spacing gives each octave the same number of "
                          + "bands, which is how hearing works and what makes the "
                          + "whole range read evenly. It is the right default.\n\n"
                          + "Linear spacing gives each equal slice of hertz the "
                          + "same number of bands, so almost everything piles into "
                          + "the treble. Its use is over a narrow low range: set a "
                          + "low cut and a high cut a few hundred hertz apart and "
                          + "turn this up, and a bass line's harmonics resolve into "
                          + "separate spikes instead of one lump.")
            from: 0; to: 1
        }
    }

    Section {
        title: qsTr("Response")
        key: "separator.response"

        ChoiceRow {
            node: root.node; name: "amplitudeMode"
            label: qsTr("Amplitude")
            info: qsTr("Whether loudness is read as a decibel window or as raw "
                       + "magnitude times a gain.")
            details: qsTr("Decibel maps a floor-to-ceiling window onto the full "
                          + "height of a bar. Because hearing is logarithmic, this "
                          + "lifts everything: quiet detail becomes visible and the "
                          + "spectrum reads as one continuous mound.\n\n"
                          + "Linear draws the magnitude itself, scaled by Gain. It "
                          + "leaves a flat floor with sharp peaks standing on it, "
                          + "which is the classic spectrum-analyser look, at the "
                          + "cost of showing almost nothing between the peaks.")
            options: [
                { text: qsTr("Decibel"), value: "db" },
                { text: qsTr("Linear"), value: "linear" }
            ]
        }
        NumberRow {
            visible: root.node?.amplitudeMode === "linear"
            node: root.node; name: "linearGain"
            label: qsTr("Gain")
            info: qsTr("Linear mode only: multiplies the raw magnitude before it "
                       + "is drawn.")
            from: 0.5; to: 60; step: 0.5
        }
        NumberRow {
            node: root.node; name: "lowFreqMagnitude"
            label: qsTr("Low-frequency level")
            info: qsTr("Gain at the bottom of the range, ramping to full at the "
                       + "top. Lower it to stop bass dominating.")
            details: qsTr("Bass carries most of the energy in almost any mix, so "
                          + "an honest readout piles the whole picture up at the "
                          + "low end and leaves the rest of the width nearly "
                          + "idle.\n\n"
                          + "Pulling the bottom down spreads the display across all "
                          + "of its bars. The reduction applies at the low cut and "
                          + "ramps smoothly back to no change at the high cut, so "
                          + "it tilts the picture rather than carving a step into "
                          + "it.")
            from: 0; to: 1
        }
        ChoiceRow {
            node: root.node; name: "bandMeasure"
            label: qsTr("Band measure")
            info: qsTr("Whether a band reports the average of the frequencies it "
                       + "covers or the loudest one in it.")
            details: qsTr("Average is the steadier reading: a band's value moves "
                          + "only when its whole slice of the spectrum moves.\n\n"
                          + "Peak follows the single loudest frequency in the band "
                          + "instead. It tracks individual partials, so it is more "
                          + "responsive and considerably more revealing about what "
                          + "is actually in the mix — and it is also the main cause "
                          + "of frame-to-frame jitter, since a partial drifting "
                          + "across a band boundary makes both bands jump. If Peak "
                          + "looks too twitchy, raise Windows averaged or Neighbour "
                          + "smoothing rather than going back to Average.")
            options: [
                { text: qsTr("Average"), value: "rms" },
                { text: qsTr("Peak"), value: "peak" }
            ]
        }
        NumberRow {
            node: root.node; name: "tiltDbPerOctave"
            label: qsTr("Treble lift")
            info: qsTr("Lifts the high end to compensate for music's natural "
                       + "roll-off, so the outer bars stay active.")
            details: qsTr("Recorded music loses energy steadily as frequency "
                          + "rises, which leaves the treble bars sitting on the "
                          + "floor no matter how bright the track sounds.\n\n"
                          + "This applies a tilt of so many decibels per octave "
                          + "across the range, countering that slope. It is a "
                          + "fixed correction, unlike Per-band auto-gain, so the "
                          + "relative levels within the treble are preserved.")
            from: 0; to: 9; step: 0.25; unit: "dB"
        }
        NumberRow {
            node: root.node; name: "bandNormalization"
            label: qsTr("Per-band auto-gain")
            info: qsTr("References each band to its own recent average, so quiet "
                       + "bands stay as animated as loud ones.")
            details: qsTr("Each band tracks its own slow-moving average level and "
                          + "is drawn relative to that, rather than against one "
                          + "scale shared by the whole spectrum. A band that is "
                          + "quiet all the time still uses its full height when "
                          + "something happens in it.\n\n"
                          + "The effect is that everything moves, everywhere, all "
                          + "the time — which is either exactly what a visualizer "
                          + "wants or a complete misrepresentation of the mix, "
                          + "depending on the piece. Blend it in with the slider "
                          + "rather than treating it as a switch, and use Auto-gain "
                          + "adapt to set how quickly each band forgets.")
            from: 0; to: 1
        }
        NumberRow {
            visible: root.node?.bandNormalization > 0
            node: root.node; name: "normalizationTau"
            label: qsTr("Auto-gain adapt")
            info: qsTr("How long the auto-gain takes to follow a change in level. "
                       + "Longer is steadier and less prone to pumping.")
            from: 0.2; to: 10; step: 0.1; unit: "s"
        }
        NumberRow {
            node: root.node; name: "floorDb"
            label: qsTr("Floor")
            info: qsTr("The level treated as silence. Anything at or below it sits "
                       + "at the bottom of the bar.")
            from: -100; to: -20; step: 1; unit: "dB"
        }
        NumberRow {
            node: root.node; name: "ceilingDb"
            label: qsTr("Ceiling")
            info: qsTr("The level treated as full scale. Anything at or above it "
                       + "reaches full height.")
            from: -40; to: 6; step: 1; unit: "dB"
        }
        NumberRow {
            node: root.node; name: "gateDb"
            label: qsTr("Gate")
            info: qsTr("How far above the floor a band must climb before it is "
                       + "drawn at all. Larger empties the gaps between hits.")
            details: qsTr("Every recording has a bed of low-level noise and room "
                          + "tone under it. With a generous floor that bed is "
                          + "visible, and the display never quite rests.\n\n"
                          + "The gate fades a band out as it approaches the floor "
                          + "instead of cutting at a threshold, so the transition "
                          + "is smooth. Widening it makes hits land in silence and "
                          + "read as more percussive; too wide and quiet passages "
                          + "vanish entirely.")
            from: 0; to: 24; step: 1; unit: "dB"
        }
        ChoiceRow {
            node: root.node; name: "scalingCurve"
            label: qsTr("Scaling curve")
            info: qsTr("The curve applied between the floor and the ceiling, which "
                       + "decides how much height the middle levels get.")
            details: qsTr("Linear divides the height evenly across the "
                          + "floor-to-ceiling window: honest, and usually the least "
                          + "interesting to watch, because most of the music lives "
                          + "in the bottom third of it.\n\n"
                          + "Power bends that with an exponent you set through "
                          + "Gamma, which is the flexible choice — below 1 lifts "
                          + "quiet detail, above 1 flattens it and leaves only the "
                          + "peaks moving.\n\n"
                          + "Log compresses the top of the range hard and expands "
                          + "the bottom, so quiet passages stay lively at the cost "
                          + "of the loud ones all looking alike.")
            options: [
                { text: qsTr("Power"), value: "power" },
                { text: qsTr("Linear"), value: "linear" },
                { text: qsTr("Log"), value: "log" }
            ]
        }
        NumberRow {
            visible: root.node?.scalingCurve === "power"
            node: root.node; name: "gamma"
            label: qsTr("Gamma")
            info: qsTr("The power curve's exponent: below 1 lifts quiet levels, "
                       + "above 1 pushes them down.")
            from: 0.2; to: 4
        }
    }

    Section {
        title: qsTr("Motion")
        key: "separator.motion"

        ComboRow {
            node: root.node; name: "smoothingMode"
            label: qsTr("Smoothing")
            info: qsTr("Whether bars rise and fall at the same rate, or rise fast "
                       + "and fall slowly.")
            details: qsTr("Symmetric uses one time constant in both directions. "
                          + "Bars ease into their new level and ease back out of "
                          + "it, and because each one is chasing a different "
                          + "signal they never fall in step with each other.\n\n"
                          + "Attack / decay splits the two. A fast attack with a "
                          + "slow decay is the classic meter behaviour: hits land "
                          + "instantly and then drain away. It reads as punchier, "
                          + "with the caveat that every bar falls at an identical "
                          + "mechanical rate, which can look like machinery rather "
                          + "than music.\n\n"
                          + "Weighted uses the same attack and decay but gives the "
                          + "bars mass: they gather speed, coast over the top and "
                          + "sink, instead of changing direction on the spot. It is "
                          + "the smoothest of the three, and the heaviest looking.")
            options: [
                { text: qsTr("Symmetric (natural)"), value: "symmetric" },
                { text: qsTr("Attack / decay (punchy)"), value: "attackDecay" },
                { text: qsTr("Weighted (heavy)"), value: "weighted" }
            ]
        }
        NumberRow {
            visible: root.node?.smoothingMode === "symmetric"
            node: root.node; name: "smoothMs"
            label: qsTr("Smoothing")
            info: qsTr("How long a bar takes to follow a change, in both "
                       + "directions. 0 tracks the analysis exactly, jitter and all.")
            from: 0; to: 400; step: 5; unit: "ms"
        }
        NumberRow {
            visible: root.node?.smoothingMode !== "symmetric"
            node: root.node; name: "attackMs"
            label: qsTr("Attack")
            info: qsTr("How quickly a bar climbs to a new peak. Short is punchy.")
            from: 0; to: 300; step: 1; unit: "ms"
        }
        NumberRow {
            visible: root.node?.smoothingMode !== "symmetric"
            node: root.node; name: "decayMs"
            label: qsTr("Decay")
            info: qsTr("How slowly a bar drains back from a peak once the sound "
                       + "has gone.")
            from: 10; to: 1500; step: 5; unit: "ms"
        }
        NumberRow {
            node: root.node; name: "spatialSmoothing"
            label: qsTr("Neighbour smoothing")
            info: qsTr("Blends each band toward the ones beside it, turning a comb "
                       + "of spikes into a single contour.")
            details: qsTr("This smooths across the frequency axis rather than "
                          + "across time, so it costs no responsiveness at all — a "
                          + "hit still lands on the frame it arrives.\n\n"
                          + "What it removes is the unrelatedness of adjacent "
                          + "bands. A high band count with Peak measurement gives a "
                          + "ragged comb where each bar is doing its own thing; "
                          + "blending neighbours together turns that into a shape "
                          + "that moves as one. Push it far and the spectrum "
                          + "becomes a smooth hill with no detail left in it.")
            from: 0; to: 1
        }
        NumberRow {
            node: root.node; name: "peakFocus"
            label: qsTr("Peak focus")
            info: qsTr("Pulls down the bars beside a taller one, so single notes stand "
                       + "as towers with room around them. 0 is off.")
            details: qsTr("A heavy bass hit lifts every bar in its range at once, and "
                          + "they swell into one block. This keeps the tallest bar of "
                          + "each group as tall as it was and lowers the ones next to "
                          + "it.\n\n"
                          + "It is the opposite of Neighbour smoothing. Gamma also "
                          + "opens gaps, but by lowering whatever is quiet; this "
                          + "leaves a quiet note standing if nothing near it is "
                          + "louder.")
            from: 0; to: 1
        }
        SwitchRow {
            node: root.node; name: "shapePillars"
            label: qsTr("Set pillar width")
            info: qsTr("Draws each note as wide as set below, instead of as wide as the "
                       + "sound makes it.")
            details: qsTr("A bass note lifts the bars beside it too, and the narrower the "
                          + "range between Low cut and High cut, the more of them. This "
                          + "keeps the top of each pillar where it is and gives it sides of "
                          + "a width of your own.\n\n"
                          + "Settings linked to this node follow the average of its bars, "
                          + "so narrow pillars move them a little less.")
        }
        NumberRow {
            visible: root.node?.shapePillars ?? false
            node: root.node; name: "pillarWidth"
            label: qsTr("Pillar width")
            info: qsTr("How wide each pillar is, as a share of all the bars. 0 is a single "
                       + "bar.")
            from: 0; to: 0.6
        }
        NumberRow {
            node: root.node; name: "floorLevel"
            label: qsTr("Resting level")
            info: qsTr("The level bands hold when there is no sound at all, so the "
                       + "display never goes completely flat.")
            from: 0; to: 0.3; step: 0.001
        }
    }

    Section {
        title: qsTr("While the range is empty")
        key: "separator.standIn"

        NumberRow {
            node: root.node; name: "standInHeight"
            label: qsTr("Stand-in height")
            info: qsTr("When this range has nothing in it, such as a verse without bass, "
                       + "the bars follow the melody instead, up to this height. 0 is off.")
            details: qsTr("Bars that listen to the bass are dead wherever a song has none. "
                          + "With this they go over to whatever is playing there, a voice "
                          + "or a piano, and come back just before the bass does. Where "
                          + "there is a bass, nothing changes.\n\n"
                          + "The loudest note nearby reaches the height set here, however "
                          + "quiet the passage is. Around 0.4 is calmer than the drop and "
                          + "leaves it room to hit; 1 is as tall as the bars go.\n\n"
                          + "Settings linked to this node follow along.")
            from: 0; to: 1
        }
        NumberRow {
            visible: root.node?.standInHeight > 0
            node: root.node; name: "standInMinHz"
            label: qsTr("Stand-in from")
            info: qsTr("The lowest frequency the bars follow while their own range is empty.")
            from: 50; to: 1000; step: 10; unit: "Hz"
        }
        NumberRow {
            visible: root.node?.standInHeight > 0
            node: root.node; name: "standInMaxHz"
            label: qsTr("Stand-in to")
            info: qsTr("The highest frequency the bars follow while their own range is empty.")
            from: 500; to: 12000; step: 100; unit: "Hz"
        }
        NumberRow {
            visible: root.node?.standInHeight > 0
            node: root.node; name: "standInWidth"
            label: qsTr("Stand-in pillar width")
            info: qsTr("How wide each pillar is while the bars follow the melody, as a "
                       + "share of all of them. 0 is a single bar.")
            from: 0; to: 0.6
        }
    }
}
