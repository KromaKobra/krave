# ADR-0027 — Undo remembers the project, not the actions

**Status:** Accepted · **Source:** `src/document/Snapshot.h`, `src/document/History.h`, `NodeGraph::restore` · **Pinned by:** `restoringEveryPropertyOfEveryType`, `restoringASettingTouchesNothingElse`, `aGestureIsOneStep`, `everyEditInTheInspectorIsOneUndo`

## Context

Krave had no undo. A deleted node was gone, along with its pipes and its links, and New threw
away an unsaved project without a word.

What a creator edits is spread out: settings, positions, pipes, links and their numbers, and
whatever the next node type brings. An edit that undo misses is worse than one it never
promised, because by then somebody has counted on it.

## Decision

**After each thing the user does, remember the whole graph. To undo, go back to the state
before, changing only what differs.**

- A `Snapshot` is the graph as plain data. `Project` writes its file from the same one, so what
  is saved can be undone, and there is no second list of what counts.
- `History` hears `graphChanged` and works out for itself what changed. Nothing registers with
  it, and no feature needs undo code of its own.
- `NodeGraph::restore` changes the living graph in place. `resetNodes` would be less code, but it
  makes every node anew: the selection goes, images reload, each card is rebuilt. Undoing a
  setting would also be a topology change, against
  [ADR-0006](0006-topology-vs-graph-changed.md).

**One step is what was done in one turn of the event loop**, or between `history.begin(item)` and
`history.end(item)`. The first is right for a click and a menu without anyone saying so. The
second is for a drag. Quilt's controls announce the start and end of an edit, and `EditRow`
passes that on for every row of the inspector.

### What was turned down

**A list of actions, each with its opposite.** It takes less memory, and it is what Qt's
`QUndoStack` is for. But every feature then needs its reverse written, and what somebody forgets
cannot be undone and says nothing. Deleting a node alone would need its pipes, its links, their
numbers and its place in the list put back by hand.

## Consequences

A property added to a node can be undone with no more code, as it is saved with no more code.
`restoringEveryPropertyOfEveryType` walks them all.

Memory stays small because a node that did not change shares its data with the step before. Two
hundred steps are kept (`History::kMaxSteps`).

The price is one rule for whoever writes a drag of their own: **say when it starts and ends.**
Without that it still works, but one drag takes fifty undos. `begin` takes the item doing it, so
that an item destroyed halfway ends its own gesture; left open, it would swallow every edit after
it.

A **live value is never a step**, because a snapshot holds the settings and not `live`.
→ [ADR-0026](0026-a-drive-moves-a-live-value.md)

The unsaved dot follows from the same comparison: the project is changed when it differs from
what was last saved or opened, so undoing back to that clears it.

## Revisiting it

A snapshot walks every property of every node. That is nothing for the tens of nodes a project
has, and would show for thousands. Then `History` could be told which nodes were touched and copy
only those, with the rest as it is.

The canvas's size and colour are not in it, since nothing in the editor changes them. If
something does, they belong in `Snapshot`.
