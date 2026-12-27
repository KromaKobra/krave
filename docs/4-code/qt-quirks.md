# 4 · Qt and QML constraints this codebase is shaped by

**Sources:** `gui/graph/GraphLayout.qml`, `gui/canvas/LayerFrame.qml`, `gui/canvas/EffectChain.qml`, `gui/graph/NodeCard.qml`, `src/document/RenderList.cpp`, `gui/stage/*.qml`, `src/engine/ElementPictures.cpp`, `src/engine/ExportController.cpp`, `src/core/SpectrumAnalyzer.cpp`

**Read this before you touch any QML in this project.** Several files here look
over-engineered until you know which Qt behaviour forced them. Every item below was
found the hard way and is commented at its call site.

---

## The ten hard constraints

### 1 · `layer` is `FINAL` on `QQuickItem`

A delegate cannot expose a model role named `layer` as a required property, and no
component can declare a property called `layer`. It is a hard error, not a style choice.

**`focus` is one too**, which matters to a `ShaderEffect`: its uniforms are its properties. Hence `sharpAt`
in `particles.vert`.

Consequences, all deliberate:
- `RenderList`'s role is **`layerObject`**, not `layer` (`RenderList.cpp:53-57`).
- `LayerFrame`'s backing property is **`layerData`** (`LayerFrame.qml:28-30`).

### 2 · `mapToItem` is not binding-reactive

QML cannot track an `x`/`y` dependency through `mapToItem`. An edge endpoint computed
that way is **correct on first paint and then silently never updates again** — no
warning, no error, just a connector that stops following its node.

This is the entire reason `GraphLayout.qml` exists as a file: every endpoint in the node
editor is plain arithmetic over `graphX`/`graphY`, which are real `NOTIFY`-ing
properties.

> **`mapToItem` is fine inside an event handler**, where it runs once instead of being
> re-evaluated. `NodeCard`'s press handler uses it legitimately.

### 3 · `drag.target` destroys the position binding

`NodeCard.x` is a **binding** to `node.graphX`. `drag.target` assigns `card.x` directly
and permanently destroys that binding: the node moves on screen, nothing reaches the
model, and it snaps back on the next re-evaluation or reload.

The codebase drags by writing the model in `onPositionChanged` instead:

```qml
onPressed:          grab = mapToItem(canvas.content, mouse.x, mouse.y)   // handler: fine
onPositionChanged:  canvas.moveBy(p.x - grab.x, p.y - grab.y)            // writes graphX, graphY
onReleased:         canvas.endMove()                                     // snap on release only
```

Snapping only on release matters too — snapping during the drag makes the node feel
notchy and the edges twitch.

### 4 · A `Loader` overwrites its item's `width` and `height`

Any size binding on the loaded item's root is silently clobbered.

So `LayerFrame`'s root **spans the whole canvas** and places the actual layer in an inner
box. This is also why `frame.width` / `frame.height` mean *the canvas*, not the layer —
which is the single most confusing thing about reading `gui/canvas/` until you know it.

It is also why `VisualizerCanvas` **assigns** `layerData`/`layerTransforms`/`layerEffects`
in `onLoaded` rather than binding them.

### 5 · `QQuickWindow::grabWindow()` returns null under a `QQuickRenderControl`

And Qt 5's `QQuickRenderControl::grab()` is gone. Export therefore renders into an
explicit `QRhiTexture` render target and reads it back, which is why the file needs
`#include <rhi/qrhi.h>` and the target links `Qt6::GuiPrivate`.
See [export-pipeline](export-pipeline.md).

### 6 · A QML file cannot instantiate itself by type name

`EffectChain` is recursive — one level per enclosing blur or mask node — so it recurses through
`Loader { source: "EffectChain.qml" }`. It loads `VisualizerCanvas.qml` the same way, to draw a mask: that
canvas has layers, and they have a chain.

### 7 · Inline components cannot see the enclosing document's ids

Hence `BlurPass.qml` exists as a separate file, `EffectChain` uses ordinary `Component`s,
and `BarLayerView`'s `FanBars` threads a `view` property in explicitly rather than
reaching outward.

### 8 · A list handed to a delegate after construction must be captured with `Qt.binding`

Copying it instead silently freezes the value (`EffectChain.qml:150-153`).

### 9 · A texture of an item leaves out the item's own transform, opacity and visibility

A `ShaderEffectSource` draws what is *inside* its `sourceItem`. Copy the wrong one and the picture is
there, in the wrong place, with no warning.

So `VisualizerCanvas.layerItem(row)` returns the `Loader`, outside of everything that places a
layer, and a layer is hidden on that same item. A hidden one can then still be copied, for its card.
→ [ADR-0028](../decisions/0028-an-elements-picture-is-a-copy.md)

### 10 · A `Repeater` rebuilds its delegates in the middle of whatever caused it

Opening a project replaces the nodes, and the cards for the new ones are made **before** the render
list has let go of the old. A signal sent from a card's `Component.onCompleted` or `onDestruction`
therefore reaches people who go on to read nodes that were just deleted, and that is a crash.

`ElementPictures::want()` notes it and tells everybody once the event loop has turned. Pinned by
`tst_pictures::nobodyIsToldWhileTheGraphIsHalfWay`.

### 11 · A child that hides inside an item that is not visible never comes back

An item that is only there to be a texture is easily hidden with `visible: false`. What is in it goes on
being drawn, until a child of it hides for a moment: that one stays hidden, with its `visible` saying
`true`. A child's `layer.effect` is not drawn at all in there.

So `LyricsLayerView` hides its letters with `hideSource` on the `ShaderEffectSource` that copies them.
Pinned by `tst_canvas::everyWayOfComingOnMovesThePicture`. `EffectChain` hides the picture a mask cuts with in the
same way, or the blur that gives it a soft edge would not be drawn (`aMaskIsDrawnAsAnyPictureIs`).

### 12 · `TextEdit.positionToRectangle` is a call, and a binding does not see a call

A binding that asks where a letter is has to name everything that moves one, or the answer is of the
line before. `LyricsLayerView.parts` and `places` do, and return nothing while the text is not there yet.

### 13 · `anchors.centerIn` goes to the nearest whole pixel

Good for a button, and not for something that is being zoomed: what is under the pointer slips by up to
half a pixel at every step. The canvas's frame in `CanvasStage` is placed by arithmetic for that.
Pinned by `tst_ui::ctrlScrollZoomsTheCanvasAroundThePointer`.

---

## Two that are not Qt's fault but bite just as hard

### `setParams` runs every frame

`SpectrumAnalyzer::setParams` receives the full struct on **every tick**, so it must
distinguish "buffers need rebuilding" from "a value changed". Rebuilding unconditionally
clears the smoothing envelope and the auto-gain reference every frame — which silently
degrades attack/decay into a plain gain and stops auto-gain ever converging, **with no
error and a plausible-looking picture**.

Pinned by `tst_fft::analyzerKeepsStateWhenParamsAreResent`. Full classification in
[dsp-pipeline](dsp-pipeline.md#the-biggest-trap-setparams-runs-every-frame).

### `console.log` prints nothing in this Qt build

Debug QML through side effects — a visible property, a colour change, a `Text` element —
not through the console.

---

## Recurring patterns you should match

These are conventions, not constraints, but the codebase is consistent about them and new
code should be too.

| Pattern | Why | Example |
|---|---|---|
| **Swap `node` and the inspector together** | Assigned in one step, never as two bindings, or a row briefly reads a property its node does not have | `PropertyPanel.show()` |
| **`node` + `name` generic binding** | One row type works for any node property | `NodeRow.qml` |
| **A new id for what a nested component also calls a property** | Inside `Component { PanelWindow { commands: commands } }` the name is the window's own property, not the id outside: a binding loop, and a null | `Main.qml`, `editorCommands` |
| **press / positionChanged-guarded-on-`pressed` / released / canceled** | The one drag idiom. There is no `DragHandler` or `WheelHandler` anywhere | `GraphCanvas`, `NodeCard`, `PortDot`, `TimelinePanel` |
| **`acceptedButtons` + z-order as event routing** | No hit-test special cases: `panArea` sits below `content` and takes every button, a card's drag area takes `Left` only — so a middle-drag over a card falls through and pans | `GraphCanvas.qml`, `panArea` |
| **Divide by the zoom, or draw it outside** | Everything inside the graph's `content` is scaled. A line, a reach or a font that must not be is divided by `zoom`; a tooltip or the box select is drawn in the viewport. Text in there is `Text.QtRendering`, since native text blurs when scaled | `NodeCard`, `EdgeLink`, `GraphCanvas` |
| **A text for a key, not a list for a model** | Every edit of a node sends the one `changed`, so a list worked out from `layerVisible` is a new list sixty times a second under a slider, and a `Repeater` on it starts over each time. Two equal texts are no change | `CanvasMarks.pointed`, `outlined` |
| **`required property` on every delegate** | The codebase never relies on implicit delegate context | everywhere |
| **`Theme.alpha(c, a)` instead of item `opacity`** | A tint must not fade the item's children | `NodeCard.qml` |
| **Selection is a ring or hairline, never a flood** | In the graph especially, because `accent` neighbours `portVisual` | the ring in `NodeCard.qml` |
| **Window `Shortcut`s gated on `typing`** | So bare Space/Delete do not fire while a field has focus. Quilt's number field is **not** a text input until its first key, so that key needs a check of its own | `CommandShortcuts.qml` |
| **`Canvas` + `requestPaint()` on discrete triggers only** | The waveform repaints on track change, never on playhead movement — progress is a **clip rectangle** over a second copy, so scrubbing costs no repaint | `TimelinePanel.qml:224-234` |
| **Fallbacks never reach geometry as `NaN`** | `BarLayerView` splits `hasBands` from `barCount`: zero bands must draw **nothing**, not one bar filling the layer | `BarLayerView.qml:27-35` |

---

## Import rules

- Files in **subdirectories** say `import krave` to see the singletons.
- **`Theme` is Quilt's** (`import Quilt.Style`), not a file here. Krave's own colours are on
  `Appearance.colors`.
- **Nothing in `gui/canvas/` imports `krave` or Quilt, or reads a context property.** That self-containment is exactly what lets `ExportController`
  instantiate `VisualizerCanvas.qml` standalone in an offscreen window. Do not break it
  by reaching for `Theme` in a layer view; `tst_canvas` fails if you do.

---

## Build gotcha

**All 91 `.qml` files are listed explicitly, in `gui/CMakeLists.txt` and
`gui/canvas/CMakeLists.txt`. There is no glob.** Adding a file without listing it is the single easiest way to
break this build, and the error is not obvious.

---

## See also

- [qml-kit](qml-kit.md) — the controls and singletons these patterns apply to
- [3 · editor-ui](../3-components/editor-ui.md) — where each constraint shows up
- [3 · rendering](../3-components/rendering.md) — `LayerFrame` and the blur chain in context
