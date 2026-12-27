# ADR-0030 — A wiggle is a function of the time in the track

**Status:** Accepted · **Source:** `src/document/Wiggle.h`, `src/document/Node.h` (`PlacedNode`), `src/engine/SpectrumEngine.cpp`, `gui/canvas/LayerFrame.qml`, `src/document/TextEffects.h` · **Pinned by:** `aWiggleDependsOnTheTimeAlone`, `aWiggleGoesByTheTrackNotTheClock`, `onlyThePictureCanBeDriven`, `aTearDependsOnTheTimeAlone`, `anExportShowsTheSameEffects`

## Context

A still picture looks dead behind moving bars. Links make it answer the music, but between hits
nothing happens, and a creator wants it to drift the way a camera held by hand does: random
motion, on any layer.

Random motion is usually a small simulation, pushed along each frame, or a QML animation. Here
a frame is reached in three ways: played live at about 60 Hz, exported at the frame rate the
creator picked, and jumped to on the timeline. A simulation gives each of them another picture.

## Decision

**Where a wiggle is, is worked out from the time in the track and nothing else.**
`wiggleAt(seconds, speed, seed)` is a smooth curve through random values, one for each
`1 / speed` seconds, made from the seed with a hash of our own.

- `PlacedNode` holds the settings. It is the base of everything drawn and of the Transform.
- `SpectrumEngine` gives every one of them the time of the frame it has just applied, in the
  preview and in an export alike.
- What it publishes is the motion alone, -1 to 1. **The canvas multiplies it by the amounts,
  read from `live`**, so an amount can be linked to the music like any other setting.
  → [ADR-0026](0026-a-drive-moves-a-live-value.md)
- **The speed cannot be linked.** How far along the curve a moment lies is `seconds × speed`, so
  two minutes in, one percent more speed is a jump of a second's motion. It is the one exception
  to "every decimal setting of the picture can be linked".

### Two places it is applied

A layer's own wiggle moves its box, *inside* its blurs: a blur's circle stays put on the canvas
while the picture moves behind it. A Transform's is part of its matrix, outside them, and takes
the circle along with the group.

### A text's glitch and light sweep

They follow the same rule (`tearAt`, `sweepAt`), told the time in the same place.

- **When a streak sets out and how long it takes cannot be linked**, for the reason the speed cannot.
- **A glitch goes by chance, in moments of half a second.** What a creator wants is "one hit in four",
  or "the first of each bar". The first means counting hits, and a jump along the timeline has seen
  none of them. The second needs the bars of the song, which Krave does not know. So each moment has a
  number between 0 and 1, made from its place in the track, and a text glitches while that is below its
  *How often*. The hit itself comes from a link to the amount.
- **There is no seed.** Texts that glitch at one moment are torn alike, as if one thing had hit them.

### What was turned down

**A QML animation.** The export's fixed-step driver would keep it in time
([ADR-0011](0011-fixed-step-animation-driver.md)), but it would start from wherever it happened
to be, run on through a pause, and not go back on a seek.

**A wiggle as a source to link from**, beside the audio. It would reach every setting at once.
But a setting has one link, so nothing could wiggle *and* answer the music, and wiggling harder
on a hit is the best use of it.

**Adding the speed up frame by frame**, which would let it be linked. Then the same second
looks different depending on where playback started.

## Consequences

The preview, a seek and an export at any frame rate show the same motion at the same moment.
Paused, it stands still.

The curve is part of the look of finished projects. Changing the hash or the spline changes
their pictures, so a different kind of motion has to be a new setting and not a better formula.

The motion never repeats and never quite reaches its amount, but it can come close. A picture
that fills the canvas has to be larger than it by the amounts, or its edges show.

## Revisiting it

Linking the speed needs the phase at any time without playing up to it: adding up the link over
the whole track in advance, say, as the waveform is.
