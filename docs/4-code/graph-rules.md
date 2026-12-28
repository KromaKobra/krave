# 4 · Graph rules — ports, linking, cycles, deletion

**Sources:** `src/document/NodePorts.h`, `src/document/NodePorts.cpp`, `src/document/NodeGraph.h`, `src/document/NodeGraph.cpp`, `src/document/Node.cpp`, `src/document/Drive.h`, `src/document/Drive.cpp`, `src/document/NodeClipboard.*`, `tests/tst_graph.cpp`, `tests/tst_clipboard.cpp`

Everything that decides what may connect to what, and what happens when the graph
changes.

---

## The port table

One static table in C++ describes every node type. **It lives in C++ rather than QML**
because flattening, cycle detection, the deletion cascade and link validation all read
it, and all of them must run headless in the tests with no QML engine anywhere.
`NodeTypes.qml` keeps presentation only — icon, title, blurb.
→ [ADR-0003](../decisions/0003-port-table-in-cpp.md)

### The grid

`NodePorts.cpp:49-161`. Input ports are listed **in index order, and index order is
meaningful** — see [compositing order](#port-index-is-compositing-order) below.

| Type | Inputs (index → name · kind · accepts · required · stacked) | Output | essential | visual |
|---|---|---|---|---|
| `output` | 0 → `visual` · Visual · {Visual} · **required** · stacked | **none** | **yes** | no |
| `audio` | *(none)* | **Audio** | **yes** | no |
| `separator` | 0 → `audio` · Audio · {Audio} · **required** · *not* stacked | **Audio** | no | no |
| `background` | *(none)* | Visual | no | **yes** |
| `spectrum` | 0 → `visual` · Visual · {Visual} · optional · stacked<br>1 → `audio` · Audio · {Audio} · **required** · *not* stacked | Visual | no | **yes** |
| `text` | 0 → `visual` · Visual · {Visual} · optional · stacked | Visual | no | **yes** |
| `lyrics` | 0 → `visual` · Visual · {Visual} · optional · stacked | Visual | no | **yes** |
| `particles` | 0 → `visual` · Visual · {Visual} · optional · stacked | Visual | no | **yes** |
| `image` | *(none)* | Visual | no | **yes** |
| `merge` | 0 → `background` · Visual · {Visual} · optional · stacked<br>1 → `foreground` · Visual · {Visual} · optional · stacked | Visual | no | no |
| `transform` | 0 → `visual` · Visual · {Visual} · optional · stacked | Visual | no | no |
| `blur` | 0 → `visual` · Visual · {Visual} · optional · stacked | Visual | no | no |
| `mask` | 0 → `visual` · Visual · {Visual} · optional · stacked<br>1 → `mask` · **Mask** · {Visual} · **required** · *not* stacked | Visual | no | no |

`ImageNode` deliberately has **no visual input** — "stacking one thing over another is
what Merge is for, and giving every visual type a pass-through input is what made the
graph a chain in the first place".

### The four `PortSpec` flags

| Field | Meaning | Get it wrong and… |
|---|---|---|
| `name` | **Stable identifier.** This string is what is serialized as a connection's `port` field. | Renaming it silently breaks every existing project file. → [ADR-0004](../decisions/0004-connections-keyed-by-port-name.md) |
| `accepts` | The output kinds legal on this input. A Mask input declares `{Visual}`, so "blue accepts purple" needs no special case in the validator, the hit test, or the highlighting. | → [ADR-0005](../decisions/0005-accepts-list-on-inputs.md) |
| `required` | Is the node **useless** without it? True only for data dependencies. | Marking a compositing input required puts a warning on nearly every graph and teaches people to ignore the marker. → [ADR-0009](../decisions/0009-required-marks-data-dependencies.md) |
| `stacked` | Does the subgraph reaching this port join the **draw list**? | A mask would be silently drawn as a layer *as well as* cut with. |

Every Audio port is `required` and **not** `stacked`. That pairing is asserted by
`tst_graph::portTableInvariantsHold`. The Mask port has the same two: without it the node does nothing,
and what is plugged into it is never seen.

### `PortKind`

| Kind | Colour | Status |
|---|---|---|
| `Visual` | purple `#b07cff` | in use |
| `Audio` | orange `#e8a05c` | in use |
| `Mask` | blue `#6fb6ef` | in use, by the `mask` node |

The colour a port and its edges are drawn in is a pure function of the kind, so **the
kind is the visible type**. `Appearance.colors.portColor(kind)` is the one switch on a kind string
in the whole QML tree.

A Mask port takes a Visual output: the kind says what the picture is *for* there. No node has a Mask
output. `tst_graph::maskInputsAcceptVisualOutputs` holds the rules: it accepts Visual, and is not stacked.
→ [ADR-0034](../decisions/0034-a-mask-cuts-each-layer-with-a-picture-of-its-own.md)

### Consulting the table

`nodeTypeSpec(typeId)` is a **linear scan returning the first match**, with a
`qWarning` and `nullptr` on a miss — hence `portTableCoversEveryNodeType` checks for
duplicate ids, which would shadow silently.

`Node::spec()` falls back to a static default-constructed `NodeTypeSpec` for an unknown
id, "so a missing entry degrades to a port-less node rather than dereferencing null".

> **`NodeTypeSpec::visual` must agree with the class hierarchy.** `Node::isVisual()`
> reads the flag, but `RenderList::flatten` branches on
> `qobject_cast<VisualNode*>`. Nothing mechanically enforces that the two agree.

---

## Edges are slots, not a list

In memory, an input is **one pointer**. `Node::m_inputs` is a `QVector<Node*>` sized
from the port table, and only `NodeGraph` may write it (`friend class NodeGraph`; QML
cannot reach it at all).

From `Node.h:168-175`:

> "In memory an input is a SLOT, so 'one input, one source' is structurally impossible
> to violate — there is nowhere to put a second source, the deletion cascade is one pass
> nulling matching pointers, and the flatten is a pointer walk with no lookups."

**There is no "single input" rule to enforce, because the illegal state is
unrepresentable.** On disk it becomes a flat edge list keyed by port *name* instead,
which is readable, diffable, and survives the port table being reordered.

`m_inputs` is `mutable` and lazily sized, because `spec()` is virtual and cannot be
called from the base constructor.

---

## `canLink` — the six checks, in order

`NodeGraph.cpp:271-300`. QML runs this for the hover preview *and* `link()` re-runs it
on drop, so the two can never disagree.

1. **Self-link** — `fromId == toId` → false.
2. **Existence** — either node missing → false.
3. **Source has an output** — `!fromSpec.hasOutput` → false. This is what stops anything
   being driven from the Output node.
4. **Port exists** — `to->portIndex(toPort) < 0` → false.
5. **Kind compatibility** — `accepts.contains(fromSpec.outputKind)` → else false.
6. **Acyclicity** — `!reachesUpstream(from, to, seen)`.

**Not checked:** whether the target port is already occupied (replacement is
intentional), whether `required` inputs are satisfied, or whether the result is reachable
from the Output. Orphan subgraphs are legal and cost nothing.

### `link` and `unlink`

`link()` returns `true` **without emitting anything** if the edge already exists — "do
not churn the render list". Callers cannot distinguish "created" from "already there".
Dropping onto an occupied input **replaces** silently, "which is what every node editor
does and what the gesture reads as".

> It is called `link`, not `connect`, because a member of that name shadows
> `QObject::connect` inside every other member function of the class — "a remarkably
> annoying way to lose an afternoon".

---

## Cycles: three independent guards, none redundant

Nothing in a layer stack could be cyclic. This is a genuinely new failure mode, and it
is guarded in three separate places because each is reachable without the others.

| Guard | Where | Protects against |
|---|---|---|
| `reachesUpstream` | `NodeGraph.cpp:254-269`, used by `canLink` | Building a cycle through the editor |
| `onPath` path-set | `RenderList::flatten` | A **hand-edited or corrupt file**, which never goes through `canLink`. Unguarded recursion on A→B→A is a hard crash, not a bad picture |
| `seen` set | `AudioSourceNode::audioRoot` | A separator loop — "an unguarded walk over A→B→A never returns" |

(A fourth, `depthOf`'s `onPath`, keeps `autoLayout` terminating.)

`reachesUpstream` is a recursive DFS following **every** input port — audio included,
because "separator → separator → separator loops just as readily as a visual chain
does". The `seen` set is a memoizing visited set, which is correct and cheaper for a
pure reachability question.

Since `resetNodes` applies loaded edges **through `link()`**, a cyclic file can never
produce a cyclic in-memory graph. That is exactly why
`tst_graph::flattenSurvivesACycleBuiltByHand` has to *simulate* the re-entrant state
rather than build one.
→ [ADR-0008](../decisions/0008-two-independent-cycle-guards.md)

---

## Drives

A **drive** makes one setting follow the volume of one audio source. The screen calls it a
*link*; the code cannot, because `NodeGraph::link()` plugs in a wire. It is not an edge: it
takes no port, and it changes nothing about what is drawn over what.
→ [ADR-0026](../decisions/0026-a-drive-moves-a-live-value.md)

`canDrive(sourceId, targetId, setting)` asks two things:

1. **The source is an `AudioSourceNode`.** Nothing else has a volume.
2. **The target has that drivable setting** — `Node::drivableSettings()`, every decimal
   property a non-audio type adds to `Node`, less those its `canBeDriven` turns down: `wiggleSpeed`
   and, of a text, `sweepEvery` and `sweepTakes`
   (→ [ADR-0030](../decisions/0030-a-wiggle-is-a-function-of-the-track.md)); of lyrics, the times
   and everything about coming on and going off
   (→ [ADR-0032](../decisions/0032-a-line-of-lyrics-is-a-function-of-the-track.md)); and of particles,
   the three speeds, the direction, the spread and the depth
   (→ [ADR-0033](../decisions/0033-particles-are-a-function-of-the-track.md)). An audio node
   has none, by rule.

**So a loop is impossible and there is no guard for one.** Every drive runs from an audio node
to a node that is not one, and nothing runs back.

| Situation | Result |
|---|---|
| A new drive | `loudest` starts at the setting's own value, so it moves nothing yet |
| `addDrive` on a setting that is already driven | the same drive, with a new source and its numbers kept |
| Either node is deleted | the drive goes with it, and the setting is handed back |
| The source is renamed | nothing; drives hold ids, not names |
| `loudAt` not above `quietAt` | a switch at `loudAt` |

---

## The deletion cascade

`NodeGraph.cpp:205-252`, in order. Steps 3 to 6 are `takeNode`, which undo shares:

1. `canRemove` gate — the node exists **and** is not `essential`.
2. **Drop its drives**, from either end, while both nodes are still there to be told.
   `drivesChanged` if there were any.
3. **Break every incoming edge first** — a nested sweep over all nodes × all ports,
   nulling any pointer equal to the victim, "so nothing downstream is left holding a
   pointer to a deleted node".
4. `beginRemoveRows` / `removeAt` / `endRemoveRows`.
5. `disconnect(victim, …)` **then** `victim->deleteLater()`. Order matters:
   `deleteLater` so a QML binding still evaluating this node survives the turn;
   disconnect first "or its dying property writes would re-dirty the document".
6. Clear the selection if the victim was selected.
7. Emit `countChanged`, `topologyChanged`, `graphChanged`.

The victim's id is **never recycled** — `m_nextNodeId` is monotone and is reset only by a
document load, which re-derives it from the loaded maximum.
→ [ADR-0007](../decisions/0007-node-ids-are-never-reused.md)

---

## The signals

This is the most load-bearing line of design in the class.

| Signal | Emitted for | Listener |
|---|---|---|
| `topologyChanged` | nodes or edges added/removed | **`RenderList::rebuild` — and nothing else.** `NodeGraph::rebuildLists` calls it for every list, those of the masks first |
| `drivesChanged` | a drive added, removed or given another source | `driveLines`, and the inspector's rows |
| `graphChanged` | anything at all, including a property edit or a drag | `Project::setModified(true)`, and `History` |

Editing a drive's numbers is `graphChanged` alone, so the dashed lines are not rebuilt under a
drag. A **live value** is none of the three: it is not an edit, and it arrives every frame.

From `NodeGraph.h:215-230`:

> "Kept separate from graphChanged because dragging a node writes graphX at 60 Hz, and a
> render list that re-flattened on that would reset the canvas model every frame of every
> drag. **This one line of signal design decides whether the editor feels good or
> broken.**"

`connections` re-emits on `topologyChanged` only, so edge delegates rebuild on a rewire
and never on a drag.
→ [ADR-0006](../decisions/0006-topology-vs-graph-changed.md)

---

## Selection

`selectedIds` is the selection. **`selectedNodeId` and `selectedNode` are the only one that is
selected**, and 0 and null with none *or several*: everything that edits "the" selected node reads
those, and picking one of several would edit it without saying which. Writing `selectedNodeId`
selects that node and nothing else.

`removeNodes(ids)` leaves the Output and Audio alone and is one change: `selectionChanged`,
`countChanged`, `topologyChanged` and `drivesChanged` each come once at most.

A selection is not an edit. It is not saved, and not undone.

What a node *is* on the canvas, for the outline round it and for a click there, is
[render-list § What a node stands for](render-list.md#what-a-node-stands-for).

---

## Undo

`History` keeps up to 200 `Snapshot`s, the graph as the plain data a project file holds.
→ [ADR-0027](../decisions/0027-undo-remembers-the-project.md)

**What is one step.** It hears `graphChanged`, and takes a snapshot when the turn of the event loop
is over. Between `begin(item)` and `end(item)` it waits. A step that changed nothing, like a pipe
picked up and put back, is not kept.

| Gesture | Who says so |
|---|---|
| Any row of the inspector, and the numbers of a link | `EditRow`, from Quilt's `editStarted` and `editFinished` |
| Dragging one card or several, the snap at the end included | `NodeCard` |
| Drawing or moving a pipe | `PortDot`, before it takes the old one out |

**Going back** is `NodeGraph::restore(snapshot)`. A node in both states stays the same object, and
only the properties that differ are written. In order:

1. Drop the drives the other state does not have, while their nodes are still there.
2. `takeNode` each node it does not have.
3. Go down its nodes: write what differs on those that stayed, and insert the missing ones in
   their old row, under their old id.
4. Set every input slot straight from its edges. **Not through `link()`**, which would check each
   pipe against a graph that is half one state and half the other.
5. Make or update the drives, in its order.
6. Emit `countChanged`, `topologyChanged` and `drivesChanged`, each once and only if that kind of
   thing changed, then `graphChanged`.

It returns the ids it changed. After an undo those are selected: the nodes that came back if any did,
nothing new if nodes only went, and otherwise the ones that changed.

---

## Copy and paste

`NodeClipboard` puts a `Snapshot` of the copied nodes on the system's clipboard, written the way a
project file is and with the same version number, under a type of its own:
`application/x-krave-nodes+json`. So a paste works in another project and in another Krave.

| What is joined to a copied node | In the copy |
|---|---|
| a pipe or a link from another copied node | the same, between the copies |
| an audio pipe, a mask or a link from a node that was not copied | kept, from that same node |
| what it is on top of (a `stacked` port) | left out: joining the original and the copy would draw it twice |
| whatever its output goes to | left out |
| the Output, the Audio node | never copied |

"That same node" is looked up by id, which holds only in the document it was copied in. In another
one the ids are other nodes, and only the track is found again: the clipboard says which id it was.

`NodeGraph::addCopies` makes the nodes, under new ids, and sends each signal once. Where they go is
`GraphCanvas.roomFor`: the nearest place with no card on it, from where the originals were, or from
the middle of the view when that is out of sight. "Paste here" in the background's menu puts them
where the menu was opened.

---

## Port index *is* compositing order

`NodePorts.cpp:9-13` explains three behaviours at once:

> "Port ORDER is layout order: inputs run left to right along a node's top edge. It is
> also compositing order — port 0 is the bottom of the stack — which is why RenderList
> walks the inputs in index order rather than by name, and why Merge's `background` port
> must come first."

Swap a Merge's two edges and the draw order flips. That is the whole of Merge's
behaviour; there is no code on the class.
→ [ADR-0021](../decisions/0021-port-index-is-compositing-order.md)

---

## Loading: defensive at every level

`resetNodes` (`NodeGraph.cpp:632-717`) takes ownership of parsed nodes and resolves
edges. Its policy is that **a slightly wrong file should open and be fixable rather than
refuse**:

| Situation | Result |
|---|---|
| A second Output or Audio node | `qWarning`, the extra is deleted |
| No Output / no Audio | `qWarning`, one is **synthesized** |
| Unknown node type | silently skipped (`createNode` returns null) |
| Unknown property key | silently ignored by `setProperty` |
| Invalid edge | `qWarning` naming it, **that edge only** is dropped |
| Unknown port-kind string | falls back to `Visual` |

The only hard rejections are a JSON parse failure and a wrong format version.
→ [ADR-0022](../decisions/0022-defensive-load.md)

`resetNodes` calls `rebuildLists()` **explicitly before its signals**, so
anything reacting to `topologyChanged` or `selectionChanged` already sees the correct
draw list; the subsequent rebuild is a no-op thanks to the equality check.

### `loadDefaults`

Five nodes with fixed ids — output 1, audio 2, separator 3, background 4, spectrum 5 —
wired `2→3.audio`, `3→5.audio`, `4→5.visual`, `5→1.visual`, then `autoLayout()`. It is a
**working project out of the box**: bars move without the user having to discover that an
analyser is needed first.

> A default-constructed `NodeGraph` has **no Output at all** — a state no public path in
> the app produces. Both test files carry a `minimalGraph()` helper for this reason.

---

## `autoLayout`

Rows by longest-path depth, columns by node id within a row; grid constants `kMargin 40`,
`kColumnStep 224`, `kRowStep 150`. Sorting by id makes it **stable** — pressing Arrange
twice shuffles nothing. `GraphLayout` divides by the same three numbers → keep them alike;
`tst_ui::theSquaresLineUpWithTheCards` fails if they are not.

Depth is the **longest** path from any input-less node, not the shortest: "with the
shortest path, a spectrum fed by both a background (depth 0) and a separator (depth 1)
would land level with the separator".

---

## The QML surface

| `Q_INVOKABLE` | Used by |
|---|---|
| `addNode(typeId, x, y)` | add menu |
| `removeNodes` / `canRemove` | `Delete` shortcut |
| `selectAll` | `Ctrl+A` |
| `nodeClipboard.copy` / `places` / `paste` | `Ctrl+C`, `Ctrl+V`, "Paste here" |
| `canLink` / `link` / `unlink` | drag-to-connect |
| `nodeById` / `nodeAt(row)` | card lookup, port hit test |
| `canDrive` / `addDrive` / `removeDrive` / `driveFor` / `isDrivable` / `hasAudio` | the inspector's link button and rows |
| `portsFor(typeId)` | `NodeCard` port layout |
| `outputKindFor(typeId)` | `PortDot` |
| `creatableTypes()` | add menu model (everything not `essential`) |
| `autoLayout()` | Arrange button |

Model roles: `nodeObject`, `name`, `typeId`, `layerVisible`.

---

## Tests that pin this

| Test | Protects |
|---|---|
| `portTableCoversEveryNodeType` | the exact thirteen-type set; no duplicate ids; `createNode` refuses unknown types |
| `portTableInvariantsHold` | port names unique per node; `accepts` non-empty; every Audio port required and unstacked |
| `onlyDataDependenciesAreRequired` | the exact required-port lists |
| `maskInputsAcceptVisualOutputs` | a Mask port accepts Visual and is not stacked, and there is one |
| `portKindNamesRoundTrip` | kind ⇄ string, unknown → `Visual` |
| `mismatchedTypesCannotConnect` | `canLink` and `link` agree |
| `cyclesAreRejected` | 2-node, 3-node, audio-only and mixed cycles |
| `aCycleThroughAMergesSecondInputIsRefused` | Merge's second stacked input closes no loop |
| `flattenSurvivesACycleBuiltByHand` | the flatten's independent guard |
| `connectingAnOccupiedInputReplacesTheEdge` | replacement, and that there is nowhere for a second source |
| `deletingANodeBreaksItsConnections` | no dangling pointers; selection cleared |
| `nodeIdsAreNotReusedAfterDeletion` | 20 add/remove cycles never reissue an id |
| `essentialNodesCannotBeCreatedOrRemoved` | output and audio are fixed |
| `defaultProjectHasExactlyOneOutputAndOneAudio` | `loadDefaults` is a working project |
| `oneOutputFeedsManyInputs` | fan-out costs one analysis, not one per consumer |
| `unconnectedSeparatorsAreNotAnalyzed` | `audioRoot` is the liveness predicate |
| `chainedSeparatorsBothResolveToTheSameAudioRoot` | chained separators do not cascade |
| `renderListIgnoresPropertyChanges` | the topology/graph signal split |
| `onlyThePictureCanBeDriven` | the exact settings a drive may move |
| `audioSettingsCannotBeDriven` | `canDrive` and `addDrive` agree |
| `aSettingHasOneDrive` | a second source replaces the first and keeps the numbers |
| `deletingEitherEndRemovesTheDrive` | no drive outlives a node; the setting is handed back |
| `drivesAreNotTopology` | which signal each kind of change sends |
| `restoringASettingTouchesNothingElse` | undoing a number rebuilds nothing |
| `restoringADeletedNodeBringsBackItsPipesAndLinks` | id, row, pipes, links and their numbers |
| `restoringEveryPropertyOfEveryType` | whatever is saved can be undone |
| `aCopyHasEverySetting` | whatever is saved is copied |
| `aCopyIsNotPutOnTopOfAnything`, `aCopyHearsWhatTheOriginalHears`, `aCopiedMaskKeepsItsMask` | which pipes a copy keeps |
| `anotherProjectSharesOnlyItsTrack` | an id is not taken for another project's node |

---

## See also

- [render-list](render-list.md) — what the flatten does with `stacked` and port order
- [node-reference](node-reference.md) — the properties on each type
- [guides/add-a-node-type](../guides/add-a-node-type.md)
