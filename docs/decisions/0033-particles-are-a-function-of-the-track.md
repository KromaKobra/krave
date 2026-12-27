# ADR-0033 — Particles are a function of the time in the track, worked out by the graphics card

**Status:** Accepted · **Source:** `src/document/Node.h` (`ParticlesNode`), `src/engine/SpectrumEngine.cpp`, `gui/canvas/ParticlesLayerView.qml`, `gui/canvas/shaders/particles.vert`, `gui/canvas/shaders/particles.frag` · **Pinned by:** `particlesGoByTheTimeAlone`, `anyOrderOfFramesGivesTheSameParticles`, `aLinkNeverMakesParticlesJump`, `particlesAreTheSameAtEverySize`, `particlesAddTheirOwnLight`, `onlyThePictureCanBeDriven`

## Context

Dust in the light, petals, snow, embers: something in the air is what makes a still picture feel like
a place. A creator wants hundreds of them, out of focus near the camera, that answer the music.

There was a particle layer once, built on `QtQuick.Particles`. It went when the layers became a graph
([ADR-0001](0001-graph-replaces-layer-stack.md)). A particle system is a simulation: it gives birth to
things and pushes them along. Here a frame is reached in three ways, played live, exported at the frame
rate the creator picked, and jumped to on the timeline, and a simulation gives each of them another
picture.

It also has to be cheap. A layer costs a preview at 60 frames a second and an export at 4K, on top of
everything else in the project.

## Decision

**Where each particle is, is worked out from its number, the pattern and the time in the track.**
Nothing is born, remembered or pushed along. A particle goes in a straight line, round and round
through the box, with a sway of its own. `SpectrumEngine` calls `ParticlesNode::driftTo(seconds)` once a
frame, beside `wiggleTo` and `showAt` ([ADR-0030](0030-a-wiggle-is-a-function-of-the-track.md),
[ADR-0032](0032-a-line-of-lyrics-is-a-function-of-the-track.md)), in the preview and in an export alike.

**The graphics card does it.** All of them are one item with one mesh, and the vertex shader puts each
corner in its place. The processor hands over about thirty numbers a frame, however many particles there
are. What is left to pay for is the pixels they cover.
→ [shaders § Particles](../4-code/shaders.md#particles)

**Two things that usually take a texture take none.** What is out of focus is *drawn* soft, not blurred
afterwards. And the shader does what `blend_add.frag` and `blend_screen.frag` do to alpha by itself, so
`LayerFrame` is told not to (`blendsItself`). Inside a Blur node it is not: a blur needs an ordinary
picture.

**What a place is multiplied up from cannot be linked to the music.** A particle has gone
`speed × seconds`. Two minutes in, one percent more speed is a jump of more than a second's motion.
`ParticlesNode::canBeDriven` leaves out the speed, the direction, the spread, the depth and the two other
speeds. The rest is applied to the place that comes out, and can be linked: size, brightness, sway, and
`push`, which is there for exactly this. It moves everything out from the middle, the near ones
furthest, as if the camera stepped forward.

**The size of the box as it was set is what they go round in**, and not the live one, for the same
reason: a box that pulses would change how many times each has been round it.

### What was turned down

**`QtQuick.Particles`.** It goes by the clock and remembers. The export's fixed step
([ADR-0011](0011-fixed-step-animation-driver.md)) would keep it in time, but a seek and a pause would not
work, and two exports would not be alike.

**One shader over the whole canvas**, asking every pixel which particles are near. It needs no mesh, but
every pixel pays for every layer of depth, also where there is nothing.

**An `Item` for each.** The movement would be bindings: hundreds of them, sixty times a second.

**Adding the speed up frame by frame**, so that it could be linked. Then the same second looks
different depending on where playback started.

## Consequences

The preview, a seek and an export at any frame rate show the same particles in the same places.
Paused, they hang still.

The two Particles nodes in `examples/kaylec-vis5.krv`, 136 particles between them, add 0.06 ms to a
frame at 1080p and 0.22 ms at 4K, 4 to 5% of what the project takes without them (a Radeon RX 7700 XT;
with and without on alternate frames, since the card changes its clock all the time). Exporting 18
seconds of it at 1080p60 takes 17.2 s and not 16.7 s. With 2000 of them it is 0.09 ms, so their number hardly
matters. An ordinary Blur node in the same project takes about 0.2 ms.

The random numbers are part of the look of finished projects. Changing the hash, or which of its numbers
is used for what, moves everything in them. So a different kind of motion has to be a new setting and not
a better formula.

Particles do not know of each other or of the picture: they do not collide, collect on a shoulder or go
round a face.

A mesh has room for 65535 corners, so there are never more than 10000.

## Revisiting it

A burst on a beat, where new ones fly out and die, needs to know when the beat was. That is something
remembered, unless it is worked out ahead for the whole track, as the peaks of the waveform are.
