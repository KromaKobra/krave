# 3 · The editor UI

**Sources:** `gui/Main.qml`, `gui/shell/*.qml`, `gui/panels/*.qml`, `gui/inspectors/*.qml`, `gui/graph/*.qml`, `gui/stage/*.qml`, `gui/controls/*.qml`, `src/engine/ElementPictures.*`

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
│   ├── graph       NodeGraphPanel   GraphCanvas + bar (add · look · arrange · fit) + GraphMenu
│   │                 └── GraphCanvas   GraphGrid · pipes · dashed lines · rubber band · NodeCard × n ·
│   │                                   the box · OverviewMap · one tooltip for all of them
│   ├── canvas      CanvasStage      zoom control · Flickable → letterboxed frame
│   │                 ├── VisualizerCanvas  ← the render list
│   │                 ├── CanvasMarks       the fade while pointing · an outline for what is selected
│   │                 ├── guides            thirds + title-safe box (editor overlay only)
│   │                 ├── maskGuide         the selected blur node's circle
│   │                 ├── CanvasCaption     size, selection, the names under the last click
│   │                 ├── ElementPicker · PictureTaker   nothing to see: they copy and read back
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
another parent, so the canvas keeps its scene and the graph its view. The canvas is
the one panel that cannot be closed, only popped out.

Composition guides are drawn **outside** the canvas item, so they never reach an exported
frame.

---

## How C++ reaches QML

**Ten context properties, set in `EditorContext::install`. That is the only mechanism** — no
`QML_ELEMENT`, no `qmlRegisterType`, no C++ singleton anywhere.

`audioEngine` · `nodeGraph` · `spectrumEngine` · `project` · `history` · `elementPictures` · `exportController` ·
`ffmpegAvailable` · `ffmpegPath` · `sessionWarning`

Two model role sets:

| Model | Roles |
|---|---|
| `nodeGraph` | `nodeObject`, `name`, `typeId`, `layerVisible` |
| `nodeGraph.renderList` | `layerObject`, `layerTransforms`, `layerEffects` |

The five singletons (`Appearance`, `Fonts`, `NodeTypes`, `GraphLayout`, `GraphSettings`) are **QML files**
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
| `NodeInspector` | the name | output, merge as it is; audio, separator, transform, blur, mask extend it |
| `LayerInspector` | visibility, opacity, blend mode, placement | spectrum, text, background, image |

`LyricsInspector` and `ParticlesInspector` are `NodeInspector`s with the sections of a `LayerInspector` at
their end. Without words the one draws nothing, so the words come first; the other nearly always fills the
canvas, so its styles do.

A type with no file of its own gets `LayerInspector` if it has a `posX` and `NodeInspector`
if not, so a new node is editable before anyone writes an inspector for it.

> That check is **duck-typed**. Give a non-visual node a `posX` and it grows a placement
> section it cannot use.

### Fonts

`systemFonts` (`src/engine/SystemFonts.*`) says which families are installed, which weights each has, and
what is drawn for one that is not there. `FontRows` shows them. Each name in the list is in its own font,
which Quilt 1.2.0's `ComboBox` does with an option's `font`; an older one leaves that out and shows the
names alike. A family that cannot write its own name, such as one of symbols, has no `font`.

### Placement without a layer

`TransformInspector` and `BlurInspector` carry their **own** placement rows, since those
nodes are not `VisualNode`s. Merge has only a name — its compositing *is* its port order.

`tst_ui::everyPropertyHasARow` walks every node type and fails if a writable property has no
row, or a row names a property that does not exist.

Adding an inspector: see
[guides/add-a-node-type](../guides/add-a-node-type.md).

---

## The node editor

### Three kinds of coordinates

| | Is | Where |
|---|---|---|
| **Saved** | `graphX` / `graphY`, what the project holds | `Node` |
| **Layout** | Pixels at 100% zoom, for one look | `GraphLayout`, everything inside `content` |
| **Screen** | Layout, scaled by `zoom` and moved by `content.x/y` | `GraphCanvas` |

A **look** is a card size and the distance between two cards. There are three: only names, small
pictures and big ones. Each draws the same saved positions closer together or further apart, and none
ever writes one back → [ADR-0029](../decisions/0029-the-look-belongs-to-the-computer.md):

```
layout x = (graphX - 40) × look.column / 224
layout y = (graphY - 40) × look.row / 150
```

224, 150 and 40 are Arrange's own numbers. The grid's steps, `stepX` and `stepY` of a look, divide its
column and row, so an arranged graph sits on the background's lines in every look. Cards snap to the
same lines. A step to the side is a little more than half a card.

`content` is a **zero-sized `Item`**, a coordinate frame rather than a box. The view, `zoom` and
`content.x/y`, is assigned by handlers, never bound and never saved.

**What has to stay the same size on screen is divided by the zoom**: the thickness of pipes, the
selection ring, how far a port reaches, and the smallest size of a name.

### The view

| Gesture | Function |
|---|---|
| Ctrl+scroll | `zoomAt(to, x, y)`: what is under the pointer stays under it. 20% to 250% |
| Scroll, Shift+scroll, trackpad | `pan(dx, dy)` |
| Middle-drag | `pan`, from on top of a card too |
| `F` | `fit()`: all of it, never past 125% |
| `1` | `zoomToFull()` |
| The overview map | `centreOn(x, y)` |

`fit()` also runs when a project opens, and again at every resize **until the view is moved by
hand** (`viewMoved`). The panels are still settling when a project opens.

`extent`, the box around every card, is measured once per turn of the event loop. The map, and
whether to show it, follow from it.

### Event routing is z-order, not hit testing

- `panArea` sits below `content` and accepts every button, and the wheel.
- `NodeCard`'s drag area and `PortDot`'s area accept **`Left` only**, and a second area on the
  card takes the right button and does nothing with it.
- The ports lie over the card's drag area.

So a middle press *anywhere*, including over a card, falls through and pans. A left press that
reaches `panArea` means empty space, and a right press that does is about the background. No
special cases.

### Pictures on the cards

Each shows the node's part of the finished picture, close up; a card of a sound node shows the range
it hears instead. → [ADR-0028](../decisions/0028-an-elements-picture-is-a-copy.md)

```
CardPicture    in view → elementPictures.want(id, true)
PictureTaker   elementPictures.cells() → one ShaderEffectSource each, in one sheet → grabToImage
               → elementPictures.store(image, cells, ticket, playing)
ElementPictures  which cards look different now → revision
CardPicture    Image { source: elementPictures.sourceOf(id) }   put together on the image thread
```

- **Only cards in view ask**, and with none asking nothing is copied.
- 150 ms after an edit, and twice a second while playing. After that until two in a row are the same,
  because the bars sink for a while.
- A sheet arrives a frame or two after it was asked for. **`ticket`** says whether the rows still mean
  the same.
- While playing, a card zooms out at once and in only when most of it has become empty
  (`pictures::steadyBox`), or it would breathe with the music.
- A node that is hidden or connected to nothing has a dimmed picture. What a mask cuts with is not in the
  finished picture either, but it has a part in it, and is not dimmed (`RenderList::cutsWith`).

### Selecting

`NodeGraph` holds the selection → [4 · graph-rules § Selection](../4-code/graph-rules.md#selection).
The canvas turns `selectedIds` into a map, `selection`, which every card, pipe and map block looks
itself up in.

**While a box is being drawn, `selection` is what the box touches.** The graph is told once, when
it is let go. Until then the settings on show would be built and thrown away for every card the
box runs over.

A press on a card that is selected already waits: it may be the start of moving them all. What it
does as a click (`onClick`) happens on release.

### Dragging nodes

`NodeCard.x/y` are **bindings** to `node.graphX/graphY`. `drag.target` is deliberately not
used — it assigns `card.x` directly and permanently destroys that binding.

```
onPressed          select; history.begin(card); grab = mapToItem(canvas.content, …)   ← handler: mapToItem is fine
onPositionChanged  after 4 px on screen: canvas.beginMove(id), then canvas.moveBy(p - grab)
onReleased         canvas.endMove(); history.end(card)            ← snap on release only
```

`moveBy` adds the same distance to each node's **saved** position, so nothing between them is
rounded. `endMove` puts the one that is held on the grid and sends the others the same way.

`begin` and `end` make the whole drag one undo → [4 · graph-rules § Undo](../4-code/graph-rules.md#undo).

The arithmetic is correct even though the card moves under the cursor: the card moved by
*d*, so `mouse.x` dropped by *d* while `card.x` rose by *d*.

What is being moved is held by the canvas, as ids. A node can be deleted or undone away with the
button still down; its card then ends the gesture on its way out.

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
amber ring. Required rather than merely unconnected, or nearly every graph would
carry a warning and people would learn to ignore it.
→ [ADR-0009](../decisions/0009-required-marks-data-dependencies.md)

**Shape says direction, colour says type:** inputs are circles, the output is a rounded
square; colour is always `Appearance.colors.portColor(kind)`. A `PortDot` is an item with **no
size** at the centre of the port; the dot and the area that takes the press are laid out around it.
That area reaches 10 px on screen to either side at any zoom, but never past halfway to the next
port or the next row, nor more than 30% into its own card: on a card six pixels high the middle is
still the card.

### Pipes

A `Shape` with the path `GraphLayout.pipePath(p1, p2, squared, look)` answers, which is one of two:

- **Curved**: a cubic whose control points are **purely vertical**, because the graph flows top to
  bottom. The pipe leaves an output downward and enters an input downward, so two pipes into
  neighbouring ports stay apart.
- **Squared**: down, across halfway, down, with rounded corners. To a node that is not below, it
  goes back up between the two cards, or past the side of both.

The pipe in hand uses the same function.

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

It is faint and has no label until either node is selected or has the pointer on it.

It runs between the **sides** of the cards, because it ends at a setting and not at a port.
Same rule as above: arithmetic over `graphX`/`graphY`, in `GraphLayout`. The `NOTIFY` is
`drivesChanged`, which editing a link does not send, so a line is not rebuilt under a slider.
→ [4 · graph-rules § Drives](../4-code/graph-rules.md#drives)

### Preferences

`GraphSettings` holds what the background's menu ticks: snap to grid, squared pipes, overview map.
They are kept in `QSettings`, for every project on this computer, like the panel layout. The look is
kept there too, for each project apart.

---

## The timeline

Transport, a time ruler, a draggable playhead and a waveform. Scrubbing seeks audio and
visuals together.

The **Remix** button says at what speed the track plays, and is lit while its sound is changed in
any way. It opens the Audio node's settings, in the Properties panel like every other node's
(`Commands.remix`, key R). All times here are times in the remix.
→ [ADR-0031](../decisions/0031-a-remix-is-a-new-track.md)

The waveform is drawn **twice**: a neutral copy, and an accent copy clipped at the
playhead. So advancing the cursor costs **no repaint at all** — the `Canvas` repaints only
when the sound changes or on resize.

---

## The canvas stage

Letterboxes the project's aspect ratio. The selected blur node's mask circle is reproduced as an
editor guide in QML, mirroring the shader's aspect correction.

### Zooming in on it

| Gesture | Function in `CanvasStage` |
|---|---|
| Ctrl+scroll | `zoomAt(to, x, y)`: what is under the pointer stays under it. 10% to 800% |
| Middle-drag | `place(zoom, left, top)`, also from Fit, which it ends |
| Scroll, left-drag | The `Flickable`'s own, unless it is fitted |
| The Fit and 100% buttons | `fit()`, `zoomToFull()` |

The view is `fitted`, `zoom` and the `Flickable`'s `contentX/Y`, and like the graph's it is never saved.

**Past 100% the canvas item stays the size of the video and is scaled** (`pictureWidth`, `magnifier`).
Every blur and every copy of an element is a texture as large as that item, and at 800% of a 4K canvas
each would be 30720 px wide. So there are two kinds of pixels here: what lies in `magnifier` counts
the canvas item's, and `magnified` says how many on screen one of them is. `ElementPicker` and
the line of `ElementOutline` divide by it, to have the same slack and thickness at any zoom.

### Which node is which

All of it is made of copies of what the preview draws, and lies over the canvas
→ [ADR-0028](../decisions/0028-an-elements-picture-is-a-copy.md). What a node stands for is
`RenderList::rowsOf`, less the hidden rows.

| The user | Sees | From |
|---|---|---|
| Rests on a node for 0.2 s | Everything but its element faded | `GraphCanvas.pointedId` → `Main.qml` → `CanvasMarks` |
| Selects nodes | A line round the element of each | `nodeGraph.selectedIds` → `CanvasMarks` |
| Clicks the canvas | The front element's node selected, and the graph moved to it if it was out of view | `ElementPicker` → `CanvasStage.choose` → `GraphCanvas.reveal` |
| Clicks the same spot again | The next one down, and after the last the first | The selected node's place in `picked(ids)` |
| Points at a name in the caption | As if resting on that node | `CanvasCaption.pointedId` |

`pointedId` is 0 while a node, a pipe or a box is dragged. From one node to the next there is no wait,
and the gap between them does not bring the picture back.

**No fade** for a node whose element is nothing or everything. **No outline** for the Output and the
Audio, nor for a Merge that is selected along with all that comes into it.

**A click takes what can be seen**: 9 × 9 pixels of every element are read back, and one with nothing
within 4 px of the pointer was not hit. A drag is not a click, so zoomed in it still scrolls.

During an export the graph, properties and timeline panels are all **disabled**, on top of
the export dialog being modal, and so are the commands that would change the document. The
dialog only covers its own window, and a popped-out panel is in another. Two live scene
graphs iterate one `RenderList`, and a topology change would `beginResetModel` a model two
`Repeater`s are walking. Pinned by `tst_ui::poppedOutPanelsAreLockedDuringAnExport`, which
needs a real display and skips without one.

---

## Shortcuts

`Space` play/pause · `Ctrl+N/O/S/Shift+S` document · `Ctrl+I` import · `Ctrl+E` export ·
`Ctrl+Q` quit · `Ctrl+Z` undo · `Ctrl+Shift+Z` or `Ctrl+Y` redo · `Ctrl+C` copy the selected nodes ·
`Ctrl+V` paste them · `Ctrl+A` select all nodes ·
`F2` rename · `Del` delete selected · `F` fit the graph · `1` graph at 100%.

They are **window** shortcuts, one set per window, so Qt holds them back while a modal
dialog is open. They also beat the focused item, so the ones that are a letter or mean
something to a field (`typable`) stand down
while a field is being typed into (`CommandShortcuts.typing`). A press in the graph takes the
keyboard out of a field again.

---

## See also

- [4 · qml-kit](../4-code/qml-kit.md) — the theme, the property rows and the singletons
- [4 · qt-quirks](../4-code/qt-quirks.md) — read before editing any QML
- [4 · graph-rules](../4-code/graph-rules.md) — what `canLink` actually checks
