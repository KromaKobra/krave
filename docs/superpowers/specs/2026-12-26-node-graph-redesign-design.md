# Node graph redesign — design

**Status:** approved · **Date:** 2026-12-26

Make a big project readable and easy to move around in, and make it obvious which node draws
which thing on the canvas.

"My call" marks a decision nobody asked for. Those are the ones to check while reading.

## Why

In a big node-based project it is hard to see what is happening, hard to move around, and hard to
tell which element on the canvas belongs to which node.

`examples/SyrexAttemptv5.mvproj` is the project to judge by: 26 nodes, 27 pipes, 7 audio links.
Today, with the graph given half of a 1500 × 940 window, 8 of its 26 nodes fit. Three of its
nodes (Haze, Rim, Bars) draw the same hill in the same place, so neither a box nor an outline can
tell them apart. Seeing one by itself can.

## Goals

- All 26 nodes of `SyrexAttemptv5` in view at once, with names that can be read. The check is a
  graph panel half of a 1500 px window wide. There, Names only shows every name in full, and Small
  pictures may cut a few long ones. In a narrower panel, reading names takes zooming in; the
  default panel sizes stay as they are (my call).
- Any part of the graph reachable in one or two gestures.
- From a node, see what it draws. From the canvas, find the node that drew it.
- Nothing done by accident is lost for good: undo covers the whole project, and Krave asks before
  throwing away unsaved changes.

## Not in this version

- Editing several nodes' settings at once.
- Copy, paste and duplicate.
- Groups, frames or notes in the graph.
- Moving or resizing elements by dragging them on the canvas.
- A right-click menu on nodes. Only the background gets one.
- Routing pipes around nodes. A pipe may still pass behind a card.

## What would make it a failure

- An editing aid (fade, outline, picture) ends up in an exported video.
- The preview drops below the smoothness it has today because of the small pictures.
- An edit that undo misses, or a slider drag that takes fifty undos to reverse.
- Changing the look rewrites a project's layout or marks it as changed.

## Approaches

**Pictures of one element**, used by the node pictures, the fade and the outline:

| Approach | Trade-off |
|---|---|
| **Draw the element again, separately** | **Picked.** Shows hidden things whole: Rim lies under Bars. Costs extra graphics work, so the cost is measured early. |
| Darken the other layers in the real canvas | Cheaper, but Rim stays hidden under Bars, and the exporter draws that same canvas, so a mistake reaches the finished video. |

**Undo:**

| Approach | Trade-off |
|---|---|
| **Remember the whole project after each change, restore only what differs** | **Picked.** Covers every kind of edit, including node types added later. Needs edits grouped, so a drag is one step. |
| Record each action and its reverse | Less memory, but every feature needs its own undo code, and what is forgotten cannot be undone. |

**The panel itself** extends today's `GraphCanvas`. A rewrite would only pay off for much larger
graphs.

## Order of work

Three stages. Krave works, and is worth using, after each.

1. Undo and redo, and a prompt before unsaved changes are lost.
2. The new graph panel, with the Names only look.
3. Small and Big pictures, point to preview, and the clickable canvas.

---

## Stage 1: undo, redo and unsaved changes

Ctrl+Z undoes; Ctrl+Shift+Z and Ctrl+Y redo. Both are in a new **Edit** menu, along with Select
all and Delete (my call).

**What counts:** every change that is saved in the project. Nodes, pipes, audio links and their
numbers, every setting, names and positions.

**What does not:** selection, the view, the look, playback, volume.

**One gesture is one step:**

- A drag of a slider or a node, however long.
- One typed value. A name typed into a field is one step, not one per letter.
- Deleting or moving several nodes together. A deleted node comes back with its pipes and links.
- Arrange.

Quilt's fields already mark where an edit starts and ends (`editStarted` / `editFinished`). Krave's
own `VolumeRange` does not, and writes two values on every move, so it needs the same.

**The rest are my calls:**

- At least 100 steps are kept.
- New and Open clear the history. Save does not.
- Undoing back to the saved state clears the unsaved dot.
- Undo selects the nodes it changed.
- Undo is off during an export, like every other command that changes the document.

**What the builder must respect:**

- Restore into the living nodes. Replacing them all, as `resetNodes` does, would clear the
  selection, reload every image and rebuild every card.
- A node brought back keeps its old id. `m_nextNodeId` never goes back down, so a new node never
  takes the id of one that redo could bring back.
  → [ADR-0007](../../decisions/0007-node-ids-are-never-reused.md)
- Undoing a setting or a position is not a topology change.
  → [ADR-0006](../../decisions/0006-topology-vs-graph-changed.md)
- While text is being typed, Ctrl+Z belongs to that field. After a value has been dragged or
  committed, it belongs to the project.
- A live value is never recorded. → [ADR-0026](../../decisions/0026-a-drive-moves-a-live-value.md)

### Save changes?

New, Open, Quit and closing the main window ask first when the project has unsaved changes:

| Button | Result |
|---|---|
| Save | Saves, then carries on. A project with no file yet asks where to save first. If that is cancelled, or saving fails, nothing else happens |
| Don't save | Carries on, and the changes are lost |
| Cancel, or Esc | Back to the project |

With nothing unsaved there is no question. Open asks before it shows the file dialog (my call).
Closing a popped-out panel asks nothing.

---

## Stage 2: the graph panel

### Three looks

They replace today's cards.

| | Names only | Small pictures | Big pictures |
|---|---|---|---|
| Good for | Simple and light | The middle ground, and the default | Projects simple enough to know by sight |
| Card | 112 × 28 | 138 × 34 | 104 × 80 |
| Column / row step | 128 / 64 | 160 / 64 | 128 / 112 |
| Shows | Coloured edge, type icon, name | Picture on the left (56 wide), name on the right | Picture on top (58 high), name under it |
| Name | Up to two lines | Up to two lines | One line |

Sizes are pixels at 100% zoom, as tried in the prototype. They may be adjusted by a few pixels.

- The coloured edge is the colour of what the node puts out: purple for picture, orange for audio.
  The Output has nothing to put out, and takes purple.
- **Names stop shrinking at 8.5 px on screen.** Zoomed out further, text stays that size and is cut
  short with "…". Once a card is too low for one line of it, the name is left out (my call).
- Today's marks stay: hidden layer, missing required input, the Output's stronger edge, the
  selection ring. The ring is never a fill.
- Resting on a card shows its full name and type, because the type is no longer written on it
  (my call).

**Switching:** three buttons in the bar under the graph, and the right-click menu.

**Until stage 3** there are no pictures, so the switch is left out and every project shows Names
only.

**Remembered per project, on this computer.** A new project starts on Small pictures. The look is
never written to the `.mvproj`, and changing it does not mark the project as changed. Save as
carries it to the new file. → [ADR-0017](../../decisions/0017-no-audio-path-in-project.md)

**Positions.** The saved `graphX` / `graphY` keep their meaning, so old projects open unchanged and
the format version stays at 4. Each look draws them closer together or further apart:

```
x on screen at 100% = (graphX - 40) × column step / 224
y on screen at 100% = (graphY - 40) × row step / 150
```

224, 150 and 40 are the spacing and margin Arrange uses now. Switching looks never rewrites a
position. Hand-placed nodes can overlap in a taller look: of the 13 example projects, one does
(`SyrexAttemptv3-lightweight`, three pairs, in Big pictures). Krave leaves them for the user to
move or Arrange (my call).

### Moving around

| Gesture | Result |
|---|---|
| Ctrl+scroll | Zoom around the pointer, 20% to 250% |
| Scroll, Shift+scroll | Move up and down, sideways |
| Middle-drag, also over a card | Move the view |
| F, or the button in the bar | Fit all. Replaces "Reset the view" |
| 1 | Zoom to 100% |

Opening a project fits all of it, never zoomed in past 125%. The bar shows the zoom level. F and 1
stand down while a field is being typed into.

**Overview map.** Bottom right, about 150 × 120 at most, shown only while some node is out of view.
Nodes are blocks in their pipe colour, selected ones white, and a frame marks what is in view.
Clicking or dragging on it moves the view there.

### Selecting

| Gesture | Result |
|---|---|
| Click a node | Select only it |
| Ctrl+click or Shift+click a node | Add it, or take it out (my call) |
| Drag on empty space | Box select. Touching a card is enough |
| The same with Shift held | Add to the selection (my call) |
| Click empty space, or Esc | Select nothing |
| Ctrl+A | Select all (my call) |
| Drag a selected node | Move the whole selection |
| Delete | Delete the selection, except the Output and Audio nodes |

Selection is now a set everywhere in Krave. With exactly one node selected, everything behaves as
today. With several, Properties says "8 nodes selected" and shows no settings, and Rename is off.

### The background and its menu

Faint squares replace the dots, one to each step of Snap to grid, thinning out as the view zooms out. Right-clicking the
background opens:

```
Add node              ▸     placed where the menu was opened (my call)
────────────────────────
Node look
  Names only
✓ Small pictures
  Big pictures
────────────────────────
✓ Snap to grid
  Squared pipes
✓ Overview map
────────────────────────
Arrange in rows
Fit all               F
Zoom to 100%          1
```

Snap to grid, Squared pipes and Overview map are kept on this computer and apply to every project
(my call). The ticks above are the starting values.

**Snap to grid** uses steps of half a column, a little more than half a node's width, and of a row (half
a row in Big pictures). It acts when the mouse button is let go.
With several nodes, the one under the pointer snaps and the rest move by the same amount, so their
arrangement survives. Off means nodes stay exactly where they are dropped. Nodes snapped in one look
stay lined up with each other in another, but may sit off its squares (my call).

**Squared pipes** go down, across and down, with rounded corners. When the target is not below the
source, the pipe leaves downward, crosses, and still enters from above. A pipe being dragged uses the
same style.

**Audio links** stay dashed lines between the sides of cards, but faint and without labels. When
either end is selected or under the pointer, its links light up and show their labels. Clicking a
label still selects the node being moved.

### What the builder must respect

- Every rule in [qt-quirks](../../4-code/qt-quirks.md). In particular: no `mapToItem` in a
  binding, no `drag.target` on a card, no snapping during a drag.
- Endpoints stay arithmetic over `graphX` / `graphY`. The look is one more input to it.
- Pipes keep their thickness on screen when zoomed. So does the reach for grabbing a port and for
  dropping a pipe on one, or wiring becomes impossible when zoomed out.
- Today a card's drag area is inset by 10 px at the top and bottom to leave room for ports. On a card
  28 px high that leaves 8 px to grab. The room for a port must be around that port only.
- One drag of eight nodes writes sixteen positions a frame. None of it may reach the render list.

---

## Stage 3: pictures, preview and the clickable canvas

### What each node shows

| Node | On its card | On the canvas |
|---|---|---|
| Image, Spectrum, Text, Background | That element alone | The same |
| Merge, Transform, Blur | Everything that feeds into it | The same |
| Separator | Small bars, with the range it hears lit. A fixed drawing, not a live meter (my call) | Everything it moves: spectrums wired to it, and settings linked to it |
| Audio | Small bars, all lit | The finished picture, nothing faded |
| Output | The finished picture | The finished picture, nothing faded |

An element is shown the way it looks in the finished picture: in its place, with the blurs and
transforms further down the graph applied, and with its live audio movement.

**On the card** the picture zooms in on whatever is drawn, over a checkerboard, so a dark or thin
element is not lost. Very thin elements will still look nearly empty; that is accepted.

**Not in the finished picture** (hidden, or not connected to the Output): the card still shows a
picture, dimmed, and pointing at it does nothing on the canvas (my call).

### Point to preview

- Resting on a node for about 0.2 s fades everything else on the canvas to about 20% brightness.
  Moving on to the next node switches almost at once.
- Leaving the node brings the full picture back.
- Selecting a node outlines its element and fades nothing. Several selected nodes are all outlined.
- The outline follows the visible shape and moves with it. Text gets one outline round the whole
  block, not one per letter. Something that fills the frame is outlined at the frame's edge.
- There is no preview while a node, a pipe or a box is being dragged, or during an export.

### Clicking the canvas

- A click selects the front element whose visible shape is under the pointer. See-through parts do
  not count. A few pixels of slack make thin lines clickable.
- Clicking the same spot again goes one element deeper, and wraps round at the end.
- The names of everything under the click are listed in the caption line below the canvas. Pointing
  at a name previews that element; clicking it selects it.
- A click that hits nothing selects nothing.
- If the selected node is out of view in the graph, the graph moves to show it. The zoom stays.
- Only elements that draw something can be picked: Image, Spectrum, Text and Background.

At 100% zoom a drag on the canvas still scrolls it.

### Keeping it fast

- A card's picture is redrawn when something that affects it changes, and at most twice a second
  while playing. Cards out of view are not redrawn.
- **Measure this first**, before the rest of stage 3: `SyrexAttemptv5` playing, Small pictures, all
  26 nodes in view. The preview must hold the frame rate it has without pictures. If it does not,
  redraw less often while playing; if that is not enough, not at all while playing.
- **The outline is held to the same frame rate** and is part of the same measurement, with one node
  selected and with all of them. If it costs too much, it follows the shape a few times a second
  while playing; if that is not enough, it is hidden while playing (my call).

### What the builder must respect

- **Nothing of this may live in what the exporter draws.** It sits above the canvas, as the
  composition guides do, and `gui/canvas/` still imports neither Quilt nor `krave`.
- The graph and the canvas can be popped out into different windows, and one window cannot use
  another's textures. Card pictures have to work with the two apart.
- The canvas reads `live.x`, and so must the copies.

### Found on the way

In the preview, spectrum bars that reach past the frame are drawn over the surround. The export cuts
them off. The preview should too (my call to include it here, as it is one property).

---

## Tests

Each of these can be wrong without anyone noticing, so each needs a test:

- Undo reverses a change to every property of every node type. Walk them as
  `tst_ui::everyPropertyHasARow` does, so a new property is covered without being listed.
- One drag is one step.
- New, Open, Quit and closing the window each ask when there are unsaved changes, and do not when
  there are none. Cancel leaves the project as it was.
- Delete then undo restores the node, its id, its pipes and its links.
- Changing the look, the zoom or the selection does not mark a project as changed.
- Every example project keeps its saved positions through all three looks.
- Pipes and links still meet their ports in each look, at more than one zoom level.
- A click where Haze, Rim and Bars overlap reaches each of them in turn.
- An exported frame is the same with a node selected and pointed at as without.

## Documentation

- New ADRs: undo by remembering the project; element pictures drawn separately from the canvas; the
  look belonging to the computer and not the project.
- ADR-0007 gains the case of a node brought back by undo.
- The pages listed in `CLAUDE.md` for the files touched, plus
  [editor-ui](../../3-components/editor-ui.md), whose node editor section is largely rewritten.

## Left to the builder

- How the history is stored and compared, and how gestures are recognised.
- Where the per-computer settings live. `Session` and Qt's `Settings` are both in use already.
- How one element is drawn alone, and how its outline and its click area are worked out.
- How the panel is divided into files.
- Exact colours and timings, within the theme.
