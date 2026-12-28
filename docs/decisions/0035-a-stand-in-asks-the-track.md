# ADR-0035 — Whether a range is empty is asked of the track, not of an envelope

**Status:** Accepted · **Source:** `src/core/SpectrumAnalyzer.*` (`standIn`, `momentAt`), `src/document/Node.h` (`SeparatorNode`), `src/engine/SpectrumEngine.cpp` · **Pinned by:** `theMelodyStandsInForMissingBass`, `aGapBetweenKicksIsNotMissingBass`, `theStandInIsAFunctionOfTheTrack`

## Context

A project is usually built around the bass: the bars, the pulse of the artwork, the sway. Many songs
have none for a third of their length, and the picture is dead there. In the song this was made for,
bars from 15 to 150 Hz stood still for 66 of its 178 seconds, while a voice and a piano played on.

It has to work without setting it up for each song, and it may not touch a drop.

## Decision

**A separator can have a second range that stands in for its own while that is empty.** It is on the
separator, so the bars and every link from it follow, and no project needs a second set of layers.

**Empty is one range against the other**, and not a loudness. A quiet song has a quiet bass, not a
missing one.

**It looks at the track on both sides of the moment.** The whole track is in memory. So a seek, an
export and playing up to a moment agree, a gap between two kicks is not an empty passage, and the
bars are back before the bass is.

**The other range gets a level of its own**: its loudest note nearby reaches the height that was set.

### What was turned down

**Auto-gain.** `bandNormalization` turns up what is there. In such a passage that is noise.

**A wider range.** It is another picture in the drop, which was right as it was.

**A slow envelope of the bass.** It is late twice: the bars stay dead after the bass has gone, and
the melody is still in them when it comes back. After a seek it knows nothing yet.

**On for every separator.** Projects that exist would look different when opened. It is 0 until set.

## Consequences

An analyzer keeps a measurement for every tenth of a second it has been near, and a share in the
samples they are from. `SpectrumWorker::setBuffer` drops the analyzers, or an export's would hold on
to the last track. After a jump, about sixty of them are made at once.

A bass that is there but quiet stays quiet. That is what Gain is for.

## Revisiting it

The limits (−10 and 0 dB, half a second) were set by one song and checked on five others. They are
constants at the top of `SpectrumAnalyzer.cpp`, and not settings, until a song shows that they
cannot be right for all.
