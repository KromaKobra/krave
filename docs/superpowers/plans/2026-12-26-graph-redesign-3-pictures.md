# Node graph redesign, stage 3: pictures, preview and the clickable canvas — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** It is clear at a glance which node is which element of the picture: from the card, from the canvas, and in both directions.

**Architecture:** Every element is already drawn once, by the preview. Nothing draws it a second time: its card, the point-to-preview copy, the outline and the click test all take a texture of the preview's own item. `RenderList` learns which rows of it a node stands for. A new C++ object, `ElementPictures`, keeps the small copies that were read back, puts them together per card, and hands them out through an image provider, so that they work across windows.

**Tech Stack:** C++17, Qt 6.8+, QML, GLSL through `qt_add_shaders`, Quilt 1.1.0, Qt Test.

**Spec:** [`docs/superpowers/specs/2026-12-26-node-graph-redesign-design.md`](../specs/2026-12-26-node-graph-redesign-design.md), stage 3 and § Three looks.

## Measured first

`SyrexAttemptv5` playing, RX 7700 XT, window 1920×1080, the same 2.5 s of music each time, debug build:

| | capped at 60 | not capped |
|---|---|---|
| Nothing added (three runs) | 59.8 / 59.3 / 59.6 fps | 76 / 68 / 73 fps |
| Every element read back twice a second, one read | 59.6 | 76 |
| One outline, live | 59.6 | 66 |
| Nine outlines, live | 60.0 | 70 |

All within the spread of the runs without them. The main thread is what is busy (112% CPU), so what must not happen is a second live set of spectrum bars. To be measured again at the end, with the real thing.

## Global Constraints

- Nothing of this is in what the exporter draws. `gui/canvas/` imports neither Quilt nor `krave`.
- One window cannot use another's textures: what crosses from the canvas to the graph is a `QImage`.
- Pictures are taken at most twice a second while playing, only for cards in view, not at all in Names only, and not during an export.
- Resting time 200 ms, moving on 40 ms. Everything else goes to about 20% brightness.
- The look: `small` for a new project, kept per project file on this computer, carried by Save as, never in the `.mvproj`, never marks it changed.
- No `mapToItem` in a binding. `topologyChanged` stays the only thing that rebuilds a render list.
- Every new `.qml` in `gui/CMakeLists.txt`. No colour, size or font literals outside `gui/theme/` and `GraphLayout`.
- Released Quilt 1.1.0 and Qt 6.8.

**Branch:** `node-graph-redesign`. One commit per task. **Tests:** `.superpowers/sdd/all-tests.sh`, or one function of `tst_ui`. Anything that looks at pixels needs a display and skips on the offscreen platform; those are added to `.superpowers/sdd/display-tests.sh`.

## Review Focus

- A node deleted while it is pointed at, outlined or listed in the caption → it is gone from all three, no warnings. (Tasks 5, 6)
- The canvas behind another tab, or popped out into its own window → the cards still get pictures. (Task 3)
- An `add` or `screen` element, which has colour but no opacity → has a picture, can be clicked, gets an outline. (Tasks 2, 5, 6)
- A tall 9:16 project → pictures are not squashed. (Task 2)
- Undo while the pointer rests on a node → the preview follows what is there afterwards. (Task 5)

---

### Task 1: What a node stands for on the canvas

**Files:** Modify `src/document/RenderList.{h,cpp}`, `src/document/NodeGraph.{h,cpp}`. Test `tests/tst_graph.cpp`.

**Interfaces — Produces:**

- `RenderList::Entry::path` (`QVector<const Node *>`): every node from the Output's end down to the drawn one, itself included. Not part of `==`.
- `RenderList::Scope { Finished, Loose }`, given to the constructor. `Loose` flattens from every visual node whose output goes nowhere, except the Output.
- `RenderList::rebuilt()` signal and `int revision` property (NOTIFY `rebuilt`): up by one when the entries *or their paths* changed. A path alone changing does not reset the model.
- `Q_INVOKABLE QList<int> RenderList::rowsOf(int nodeId) const`, `Q_INVOKABLE mv::Node *RenderList::nodeAt(int row) const`.
- `NodeGraph::looseList` property (`mv::RenderList *`, CONSTANT).

`rowsOf`: Output and Audio → every row. Separator → rows of spectrums that hear through it, also through another separator, and rows with a node in their path that one of its drives moves. Anything else → rows with it in their path. Unknown id → none.

- [ ] **Step 1: failing tests** — `aNodeStandsForWhatFeedsIntoIt` (image→blur→merge.background, text→merge.foreground, merge→output: `rowsOf(image) == {0}`, `rowsOf(blur) == {0}`, `rowsOf(merge) == {0,1}`, `rowsOf(output) == {0,1}`), `aSeparatorStandsForWhatItMoves` (its spectrum; through a second separator; a transform linked to it; not another separator's spectrum), `anInsertedMergeChangesPathsWithoutAReset` (spy on `modelReset` stays 0, `rebuilt` 1, `rowsOf(new merge)` right), `whatIsNotConnectedIsInTheLooseList` (an unconnected image under an unconnected blur → one loose row with that blur; connecting it → the loose list is empty and the finished one has it), `aNodeDrawnTwiceHasTwoRows`.
- [ ] **Step 2: run, expect** compile errors on `rowsOf`, `looseList`, `Scope`.
- [ ] **Step 3: implement.** `driveChanged` signals do not matter to `revision`: `rowsOf` is asked again by QML on `drivesChanged` too.
- [ ] **Step 4: run** `tst_graph`, `tst_history`, `tst_project` → pass. **Step 5: commit** `graph: which part of the picture a node stands for`.

### Task 2: Pictures out of elements

**Files:** Create `src/engine/ElementPictures.{h,cpp}`, `tests/tst_pictures.cpp`. Modify `src/engine/CMakeLists.txt`, `src/engine/EditorContext.{h,cpp}`, `tests/CMakeLists.txt`.

**Interfaces — Consumes** Task 1. **Produces**, as context property `elementPictures` and image provider `elements`:

```cpp
/// An element's own small copy: RGBA, premultiplied; one with an add or screen blend has
/// colour above its alpha.
Q_PROPERTY(int revision READ revision NOTIFY changed)      // some card has another picture
Q_PROPERTY(bool wanted READ isWanted NOTIFY wantedChanged) // some card in view wants one
Q_INVOKABLE void want(int nodeId, bool on);
/// What to copy for the cards in view: [{ loose, row }]. Empty when nothing is wanted.
Q_INVOKABLE QVariantList cells() const;
/// Size of one copy in a sheet of `count`: the canvas's shape, and the sheet never above 2.1 Mpx.
Q_INVOKABLE QSize cellSize(int count) const;
Q_INVOKABLE int columns(int count) const;
/// Take in a sheet of what cells() said. True if a card's picture is another one now. A sheet
/// from before the graph was rewired is dropped.
Q_INVOKABLE bool store(const QImage &sheet, const QVariantList &cells, int ticket, bool moving);
Q_INVOKABLE int ticket() const;
Q_INVOKABLE QString sourceOf(int nodeId) const; // "" while there is none
Q_INVOKABLE bool isAbsent(int nodeId) const;    // drawn nowhere in the finished picture
/// Which squares of a strip of `count` have something within reach of their middle.
Q_INVOKABLE QList<int> hits(const QImage &strip, int count) const;

namespace pictures {
QRect drawnBox(const QImage &);                        // null when nothing is
QImage compose(const QVector<QImage> &layers, const QColor &ground, const QRect &box, QSize size);
QRect steadyBox(const QRect &last, const QRect &now);  // while playing: grows at once, shrinks late
}
```

A card's picture is 256×144. It shows the box around what is drawn plus 6%, never less than an eighth of the canvas across, widened to 16:9. The Output shows the whole canvas over `canvasColor`. An element counts as drawn from 8% (20 of 255) of alpha or of any colour. A card of a node that is not in the finished picture uses its hidden or loose rows, and `isAbsent` is true.

- [ ] **Step 1: failing tests** — `theBoxHoldsWhatIsDrawn` (alpha; colour without alpha; below 8% is nothing), `aCardZoomsInOnWhatIsDrawn` (a 20×20 red square in a 480×270 layer covers over a quarter of the card's height; a full-frame layer comes out whole), `aTallPictureIsNotSquashed` (a circle in 270×480 comes out as wide as it is high, ±2), `addedLightDoesNotOverflow` (two layers of (200,0,0,0) give red 255 and green, blue 0), `theBoxIsSteadyWhilePlaying`, `onlyCardsInViewAreCopied` (`cells()` for a wanted merge has its rows; empty after `want(false)`; a separator wants nothing), `aHiddenNodeIsAbsentAndStillHasCells`, `aSheetFromBeforeARewireIsDropped`, `theSamePictureIsNotANewOne` (second `store` returns false and `sourceOf` is unchanged), `whatIsUnderThePointerFrontToBack` (`hits` over a strip of 9×9 squares: 4 px away counts, 6 does not, light counts).
- [ ] **Step 2: run, expect** no such file. **Step 3: implement.** Composition happens in `requestImage`, so on the image reader's thread and not on the main one. The layers it reads are implicitly shared copies under a mutex.
- [ ] **Step 4: run** → pass. **Step 5: commit** `pictures: cards' pictures out of the canvas's elements`.

### Task 3: Copying the elements

**Files:** Create `gui/stage/PictureTaker.qml`. Modify `gui/canvas/VisualizerCanvas.qml`, `gui/canvas/LayerFrame.qml`, `gui/panels/CanvasStage.qml`, `gui/CMakeLists.txt`. Test `tests/tst_canvas.cpp`, `tests/tst_ui.cpp`.

**Interfaces — Produces:** `VisualizerCanvas.layerItem(row)`: the item an element is drawn in, whole canvas size, transforms and blend included; hidden ones too. `PictureTaker { picture: VisualizerCanvas }`, with `kick()`.

`layerVisible` moves from `LayerFrame`'s `group` to the canvas's `Loader`: an item that is itself not visible can still be a texture's source, one inside it cannot. The preview's canvas gets `clip: true`. Unconnected elements are drawn by a second `VisualizerCanvas` on `looseList`, never visible, with no layers while nothing is wanted.

- [ ] **Step 1: failing tests** — `tst_canvas::aHiddenLayerCanStillBeCopied` (display: not in the canvas's picture, and in `layerItem(row).grabToImage`), `tst_canvas::aCopyHasTheTransforms`; `tst_ui::cardsGetPictures` (display: want a background and an image; `sourceOf` is not empty, the provider's image has the background's colour in the middle; hide it → `isAbsent`, picture stays; paused and unchanged → no more takes after two), `picturesAlsoComeFromAPoppedOutCanvas` (display), `nothingIsCopiedForNoCard`.
- [ ] **Step 2: run on a display, expect** the hidden copy to be empty and no `PictureTaker`. **Step 3: implement.** One `ShaderEffectSource` per cell, `live: false`, in one sheet, and one `grabToImage` of it. A take that changed something is followed by another half a second later; one that did not is the last, unless a track is playing. Edits, seeks and `wantedChanged` start one after 150 ms.
- [ ] **Step 4: run** → pass. **Step 5: commit** `canvas: copy its elements for the cards`.

### Task 4: Small pictures and Big pictures

**Files:** Create `gui/graph/CardPicture.qml`, `gui/graph/HeardRange.qml`. Modify `NodeCard.qml`, `GraphCanvas.qml`, `GraphLayout.qml`, `GraphSettings.qml`, `GraphMenu.qml`, `gui/panels/NodeGraphPanel.qml`, `gui/theme/{Glyphs.js,KraveColors.qml}`, `gui/CMakeLists.txt`. Test `tests/tst_ui.cpp`.

**Interfaces — Produces:** `GraphSettings.lookOf(path)`, `GraphSettings.rememberLook(path, look)` (the last 200 projects), `GraphCanvas.setLook(look)`.

Picture 56 wide on the left (small), 58 high on top (big), over a checkerboard. Dimmed when absent. Audio and separator: fixed bars, those within `minHz`..`maxHz` lit on a log scale from 20 Hz to 20 kHz. Big has one line of name. Three buttons with icons in the bar, and "Node look" in the menu. In a bar too narrow for all of it the node count goes first.

- [ ] **Step 1: failing tests** — `aNewProjectShowsSmallPictures`, `theLookIsKeptPerProject` (save A, set big, open B → small, open A → big, Save as C → big, `modified` false throughout, and the file has no `look` in it), `theLookCanBeSwitchedTwoWays`, `aCardInViewWantsItsPicture` (panned out of view → not wanted; Names only → nothing wanted), `theHeardRangeIsLit` (a 20–200 Hz separator lights fewer bars than an audio node, and the lowest). The existing tests that pin look `names` set it themselves.
- [ ] **Step 2: run, expect** look `names` and no `setLook`. **Step 3: implement. Step 4: run** → pass, and look at the real program in all three looks. **Step 5: commit** `graph: small and big pictures`.

### Task 5: Point to preview, and outlines

**Files:** Create `gui/stage/CanvasMarks.qml`, `gui/stage/ElementOutline.qml`, `gui/stage/shaders/{outline_grow,outline_edge}.frag`. Modify `GraphCanvas.qml`, `NodeGraphPanel.qml`, `CanvasStage.qml`, `gui/Main.qml`, `KraveColors.qml`, `gui/CMakeLists.txt`. Test `tests/tst_ui.cpp`.

**Interfaces — Produces:** `GraphCanvas.pointedId` (rested on; 0 while anything is dragged), `CanvasStage.pointedId`, `CanvasMarks { picture; pointedId; selectedIds }` with `rowsOf(id)` = rows that are visible.

Preview: a black veil at 80% with live textures of the node's rows over it, in order. None when the rows are none or all of them. Outline: coverage (alpha or colour) of the node's rows at half size, closed (grown and shrunk: 3 px, 9 for text) and then a line at its edge, light with a dark edge; what is outside the frame counts as empty. Selected nodes that stand for the same rows share one. Nodes that stand for everything get none.

- [ ] **Step 1: failing tests** — `restingOnANodePointsToIt` (0 before 200 ms, then the id; on to the next at once; 0 after leaving; 0 while dragging a node, a pipe, a box), `pointingFadesTheRest` (display: a pixel of the element unchanged, one of another element at 20% ± 4), `whatIsNotInThePictureFadesNothing` (hidden, unconnected, Output, Audio), `selectingOutlinesTheElement` (display: a light pixel within 3 px of the element's edge and none 12 px away; nothing faded; a full-frame element is outlined inside the frame), `marksSurviveADeletedNode`, `anExportedFrameHasNoMarks` (display: export the same frames with and without a selected and pointed-at node; every byte equal).
- [ ] **Step 2: run, expect** no `pointedId`. **Step 3: implement. Step 4: run** → pass, and look at the real program. **Step 5: commit** `canvas: point to a node's element, and outline what is selected`.

### Task 6: Clicking the canvas

**Files:** Create `gui/stage/ElementPicker.qml`. Modify `CanvasStage.qml`, `Main.qml`, `GraphCanvas.qml`, `NodeGraphPanel.qml`, `gui/CMakeLists.txt`. Test `tests/tst_ui.cpp`.

**Interfaces — Produces:** `ElementPicker.pick(x, y)` → signal `picked(var ids)`, front to back, each node once. `CanvasStage.nodePicked(int id)`. `GraphCanvas.reveal(id)`.

A 9×9 px square of every visible element round the pointer, in one strip, one read. The first hit is selected; when the click is within 4 px of the last one and the selected node is among the hits, the next one, wrapping. The caption lists the names, the selected one marked; hovering one previews it; clicking selects it. The list goes when the selection becomes something not in it.

- [ ] **Step 1: failing tests** — `aClickReachesEachElementInTurn` (display: `SyrexAttemptv5`, where Haze, Rim and Bars overlap; three clicks select three different nodes, front first, and more come round again), `aClickOnNothingSelectsNothing`, `seeThroughPartsAreNotHit`, `theCaptionListsWhatIsUnderTheClick` (names; hover sets the preview; click selects), `aPickedNodeIsBroughtIntoView` (pans, zoom unchanged; one already in view moves nothing), `draggingTheCanvasAtFullSizeStillScrolls`.
- [ ] **Step 2: run, expect** no picker. **Step 3: implement. Step 4: run** → pass, and look at the real program. **Step 5: commit** `canvas: click an element to select its node`.

### Task 7: Measure again, and the docs

- [ ] Measure `SyrexAttemptv5` playing with Small pictures and all 26 nodes in view; with one node selected; with all; pointing at one. The bench is the one above, against the same program in Names only with nothing selected. If the frame rate drops by more than the spread of the baseline, follow the spec: less often, then not while playing.
- [ ] ADR-0028 (an element's picture is a copy of the preview's own item), ADR-0029 (the look belongs to the computer). `editor-ui.md`, `qml-kit.md`, `render-list.md`, `graph-rules.md`, `shaders.md`, `testing-and-debugging.md`, `qt-quirks.md` (what was learned), counts, `CLAUDE.md` (folder table, counts, invariants). Fix the dead anchor in `export-pipeline.md`. Link check.
- [ ] **Commit** `docs: element pictures, preview and the clickable canvas`.
