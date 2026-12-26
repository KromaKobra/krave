# 3 · The editor UI

**Sources:** `gui/Main.qml`, `gui/shell/*.qml`, `gui/panels/*.qml`, `gui/inspectors/*.qml`, `gui/graph/*.qml`, `gui/controls/*.qml`

The windows: what instantiates what, and how the node editor works. Every control and the
docking are [Quilt](https://github.com/KromaKobra/quilt)'s
→ [ADR-0023](../decisions/0023-the-editor-is-built-on-quilt.md).

---

## The component tree

```
ApplicationWindow (Main.qml, frameless)
├── EditorTitleBar            menus · project name + unsaved dot · decode progress ·
│                             ffmpeg-missing warning · Import · Export
├── NoticeBar                 sessionWarning — a moved track, reported quietly
├── DockArea                  four DockPanels; layout saved between launches
│   ├── graph       NodeGraphPanel   GraphCanvas + bar (add · arrange · reset view)
│   │                 └── GraphCanvas   grid · edges · dashed lines · rubber band · NodeCard × n
│   ├── canvas      CanvasStage      zoom control · Flickable → letterboxed frame
│   │                 ├── VisualizerCanvas  ← the render list
│   │                 ├── guides            thirds + title-safe box (editor overlay only)
│   │                 ├── maskGuide         the selected blur node's circle
│   │                 └── fpsMeter
│   ├── properties  PropertyPanel    header + one inspector
│   └── timeline    TimelinePanel    transport · ruler · waveform + playhead · scrub area
└── Commands · CommandShortcuts · 3 FileDialogs · ExportDialog · UnsavedDialog · error dialog

PanelWindow                   one per popped-out panel: title bar + CommandShortcuts
```

**Actions live in one list.** `shell/Commands.qml` holds everything the user can do. The
menus, the buttons and the keyboard all trigger the same `Command`, and share its `enabled`.
What a command needs from the window — a dialog, the graph's view — it asks for with a
signal, which `Main.qml` or the panel concerned answers.

**Leaving a project goes through one place.** New, Open and Quit send
`leaveRequested(then)`, and closing the window comes to the same `leave()` in `Main.qml`. It runs
`then` at once if everything is saved, and otherwise after `UnsavedDialog` has been answered.
Saving first means `then` waits until the file is written, and never runs if that fails.

**A panel is never rebuilt.** Docking, tabbing, popping out and closing only move it to
another parent, so the canvas keeps its scene and the graph its pan position. The canvas is
the one panel that cannot be closed, only popped out.

Composition guides are drawn **outside** the canvas item, so they never reach an exported
frame.

---

## How C++ reaches QML

**Nine context properties, set in `EditorContext::install`. That is the only mechanism** — no
`QML_ELEMENT`, no `qmlRegisterType`, no C++ singleton anywhere.

`audioEngine` · `nodeGraph` · `spectrumEngine` · `project` · `history` · `exportController` ·
`ffmpegAvailable` · `ffmpegPath` · `sessionWarning`

Two model role sets:

| Model | Roles |
|---|---|
| `nodeGraph` | `nodeObject`, `name`, `typeId`, `layerVisible` |
| `nodeGraph.renderList` | `layerObject`, `layerTransforms`, `layerEffects` |

The four singletons (`Appearance`, `Fonts`, `NodeTypes`, `GraphLayout`) are **QML files**
registered through CMake, not C++ types → [4 · qml-kit](../4-code/qml-kit.md).

---

## The property panel

### One inspector at a time

`PropertyPanel` loads the inspector for the selected node's type. Selecting another node
**of the same type** keeps it and only swaps `node`, which also keeps the scroll position.

The node and the file are **assigned in one step** (`show()`), not bound. Bound separately, a
text inspector would for a moment be pointed at a blur, and every row in it would read a
property that is not there.

### Three levels

| Base | Adds | Used by |
|---|---|---|
| `NodeInspector` | the name | output, audio, merge as it is; separator, transform, blur extend it |
| `LayerInspector` | visibility, opacity, blend mode, placement | spectrum, text, background, image |

A type with no file of its own gets `LayerInspector` if it has a `posX` and `NodeInspector`
if not, so a new node is editable before anyone writes an inspector for it.

> That check is **duck-typed**. Give a non-visual node a `posX` and it grows a placement
> section it cannot use.

`TransformInspector` and `BlurInspector` carry their **own** placement rows, since those
nodes are not `VisualNode`s. Merge has only a name — its compositing *is* its port order.

`tst_ui::everyPropertyHasARow` walks every node type and fails if a writable property has no
row, or a row names a property that does not exist.

Adding an inspector: see
[guides/add-a-node-type](../guides/add-a-node-type.md).

---

## The node editor

### Coordinate frames

`viewport` (clips, owns pan) → `content`, a **zero-sized `Item`** that is a coordinate
frame rather than a box. `content.x/y` are assigned imperatively by the pan handler and
never bound.

Helpers: `toGraph(x,y)`, `fromGraph(x,y)`, `viewportCentreInGraph()` — the last is where a
new node is placed.

> **Adding zoom** would be `content.scale` + `transformOrigin: TopLeft` + a division in
> those two helpers, and nothing else.

### Event routing is z-order, not hit testing

- `panArea` sits below `content` and accepts `Left | Middle`.
- `NodeCard`'s drag area and `PortDot`'s area accept **`Left` only**.

So a middle press *anywhere* — including over a card — falls through and pans. A left
press that reaches `panArea` means empty space, so it clears the selection. No special
cases.

### Dragging a node

`NodeCard.x/y` are **bindings** to `node.graphX/graphY`. `drag.target` is deliberately not
used — it assigns `card.x` directly and permanently destroys that binding.

```
onPressed          select; history.begin(card); grab = mapToItem(canvas.content, …)   ← handler: mapToItem is fine
onPositionChanged  node.graphX = startX + (p.x - grab.x)
onReleased         canvas.snapToGrid(node); history.end(card)     ← snap on release only
```

`begin` and `end` make the whole drag one undo → [4 · graph-rules § Undo](../4-code/graph-rules.md#undo).

The arithmetic is correct even though the card moves under the cursor: the card moved by
*d*, so `mouse.x` dropped by *d* while `card.x` rose by *d*.

The drag area is inset top and bottom by `portRadius × 2` so it does not eat the port dots
straddling the card edges.

### Drag-to-connect

In-flight link state lives on the **canvas**, not on the dot that started it, so every
other dot can read it: `linking`, `linkFromId`, `linkKind`, `linkStart`, `linkEnd`,
`linkTarget`.

| Gesture | Result |
|---|---|
| Press an **output** | `beginLink(nodeId, kind, at)` |
| Press a **connected input** | Reads `node.sourceId(port)`, takes the kind from the **source's output** (so dragging off a mask input still offers visual targets), then `unlink` + `beginLink`. One gesture gives both "move this connection" and "delete it" |
| Drag | `hitTestInput(...)`; `linkEnd` **snaps to the target's centre**, so the drop is confirmed before the button comes up. The rubber band switches from dashed to solid |
| Release | `nodeGraph.canLink(...)` then `link(...)` — **C++ is authoritative**, and it is what catches cycles |

**Highlighting costs zero hit testing.** Each dot independently computes `compatible`
(`linking && !isOutput && port.accepts.indexOf(linkKind) >= 0 && nodeId !== linkFromId`)
and `dimmed`, then swells or fades with a `Behavior`.

`starved` marks a **`required`** input that is unconnected while not linking, drawn as a
dashed amber ring. Required rather than merely unconnected, or nearly every graph would
carry a warning and people would learn to ignore it.
→ [ADR-0009](../decisions/0009-required-marks-data-dependencies.md)

**Shape says direction, colour says type:** inputs are circles, the output is a rounded
square; colour is always `Appearance.colors.portColor(kind)`. The visible dot is 10 px; the hit area
is 20×20.

### Edge geometry

A `Shape` + one `PathCubic`:

```
p1  = GraphLayout.outputPos(fromNode)
p2  = GraphLayout.inputPos(toNode, portIndex, portCount)
bow = max(28, abs(p2.y - p1.y) × 0.4)
c1  = (p1.x, p1.y + bow)      c2 = (p2.x, p2.y - bow)
```

Control points are **purely vertical** because the graph flows top-to-bottom: the curve
leaves an output downward and enters an input downward, so two edges arriving at
neighbouring ports stay visually separate.

**Every endpoint is plain arithmetic over `graphX`/`graphY`** — never `mapToItem`, which
is not binding-reactive and would leave edges correct on first paint and silently frozen
afterwards. That constraint is the entire reason `GraphLayout.qml` exists.
→ [4 · qt-quirks](../4-code/qt-quirks.md)

The edge `Repeater` binds to `nodeGraph.connections`, whose `NOTIFY` is
`topologyChanged` **only** — so delegates rebuild on a rewire and never on a drag.

### Dashed lines

A `DriveLine` joins an audio source to a node whose settings it moves. One line per pair of
nodes, from `nodeGraph.driveLines`, whatever the number of settings; its label names the first
two and counts the rest, and clicking it selects the node being moved.

It runs between the **sides** of the cards, because it ends at a setting and not at a port.
Same rule as above: arithmetic over `graphX`/`graphY`, in `GraphLayout`. The `NOTIFY` is
`drivesChanged`, which editing a link does not send, so a line is not rebuilt under a slider.
→ [4 · graph-rules § Drives](../4-code/graph-rules.md#drives)

---

## The timeline

Transport, a time ruler, a draggable playhead and a waveform. Scrubbing seeks audio and
visuals together.

The waveform is drawn **twice**: a neutral copy, and an accent copy clipped at the
playhead. So advancing the cursor costs **no repaint at all** — the `Canvas` repaints only
on track change or resize.

---

## The canvas stage

Letterboxes the project's aspect ratio and toggles between Fit and 100%. The selected blur
node's mask circle is reproduced as an editor guide in QML, mirroring the shader's aspect
correction.

During an export the graph, properties and timeline panels are all **disabled**, on top of
the export dialog being modal, and so are the commands that would change the document. The
dialog only covers its own window, and a popped-out panel is in another. Two live scene
graphs iterate one `RenderList`, and a topology change would `beginResetModel` a model two
`Repeater`s are walking. Pinned by `tst_ui::poppedOutPanelsAreLockedDuringAnExport`, which
needs a real display and skips without one.

---

## Shortcuts

`Space` play/pause · `Ctrl+N/O/S/Shift+S` document · `Ctrl+I` import · `Ctrl+E` export ·
`Ctrl+Q` quit · `F2` rename · `Del` delete selected.

They are **window** shortcuts, one set per window, so Qt holds them back while a modal
dialog is open. They also beat the focused item, so `Space`, `Delete` and `F2` stand down
while a field is being typed into (`CommandShortcuts.typing`). A press in the graph takes the
keyboard out of a field again.

---

## See also

- [4 · qml-kit](../4-code/qml-kit.md) — the theme, the property rows and the singletons
- [4 · qt-quirks](../4-code/qt-quirks.md) — read before editing any QML
- [4 · graph-rules](../4-code/graph-rules.md) — what `canLink` actually checks
