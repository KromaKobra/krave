# Particles — design

**Status:** asked for as one job, from finding the approach to building it, so the calls below were made without an approval round · **Date:** 2026-12-26

A node that fills the air of a video: dust, snow, embers, fireflies, petals, lights out of focus. It
has to look good with little work, cost next to nothing, and be the same in the preview, after a seek
and in the export.

## Goals

- One click gives something usable; the settings under it make it one's own.
- Depth: near ones larger, faster and out of focus. That is what makes it air and not dots.
- It answers the music through links, like everything else.
- Hundreds of particles cost less than one Blur node.

**Not goals:** particles that collide, are emitted from a point, or carry a picture from a file.

## Approaches

| Approach | Trade-off |
|---|---|
| **One quad a particle, placed by a vertex shader** | **Picked.** Only the pixels a particle covers are drawn, and a frame costs a few numbers sent to the graphics card. Where a particle is comes from its number and the time, with nothing remembered. |
| `QtQuick.Particles` | A simulation by the clock on the wall. A seek or an export would be another picture (ADR-0030), and it is one more module to ship. |
| One fragment shader over the whole canvas | Also stateless, but every pixel asks about every cell near it, in every layer. A large soft disc reaches over many cells, so exactly what looks best costs most. |
| An `Item` for each particle | Hundreds of items with bindings, run in JavaScript every frame. |

The quads come from Qt's own `GridMesh`, so it takes no C++ in the picture: three rows of a mesh one
column wide are a diamond, and what joins one to the next has no area.

## Two things that keep it cheap

- **Out of focus is worked out, not blurred.** The edge of a disc is as soft as it is far from the
  focus, in the same shader. No Blur node, no texture.
- **It adds its light itself.** Add and Screen need a texture the size of the canvas for any other
  layer. A particle can write what the blend shaders would have written.

## Settings

| Group | Settings |
|---|---|
| Particles | styles · Shape (glow, disc, star, petal) · Number · Size · Size variation · Stretch · Pattern |
| Light | Colour A and B · Brightness · Twinkle · Twinkle speed |
| Movement | Movement (drift, or fly towards you) · Speed · Direction · Spread · Sway · Sway speed · Push |
| Depth | Depth · Out of focus · Focus · Edge fade |

**Push** is the one for a beat: it moves the near ones out from the middle, as a step forward would.

**What cannot be linked:** the speeds, the direction, the spread and the depth. A place is a speed
times all the time before, so two minutes in, a small change of one is a jump to somewhere else.
Push, size, brightness, sway and the rest say how a moment looks, and can.

Styles leave the colours alone. Those belong to the picture behind.

## Done when

- The same moment gives the same picture, whatever was shown before it.
- No setting that can be linked makes anything jump, however late in the track.
- Preview and 4K export show the same particles in the same places, equally bright.
- `examples/kaylec-vis5.krv` has them, and its export still runs at nearly the speed it did.
