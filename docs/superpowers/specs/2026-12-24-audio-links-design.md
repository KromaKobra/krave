# Audio links — design

**Status:** approved · **Date:** 2026-12-24

Let a creator link any number setting in the picture to the volume of an audio source, so
that it moves with the music. The link shows as a dashed line in the graph.

"My call" marks a decision nobody asked for. Those are the ones to check while reading.

## Why

The goal is the look of Nightcore channels such as Syrex and Kaylec, where the artwork pulses
with the bass. The first request was a background image whose scale follows a frequency range,
with control over smoothing. It then widened: Krave is a sandbox, so *which* setting moves is
the creator's choice. It might be scale, rotation, Y position or something nobody has thought of.

## Goals

- Any number setting on a node that draws, moves or blurs can follow any audio source.
- The creator sets every part of the behaviour. Krave guesses nothing.
- Every link is visible in the graph.
- The exported video moves exactly as the preview did.

## Not in this version

- Formulas. They come second; see [Phase 2](#phase-2-formulas).
- Beat detection. Volume was agreed to be enough.
- Linking colours, switches or drop-down choices.
- Making a link by dragging in the graph. Links are made in the inspector.

## What would make it a failure

- Having to write a formula to get an ordinary pulse.
- A setting that moves with no visible reason why.
- Playing a track marks the project as changed, or saves a value caught mid-beat.

## Approaches

| Approach | Trade-off |
|---|---|
| Audio input on the Transform node, plus an amount slider | Smallest change, but hard-codes scale. One input also means every setting on that node follows the same source. |
| A formula in the field that names its source | Most powerful. But renaming a node breaks it, two nodes can share a name, and an ordinary pulse needs maths. |
| **A link on each setting, with formulas added on top later** | **Picked.** Works for any setting, survives renaming, and can be dragged live. More work than the first. |

Links were first sketched as "amount × volume". That was dropped because it assumes quiet
means zero, which music rarely reaches, so the picture would sit permanently enlarged. A link
sets both ends instead.

## How it works for the creator

Each linkable row in the inspector has a link button. Clicking it lists the Audio node and
every Separator, showing each one's frequency range because names can repeat. Picking one
draws the dashed line and opens the link under the row:

```
Scale              1.00          ← value when quiet
  ⌁ Bass                    ×
  At loudest       1.12          ← value when loud
  Volume range     ▁▁[▃▅▆▇]▁▁    ← live meter, two handles
  Rise / Fall      0 ms / 200 ms
```

| Setting | Meaning | On a new link |
|---|---|---|
| The row's own value | Where it sits when quiet. Edited as it is today | unchanged |
| At loudest | Where it goes when loud. May be lower, to shrink on hits | the row's current value, so nothing moves yet |
| Volume range | The volumes that count as quiet and as loud | 0 to 1 |
| Rise / Fall | Extra smoothing for this link, on top of the Separator's | 0 ms / 0 ms |

With the values above and a volume range of 0.30 to 0.80: a volume of 0.30 or less gives 1.00,
0.55 gives 1.06, and 0.80 or more gives 1.12.

A setting has at most one link. A source can feed many settings, and one node's settings can
follow different sources. The × removes the link; deleting either node removes it too.

**In the graph**, one dashed line joins each pair of linked nodes, however many settings they
share. It runs between the sides of the cards, not the ports, and carries a small label such
as "scale, rotation". Clicking the label selects the node being moved. The line uses the audio
colour (my call).

**Transform gains a single Scale**, which multiplies Scale X and Scale Y. Without it every even
pulse would need two matching links.

## What can be linked

Every decimal-number setting on the nodes that draw, plus Transform and Blur. The graph
position of a card is excluded. This is worked out from the property's type and not from a
list, so settings added later are linkable automatically.

Separator settings are excluded. One could end up reacting to itself, and changing its window
or band count every frame would keep clearing its smoothing. Because sources are always audio
nodes and targets never are, links cannot form a loop.

## How it is built

**Naming.** `NodeGraph::link()` already means a wire, so the code and the file call this a
*drive*. On screen it is a link.

**The moving value is kept apart from the setting.** The creator's value stays in the node's
property. The moving value lives beside it as a separate live value that is never saved. The
canvas draws the live one, and the inspector edits the real one. Writing into the property
instead would mark the project changed 60 times a second and fight the slider being dragged.

**Each frame**, in `SpectrumEngine::applyResults`, which preview and export both go through:

1. Take the source's volume: the average of its bands, leaving out bands below the lowest
   frequency it can resolve (`activeFrom`). My call; the Audio node has one band already.
2. Map it through the volume range to an amount from 0 to 1.
3. Smooth that amount with Rise or Fall, as time constants using the frame's real `dt`
   ([ADR-0010](../../decisions/0010-smoothing-is-a-time-constant.md)).
4. Live value = quiet value + (loudest value − quiet value) × amount.

Preview and export keep separate smoothing state, as the analyzers do. It is cleared wherever
theirs is: on a seek, on loading a project, and when an export starts.

**Signals.** Adding or removing a drive announces the new set of drives and marks the project
changed. Editing one only marks it changed. Neither emits `topologyChanged`, because the draw
order is the same ([ADR-0006](../../decisions/0006-topology-vs-graph-changed.md)). Live values
do neither. Editing must not rebuild the dashed lines, or they would flicker during a drag.

**Images decode once.** `ImageLayerView` ties the decoded size to the drawn size, so linking an
image's size or crop would reload the file every frame. It must decode once, large enough for
the bigger end of the link.

**The save file** gains a list beside `connections`:

```json
"drives": [
  { "from": 3, "to": 9, "property": "scale", "loudest": 1.12,
    "quietAt": 0.30, "loudAt": 0.80, "riseMs": 0, "fallMs": 200 }
]
```

The format becomes version 4, so an older Krave refuses the file instead of silently dropping
the links. This build must open **both 3 and 4**: a version 3 file simply has no drives.
Raising the number alone would lock out every existing project, since today's loader accepts
one version only. This amends
[ADR-0018](../../decisions/0018-no-in-app-migration.md). A drive that makes no sense is
dropped with a warning, and the rest of the file loads.

**A timing fix this depends on.** When the preview falls behind, `SpectrumEngine::tick` skips a
frame but forgets the time that passed, so smoothing runs slow until it catches up. Export
never skips, so the two can differ. The skipped time should carry over to the next frame.

## Edge cases

| Situation | Result |
|---|---|
| No track loaded | The setting rests at its quiet value |
| The Separator is not wired to Audio | Same, and the link says why nothing is moving |
| Playback paused | The setting holds where the music stopped |
| Both range handles on the same value | Acts as a switch: quiet below it, loud from it up |
| Separator auto-gain is on (the default) | Quiet sections pulse nearly as hard as loud ones. The row's help says to turn it down for true volume |

Two limits to accept: text size moves in whole pixels, so a smooth text pulse should go through
a Transform, and Rise / Fall can only add smoothing to what the Separator already applies.

## Constraints

- Works with the released Quilt 1.1.0. It has no two-handled range control, so the volume
  range meter is a new control in `gui/controls/`.
- `gui/canvas/` still imports neither Quilt nor `krave`.
- Dashed-line geometry is arithmetic over `graphX`/`graphY`, never `mapToItem`.
- The rows inside a link must not be `NumberRow`s with a `name`: `tst_ui` treats each of those
  as a property of the node.

## Tests

| Must hold | Where |
|---|---|
| Every decimal setting on visual, Transform and Blur nodes can be driven; none on audio nodes | `tst_graph` |
| Deleting either node removes the drive; renaming keeps it; topology is untouched | `tst_graph` |
| The 0.30 / 0.55 / 0.80 example gives 1.00 / 1.06 / 1.12 | with the drive code |
| Rise and Fall agree at 30 and 60 fps | with the drive code |
| Drives survive save and load; a bad one is dropped alone; version 3 files open | `tst_project` |
| Moving values never change the saved file or the changed marker | `tst_project` |
| The canvas draws the live value for **every** linkable setting | `tst_canvas` |
| Linking, editing and removing from the inspector gives no QML warnings | `tst_ui` |

The canvas test matters most. A view that reads the setting instead of the live value looks
right until someone links it, and then silently doesn't move.

## Documentation

A new ADR for drives, the amendment to ADR-0018, and the pages `CLAUDE.md` lists for the files
touched. `CLAUDE.md` also gains the live-value rule, marked *silent*. One example project shows
a pulse without needing an image file.

## Phase 2: formulas

Gets its own design once links are in use. It covers what a link can't: shaking, thresholds,
mixing sources, and movement over time.

Quilt already has much of this: number fields that accept `=…`, a "driven" state, error
messages, and a safe expression language with `sin`, `clamp` and `step`. What is missing is
running formulas during export, where there is no editor, and giving them time and several
sources.

Phase 1 leaves room by allowing one link per setting, which gives a formula one obvious home,
and by computing the live value in one place.

## Left to the builder

How live values are exposed to QML, the exact look of the link button, meter and label, how the
link's rows are attached under a `NumberRow`, and the order of work.
