# Guide · Add a node type

**Derived from** the commits that actually added nodes: `a64456e` (merge, transform,
image) and `41e1796` (blur). Every file below appears in one of those diffs.

Read [4 · node-reference](../4-code/node-reference.md) and
[4 · graph-rules](../4-code/graph-rules.md) first.

---

## Decide what kind of node it is

This determines most of the steps:

| Kind | Base class | `visual` flag | Enters the draw list | Examples |
|---|---|---|---|---|
| **Draws something** | `VisualNode` | `true` | yes | spectrum, background, text, lyrics, particles, image |
| **Organises the graph** | `Node` | `false` | **no** | merge, transform, blur, mask, output |
| **Produces band data** | `AudioSourceNode` | `false` | no | audio, separator |

An organising node that *encloses* a subgraph (like transform, blur and mask) needs extra work in
`RenderList` — see step 5.

> **`NodeTypeSpec::visual` must agree with the class hierarchy.** `isVisual()` reads the
> flag, but `flatten` branches on `qobject_cast<VisualNode*>`. Nothing enforces agreement,
> and a mismatch means a node that is either never drawn or drawn without a delegate.

---

## The checklist

### 1 · `src/document/Node.h` — declare the class

Subclass the right base. Declare each setting as:

```cpp
Q_PROPERTY(qreal amount MEMBER m_amount NOTIFY changed)
```

`MEMBER` plus the shared `changed()` signal is what makes serialization and QML binding
free — [ADR-0020](../decisions/0020-member-properties-and-meta-walk.md). Override
`typeId()` to return your string literal.

**Write the header comment now, not later.** This is where the *why* lives; the docs link
here rather than duplicating it. Look at `TransformNode`'s and `BlurNode`'s headers for the
standard — they state what the node does, what it costs, and what it deliberately cannot
do.

### 2 · `src/document/Node.cpp` — constructor

Set the `tr()` display name and any default overrides (e.g. `SpectrumNode` sets
`m_sizeH = 0.5`). Audio sources also implement `analysisParams()` and `applyFrame()`.

### 3 · `src/document/NodePorts.cpp` — the table row

```cpp
{ QStringLiteral("mytype"),
  { visualIn() },              // inputs, IN INDEX ORDER — index order is compositing order
  true,                        // hasOutput
  PortKind::Visual,            // outputKind
  false,                       // essential
  true },                      // visual
```

Use the `visualIn()` / `audioIn()` helpers. Port **names** are serialized, so choose them
carefully — [ADR-0004](../decisions/0004-connections-keyed-by-port-name.md). Mark an input
`required` only if the node is useless without it —
[ADR-0009](../decisions/0009-required-marks-data-dependencies.md).

### 4 · `src/document/NodeGraph.cpp` — the factory

One branch in `createNode()`. There is no fallback: an unknown type returns `nullptr`.

### 5 · `src/document/RenderList.{h,cpp}` — only for enclosing nodes

**Skip this unless your node wraps a subgraph.** Transform and blur each needed a stack in
`Entry`, pushed before descending and popped after, plus a member in `operator==` so
re-plugging rebuilds the list. Both commits touched the header as well as the `.cpp`.

Read [4 · render-list](../4-code/render-list.md) and
[ADR-0013](../decisions/0013-transform-is-identity-blur-is-approximation.md) before adding
another — the flat-list argument only holds for operations that distribute over a group. A new
effect that works on one layer's texture goes on the stack of the blurs, as Mask does, and into
`EffectChain`.

### 6 · `gui/canvas/XLayerView.qml` — only if it draws

Build on `LayerFrame`. Remember **`frame.width`/`frame.height` are the canvas**, not the
layer box, and all geometry arrives normalized 0..1 —
[ADR-0019](../decisions/0019-normalized-geometry.md).

**Read every decimal setting as `layerData.live.x`**, not `layerData.x`, so that it moves
when it is linked to the music. `everyDrivableSettingIsReadLive` in `tst_canvas` checks.

**Do not import `krave` or touch a context property here.** `gui/canvas/` is
deliberately self-contained so `ExportController` can instantiate `VisualizerCanvas.qml`
standalone.

### 7 · `gui/canvas/VisualizerCanvas.qml` — dispatch

A `case` in the `typeId` switch plus a `Component`. Only needed if the node draws.

### 8 · `gui/canvas/LayerFrame.qml` — only for enclosing nodes

Both node-adding commits touched this. An enclosing node needs its stack consumed here —
transforms fold into `composedMatrix()`, effects feed the `EffectChain` and rebind
`contentHost`.

### 9 · Inspector

Without one, the node already gets the shared rows: its name, and placement and compositing
if it draws. Write a file when it has settings of its own.

Create `gui/inspectors/XInspector.qml`:

```qml
import QtQuick
import Quilt.Controls

LayerInspector {          // it draws. NodeInspector if it does not.
    id: root

    Section {
        title: qsTr("Effect")
        key: "mytype.effect"      // remembers whether the section is folded

        NumberRow {
            node: root.node; name: "amount"
            label: qsTr("Amount"); info: qsTr("One line explaining it.")
            from: 0; to: 1
        }
    }
}
```

Then add **one line** to the `inspectors` table in `PropertyPanel.qml`:

```qml
mytype: "XInspector",
```

The rows are in [4 · qml-kit](../4-code/qml-kit.md#property-rows--inspectorsrowqml). Use `visible:` for
rows that depend on a switch. Give every row a one-line `info`; reserve `details` for
genuinely subtle ones.

If your node is not a `VisualNode` but still needs placement, carry your own rows for it the
way `TransformInspector` and `BlurInspector` do.

### 10 · `gui/CMakeLists.txt` — **the step everybody misses**

Add every new `.qml` to its list, or to the one in `gui/canvas/CMakeLists.txt` for a layer view. **There is no glob.** Omitting it is the single
easiest way to break this build, and the error is not obvious.

New shaders go in the `qt_add_shaders` block — see
[add-a-shader-effect](add-a-shader-effect.md).

### 11 · `gui/graph/NodeTypes.qml` — presentation

Add `{typeId, title, label, icon, hint}`. `icon` names a glyph: one of Quilt's, or a path you
add to `gui/theme/Glyphs.js`. This file is **presentation only** — ports and creatability live in the C++ table
([ADR-0003](../decisions/0003-port-table-in-cpp.md)) — and
`tst_ui::everyPropertyHasARow` fails if the type has no entry.

### 12 · `tests/tst_graph.cpp`

Extend the **exact type-set assertion** in `portTableCoversEveryNodeType`. It is spelled
out rather than derived, deliberately: "so adding or dropping a type is a deliberate edit
to this list."

Add cases for any new structural behaviour. `blursAccumulateOutermostFirst` is the model
for an enclosing node.

### 13 · `tests/tst_project.cpp`

Add a round-trip case pushing **every** new property off its default, so a missed field
cannot pass by luck. Compare via the meta-walk, as the existing cases do, so later
additions are covered automatically.

### 14 · Documentation

- [4 · node-reference](../4-code/node-reference.md) — a section for the type
- [4 · graph-rules](../4-code/graph-rules.md) — a row in the port grid
- A new [ADR](../decisions/README.md) if the node embodies a decision that spans files

### 15 · `tests/tst_ui.cpp`

Nothing to add. It walks the port table, so the new type is covered already: that it has an
entry in `NodeTypes.qml`, that its inspector loads without a QML warning, that **every
writable property has a row**, and that each row edits the node and can be reset.

---

## Also worth doing

- **An example project.** Both commits updated
  what is now `examples/arc-bars.krv`. `everyExampleProjectLoads` then covers it.

---

## Build and check

```bash
./scripts/build.sh --test
./scripts/build.sh --run
```

Then, in the app: add the node from the menu, wire it up, edit every property, save,
reopen, and confirm nothing reset. That last step is what catches a missing `MEMBER`.

> `console.log` prints nothing in this Qt build. Debug QML through a visible side effect.

---

## See also

- [add-a-node-property](add-a-node-property.md) — the much shorter path
- [4 · qt-quirks](../4-code/qt-quirks.md) — read before writing QML
- [testing-and-debugging](testing-and-debugging.md)
