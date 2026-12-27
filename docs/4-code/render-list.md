# 4 · The render list — how draw order is derived

**Sources:** `src/document/RenderList.h`, `src/document/RenderList.cpp`, `gui/canvas/VisualizerCanvas.qml`, `gui/canvas/LayerFrame.qml`, `src/engine/ElementPictures.cpp`, `tests/tst_graph.cpp`

There is no layer index anywhere in Krave. **Layering is a consequence of topology**, and
this file is the derivation.

---

## The claim

Every visual node has at most **one** visual input, so the subgraph reaching the
**Output** node is a chain. Walking that input backwards depth-first produces exactly the
ordered array `VisualizerCanvas`'s `Repeater` consumes, and `z: index` then means
"downstream draws on top".

A **Merge** does not break that — its two subtrees simply land one after the other,
background arm first, because port order is compositing order. A **Transform** does not
break it either, and that is the less obvious half: because it is affine and pivoted in
canvas coordinates, transforming each member of a group individually is the same picture
as transforming the group, so the list stays **flat** and each entry just records which
transforms enclose it.

→ [ADR-0001](../decisions/0001-graph-replaces-layer-stack.md) ·
[ADR-0013](../decisions/0013-transform-is-identity-blur-is-approximation.md)

---

## `Entry`

One draw call:

```cpp
struct Entry {
    VisualNode *node = nullptr;
    QVector<Node *> transforms;   // enclosing TransformNodes, OUTERMOST FIRST
    QVector<Node *> effects;      // enclosing Blur and MaskNodes, OUTERMOST FIRST
    QVector<int> effectDepths;    // for each effect, how many of `transforms` it is itself under
    QVector<const Node *> path;   // from the node after the Output to `node` itself
};
```

Outermost first is the order the matrices compose in and the order the shader passes
nest in.

`operator==` compares all **but `path`**. That is deliberate: re-plugging a transform
or a blur must rebuild the list even though the set of nodes drawn has not changed.
Without it, dropping a blur out of the chain would leave the canvas blurred.

`path` is left out of it. A Merge put in between draws the same picture, and the canvas must not be
rebuilt for that; the editor has to hear of it all the same, which is what `revision` is for
([below](#what-a-node-stands-for)).

Two separate stacks rather than one mixed list, "because the two are consumed by
different parts of `LayerFrame`". Blurs and masks do share one, because blurring what has been cut out and
cutting out what has been blurred are two pictures.

**`effectDepths`** is what is left of the order between the two stacks. `LayerFrame` applies all the
transforms at once, outside the effects. A mask has to know which of them are really inside it, because
those move the picture and not the mask.
→ [ADR-0034](../decisions/0034-a-mask-cuts-each-layer-with-a-picture-of-its-own.md)

---

## `flatten` — the algorithm

```cpp
static void flatten(Node *n, QVector<Entry> &out, QVector<const Node*> &onPath,
                    QVector<Node*> &stack, QVector<Node*> &effects);
```

`RenderList.cpp:73-129`, step by step:

1. **`n == nullptr`** → return. An unconnected input is simply nothing to draw.
2. **`onPath.contains(n)`** → `qWarning("cycle in the visual chain at node %d")`, return.
   Contributes nothing; does not crash.
3. **`out.size() >= kMaxDrawCalls` (256)** → return. Pathological-graph guard.
4. `onPath.append(n)`.
5. **If `n` is a `TransformNode`** → push onto `stack` — *before* descending, so
   everything upstream inherits it.
6. **If `n` is a `BlurNode`, or a `MaskNode` with something on its `mask` port** → push onto `effects`,
   same shape. A mask with nothing to cut with is passed over, and costs nothing.
7. **For each input port in index order**, if `ports[port].stacked`, recurse into
   `n->input(port)`.
8. Pop whichever stack was pushed.
9. **If `n` is a `VisualNode`** → `out.append(Entry{n, stack, effects, effectDepths, onPath})`, **by copy**, and
   *after* the pops — so a node does not record itself. `effectDepths` is counted off `onPath`, which has the
   two kinds in the order they enclose each other.
10. `onPath.removeLast()`.

Because the append happens **after** recursion, children land in `out` before the node
that consumes them: **index 0 is the bottom of the stack.** Because ports are walked in
index order, `merge.background` (index 0) lands before `merge.foreground` (index 1).

### The four properties worth knowing

| Property | Consequence |
|---|---|
| **Only `stacked` inputs are followed** | Audio ports are skipped, and so is a mask's `mask` port. This is the line that stops a mask from being drawn as a layer *as well as* cut with. |
| **Port order is compositing order** | Input 0 ends up furthest back. |
| **A shared upstream subgraph is drawn TWICE, on purpose** | `onPath` is the **way down to here**, not everything visited — it breaks cycles without deduplicating legitimate reuse, and the two paths can carry different transforms. |
| **Only `VisualNode`s are appended** | Merge, Transform, Blur, Mask and the Output itself organise the list without ever appearing in it. |

### Why the cycle guard is not redundant

`NodeGraph::canLink` already refuses cycles. But a hand-edited or corrupt file never goes
through `canLink`, and unguarded recursion on A→B→A is a **hard crash** rather than a bad
picture. → [ADR-0008](../decisions/0008-two-independent-cycle-guards.md)

---

## `rebuild` and the two guards

`RenderList.cpp:205-264`:

1. Fresh `next`, `onPath`, `stack`, `effects`.
2. Seed from **`output->input(0)`**, not from the Output itself — "it is not a
   `VisualNode`, so it would not be appended anyway, but starting inside the chain makes
   that independent of the class hierarchy".
3. **`if (next == m_entries)` there is no reset**, only a new `revision` if a path changed. Adding an unrelated node off to the side changes
   the topology but not the draw order, and must not churn the canvas.
4. Otherwise `beginResetModel` / assign / `endResetModel`. "A chain reorder is not
   expressible as a row move, and topology changes are user-paced, so a full reset is both
   correct and cheap enough."

**`rebuild` is called on `NodeGraph::topologyChanged` and nothing else** (`NodeGraph::rebuildLists`, which
does the lists of the masks before the two that are drawn from: a canvas that takes in a new list asks
the masks in it for theirs on the spot). A property
edit or a 60 Hz drag must never reach it.
→ [ADR-0006](../decisions/0006-topology-vs-graph-changed.md)

---

## Why a model rather than a list property

From `RenderList.h:44-49`:

> "A QAbstractListModel rather than a QVariantList property: a list property would make
> the Repeater destroy and recreate every delegate on any topology change, and would
> force the delegate off the `layerObject` role onto `modelData`."

| Role | roleName | Value |
|---|---|---|
| `LayerRole` | **`layerObject`** | the `VisualNode*` |
| `TransformsRole` | `layerTransforms` | `QVariantList` of enclosing transforms |
| `EffectsRole` | `layerEffects` | `QVariantList` of enclosing blurs and masks |
| `EffectDepthsRole` | `layerEffectDepths` | `QVector<int>`, one for each of those |

> The role is `layerObject`, **never `layer`** — `QQuickItem::layer` is `FINAL` and a
> delegate cannot shadow it. This is a hard error, not a style choice. See
> [qt-quirks](qt-quirks.md).

`nodes()` is a projection returning just the nodes in order — most callers, and every
ordering test, care about what is drawn rather than what encloses it.

---

## What a node stands for

`rowsOf(nodeId)` answers what somebody means who points at a card:

| Node | Rows |
|---|---|
| Whatever draws | Its own: usually one, two if it is used twice. What runs *through* it is drawn under it, and is no part of it |
| Merge, Transform, Blur, Mask | Every row with it in its `path` |
| What a mask cuts with | None. It is not drawn |
| Separator | Every spectrum that hears through it, and whatever has a setting linked to it |
| Output, Audio | All of them |

It counts hidden rows too; the editor leaves those out where they should not count. **`revision`**
goes up whenever an answer may have changed, a link to audio included, because a method call alone
is not something a QML binding can follow.

`looseList` is a second list, `Scope::Loose`: what would be drawn if every loose end were connected.
Nothing but the cards of nodes that are not in the finished picture is made from it, and what is plugged
into a `mask` port is one of those: that port is not `stacked`.

**`Scope::Matte`** is the third kind: what is plugged into the `mask` port of one `MaskNode`, which owns the list
(`MaskNode::matte`). The canvas draws the mask from it. **`cutsWith(node)`** says whether a node is in a list in
that way, also through a mask in a mask, so that the editor does not show its card as unused.

→ [ADR-0028](../decisions/0028-an-elements-picture-is-a-copy.md)

---

## A worked example

`examples/arc-bars.krv` — 12 nodes, 9 edges:

```
ids present: 1 2 3 4 5 6 7 _ 9 10 11 12 13      ← id 8 is absent
             ^ output       ^ (deleted; never reissued)

edges: 2→3.audio     3→5.audio
       4→13.background   5→13.foreground   13→1.visual
       7→5.visual
       7→6.foreground    9→10.foreground   5→11.visual
```

The flatten starts at `output.input(0)` = node **13** (a Merge):

| Step | Node | Action |
|---|---|---|
| 1 | 13 `merge` | port 0 `background` → node 4 |
| 2 | 4 `background` | no inputs → **append Background(4)** |
| 3 | 13 | port 1 `foreground` → node 5 |
| 4 | 5 `spectrum` | port 0 `visual` → node 7 |
| 5 | 7 `text` | visual input empty → **append Text(7)** |
| 6 | 5 | (audio port skipped — unstacked) → **append Spectrum(5)** |

**Draw order: `[Background(4), Text(7), Spectrum(5)]`** — three draw calls out of twelve
nodes.

Nodes **6, 9, 10, 11 and 12 are orphans**: reachable in the document but not from the
Output, so they are not drawn at all. Node 12 has no edges whatsoever. Note that blur 11
*consumes* spectrum 5 but nothing consumes 11, so 11 never encloses anything on a path to
the Output — spectrum 5's `effects` stack is empty.

This one file demonstrates three things at once: **the node list is a set, not a stack**;
**orphans cost nothing**; and **ids are never reused** (id 8 is gone for good).
→ [ADR-0007](../decisions/0007-node-ids-are-never-reused.md)

---

## What QML does with it

`CanvasStage.qml:132` passes `nodeGraph.renderList` into `VisualizerCanvas.layers`. The
`Repeater` sets `z: index` so index 0 is furthest back, and a `Loader` switches on
`layerObject.typeId` to a component for each type that draws, with `default: return null`, because only visual nodes reach a render list at
all.

`LayerFrame` folds `layerTransforms` into one `Matrix4x4` (outermost first) and feeds
`layerEffects` to a recursive `EffectChain`. See
[3 · rendering](../3-components/rendering.md).

---

## Tests that pin this

| Test | Protects |
|---|---|
| `renderListFollowsTheVisualChain` | order comes from edges, not array position (the fixture is built in a non-draw order) |
| `renderListSkipsUnreachableNodes` | orphans stay out; unplugging Output empties the list |
| `renderListDrawsASharedSubgraphTwice` | a diamond yields two entries of the same node |
| `renderListIgnoresPropertyChanges` | four property writes → 0 `topologyChanged`, 0 `modelReset` |
| `mergeDrawsItsBackgroundArmFirst` | swapping the two edges flips the order |
| `transformsAccumulateOutermostFirst` | nesting order; a sibling arm's stack stays empty |
| `blursAccumulateOutermostFirst` | nesting order, **and** exactly one `modelReset` on a rewire that changes no drawn node |
| `organizingNodesNeverAppearInTheRenderList` | merge/transform/blur/mask/output are not `VisualNode`s; stacks follow the recursion, not the immediate parent |
| `whatAMaskCutsWithIsNotDrawn` | what is on a `mask` port is in the mask's list and in no other; an empty port leaves the mask out |
| `aMaskKnowsWhichTransformsItIsUnder` | `effectDepths`, and that moving a mask past a Transform is a `modelReset` |
| `aMaskCanBeCutOutByAMask` | a mask in a mask, and `cutsWith` through both |
| `flattenSurvivesACycleBuiltByHand` | the guard, and that the walk restores its scratch state |
| `aNodeStandsForWhatFeedsIntoIt`, `aDrawingNodeStandsForItselfAlone`, `aNodeDrawnTwiceHasTwoRows`, `aSeparatorStandsForWhatItMoves` | `rowsOf` |
| `anInsertedMergeChangesPathsWithoutAReset` | `revision` without a `modelReset` |
| `whatIsNotConnectedIsInTheLooseList` | `looseList` |

---

## See also

- [graph-rules](graph-rules.md) — `stacked`, port order, the cycle guards
- [3 · rendering](../3-components/rendering.md) — what happens to an `Entry` on screen
- [ADR-0034](../decisions/0034-a-mask-cuts-each-layer-with-a-picture-of-its-own.md) — masks, and their own lists
- [ADR-0013](../decisions/0013-transform-is-identity-blur-is-approximation.md) — the one place "enclosing stack" ≠ "enclosing the group"
