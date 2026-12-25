# ADR-0026 — A drive moves a live value, not the setting

**Status:** Accepted · **Source:** `src/document/Node.h`, `src/document/Drive.h`, `src/document/DriveRunner.h`, `gui/canvas/` · **Pinned by:** `everyDrivableSettingIsReadLive`, `everyDrivableSettingMovesThePicture`, `aLiveValueIsNotAnEdit`, `driveSmoothingIsFrameRateIndependent`

## Context

A creator wants artwork that pulses with the bass, or a caption that jumps on the snare. Which
setting moves is theirs to choose, so it has to work for every decimal setting there is and for
the ones nobody has added yet.

A setting is a `Q_PROPERTY` on a node, and writing one is an edit: it marks the project
changed, it is what gets saved, and it moves the slider in the inspector. A value that follows
music changes 60 times a second and is none of those things.

## Decision

**The setting stays where the creator put it, and what moves is a second value beside it.**

- A `Drive` names a source, a target and one setting, and holds the numbers the creator chose.
- `Node::live` is a map with one key per drivable setting. A key that nothing drives follows
  its setting; one that is driven is written by a `DriveRunner`, each frame.
- **The canvas reads `live.x` and never `x`**, for any decimal setting. The inspector reads and
  writes `x`.
- The smoothing belongs to the run, not to the drive: the preview has one `DriveRunner` and an
  export another, so what the preview is in the middle of cannot reach frame 0 of a video.
- A drive is not an edge. It takes no port and it is not topology.
  → [ADR-0006](0006-topology-vs-graph-changed.md)

### What was turned down

**Writing the property itself.** Playing a track would mark the project changed, a save would
catch a value mid-beat, and the slider being dragged would be pulled away from the hand.

**An audio port on each node, with an amount.** It is the smallest change, and it decides for the
creator which setting moves. One port also means one source for everything on the node.

**A formula that names its source.** Renaming a node would break it, two nodes can share a
name, and an ordinary pulse would need arithmetic. A formula can still come later, as another
way to fill in the one link a setting has.

## Consequences

Any decimal property added to a node can be linked, and saving and running that link takes no
more code. Its name has to be written down once more, in `NodeTypes.settings`, for the dashed
line's label; `everyDrivableSettingOffersALink` fails until it is. The real price is one rule
for whoever writes the view: read it from `live`. Reading the setting instead looks right until somebody links it, and then nothing
moves. Two tests look for that. `everyDrivableSettingIsReadLive` searches the QML for a setting
read past `live`, and runs anywhere. `everyDrivableSettingMovesThePicture` draws each one, moves
its live value, and asks whether the picture changed; it needs a display.

A key of `live` changes every frame, so whatever reads it runs every frame. Something slow must
not: an Image decodes its file for the largest size its link can reach (`ImageNode::decodeW`),
and not again on each beat.

An audio source has no drivable settings. Its decimals set up the analysis, and changing its
window every frame would keep clearing the smoothing. It also makes a loop impossible, so there
is no guard for one.

## Revisiting it

Something that must stay a creator's setting but is not a decimal, a colour say, needs its own
way of going from quiet to loud. The live map takes any type; `Drive::loudest` is what does not.

Formulas would replace how the amount is worked out, and nothing after it. If one ever has to
read another setting's live value, the drives have an order, and loops become possible.
