# Node graph redesign, stage 2: the graph panel — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A graph that can be zoomed, that shows a big project at a glance, and in which several nodes can be selected and moved at once.

**Architecture:** `content` becomes a scaled coordinate frame. Between the saved `graphX`/`graphY` and the screen there is one new step, **layout space**: positions in pixels at 100% zoom for one look. `GraphLayout` does that step as plain arithmetic, so every endpoint still follows a drag. The selection becomes a list in `NodeGraph`; `selectedNodeId` stays, and means "the only one selected".

**Tech Stack:** C++17, Qt 6.8+, QML, Quilt 1.1.0, Qt Test.

**Spec:** [`docs/superpowers/specs/2026-12-26-node-graph-redesign-design.md`](../specs/2026-12-26-node-graph-redesign-design.md), stage 2.

## Global Constraints

- `graphX`/`graphY` keep their meaning; `kFormatVersion` stays 4. Looks and zoom never write a position or mark the project changed.
- Layout position: `x = (graphX - 40) * columnStep / 224`, `y = (graphY - 40) * rowStep / 150`.
- Looks, card / step: names 112×28 / 128×64 · small 138×34 / 160×64 · big 104×80 / 128×112. Only names is on offer until stage 3.
- Zoom 20% to 250%. Fit never goes past 125%. Names never under 8.5 px on screen.
- Squares 64 px, snap 16 px, both in layout space. Snap acts on release only.
- Pipe thickness, port reach and drop reach are constant on screen.
- No `mapToItem` in a binding, no `drag.target`, nothing from a drag reaches `topologyChanged`.
- Every new `.qml` in `gui/CMakeLists.txt`. No colour, size or font literals outside `gui/theme/` and `GraphLayout`.
- Works with the released Quilt 1.1.0 and Qt 6.8 (no `ShapePath.cosmeticStroke`).

**Branch:** `node-graph-redesign`. One commit per task. **Tests:** `.superpowers/sdd/all-tests.sh`, or one function of `tst_ui`.

## Review Focus

- A node or a whole selection deleted, or undone away, while it is being dragged → the drag just ends; the next one works. (Task 3)
- Pressing in the middle of a card at 20% zoom → the card, not one of its ports. (Task 2)
- A trackpad's sideways scroll, and Shift+wheel → sideways, once, not twice. (Task 2)
- A box drawn from right to left and upwards → the same nodes. (Task 3)
- The panel is closed, popped out or resized just after a project opened → the graph is still fitted; after the user has moved the view it is left alone. (Task 2)

## Files

| File | Responsibility |
|---|---|
| `src/document/NodeGraph.{h,cpp}`, `History.cpp` | The selection as a list; deleting several at once |
| `gui/graph/GraphLayout.qml` | The looks; saved ⇄ layout; ports, pipes and links as arithmetic |
| `gui/graph/GraphCanvas.qml` | The view (zoom, pan, fit) and the gestures |
| `gui/graph/NodeCard.qml`, `PortDot.qml`, `EdgeLink.qml`, `DriveLine.qml` | Drawn for a look and a zoom |
| `gui/graph/GraphGrid.qml` (new) | The squares |
| `gui/graph/OverviewMap.qml` (new) | The map |
| `gui/graph/GraphMenu.qml` (new) | The background's menu |
| `gui/graph/GraphSettings.qml` (new, singleton) | Snap, squared pipes, map: kept on this computer |
| `gui/panels/NodeGraphPanel.qml`, `PropertyPanel.qml`, `CanvasStage.qml`, `gui/shell/*` | The bar, several selected, the commands |

---

### Task 1: Several nodes selected

**Produces** on `NodeGraph`:

```cpp
Q_PROPERTY(QList<int> selectedIds READ selectedIds WRITE setSelectedIds NOTIFY selectionChanged)
// selectedNodeId / selectedNode: the ONLY one selected; 0 / null with none or several.
Q_INVOKABLE void toggleSelected(int id);
Q_INVOKABLE void selectAll();
Q_INVOKABLE bool removeNodes(const QList<int> &ids);  // skips Output and Audio; false if that leaves none
```

- [ ] `tst_graph`: `theSelectionIsASet` (setting drops unknown and repeated ids; one signal per change, none for the same set; `selectedNodeId` 0 with two; toggling; `selectAll`) · `deletingSeveralIsOneChange` (Output and Audio skipped; `topologyChanged` and `countChanged` once; drives and pipes gone; selection keeps the survivors).
- [ ] `tst_history`: `undoSelectsWhatItChanged` grows: undoing the delete of three selects the three; redoing it selects nothing.
- [ ] `tst_ui`: `severalSelectedShowsNoSettings`: Properties says "3 nodes selected", no inspector, rename off, delete on; caption under the canvas counts them.
- [ ] Red, implement (`Commands`, `PropertyPanel`, `CanvasStage`, `History::go`), green. Commit `graph: several nodes can be selected`.

### Task 2: The view and the Names only look

**Produces:**

```qml
// GraphLayout
readonly property var looks               // { names, small, big }: { width, height, column, row }
function nodePos(node, look)              // layout space, top left
function toSaved(x, y)  -> via look       // toSaved(x, y, look): Qt.point(graphX, graphY)
function inputPos(node, i, n, look); outputPos(node, look); sidePos(node, side, look)
function driveEnds(from, to, look); driveLabel(from, to, w, h, look)
function pipePath(p1, p2, squared): string   // SVG; the pipes and the rubber band
function hitTestInput(graph, x, y, outKind, excludeId, look, reach)
// GraphCanvas
property string look: "names"; readonly property var metrics
property real zoom; function zoomAt(to, x, y); function fit(); function zoomToFull()
readonly property rect extent                // of all cards, in layout space
```

`fit()` runs on `Project::loaded`, and again on every resize until the user has touched the view. `extent` is measured once per event-loop turn (`Qt.callLater`), not per property write.

A port's own area: 10 px to each side on screen, never past halfway to the next port; 12 px outwards, and inwards 8 px but never past 30% of the card. The card's area is the whole card, under them.

- [ ] `tst_ui`: `pipesAndLinksMeetTheirPorts` (3 looks × zoom 0.5, 1, 2: each pipe's ends are within 0.5 px of the two dots' centres in the scene, each dashed line's on a side of its card) · `looksAndZoomLeaveTheProjectAlone` (every example) · `openingAProjectFitsIt` (every example: every card inside the panel, zoom ≤ 1.25; again after a resize; not after a scroll) · `ctrlScrollZoomsAroundThePointer` · `scrollingMovesTheView` (wheel, Shift+wheel, middle-drag from on top of a card) · `aCardCanBeGrabbedAtAnyZoom` (0.2, 0.5, 1, 2.5: press at the centre selects; press on a port at 0.5 starts a pipe) · `namesStayReadable` (0.5: font × zoom ≥ 8.5; 0.2: left out) · `movingAPipeIsOneUndo` also at 0.5.
- [ ] Red, implement, green. The dots, kicker and header line of today's card go. Commit `graph: zoom, and cards that are only a name`.

### Task 3: Selecting and moving several

- [ ] `tst_ui`: `aBoxSelectsWhatItTouches` (both directions; Shift adds; a click on nothing and Esc clear) · `ctrlClickAddsAndTakesOut` · `aSelectionMovesTogether` (three nodes; the one under the pointer lands on the 16 px grid, the rest keep their distance exactly; one undo; `topologyChanged` 0 times) · `aClickMovesNothing` (an off-grid node) · `clickingOneOfSeveralSelectsIt` · `aDragSurvivesItsNodeGoing` (delete, and undo of its creation, with the button down).
- [ ] Red, implement, green. Moves start after 4 px on screen. The box marks cards while it is being drawn and becomes the selection when it is let go, so the inspector is not rebuilt along the way. Commit `graph: box select, and moving several nodes`.

### Task 4: The background, its menu and the bar

- [ ] `tst_ui`: `theBackgroundMenuDoesWhatItSays` (right-click on nothing opens it, on a card does not; Add node lands with its corner where the menu was opened; the three ticks change `GraphSettings`; Arrange, Fit, 100%) · `graphSettingsAreRemembered` (reopen) · `snappingCanBeTurnedOff` · `squaredPipesStillMeetTheirPorts` · `fAndOneAreKeys`, standing down in a field.
- [ ] Red, implement, green. Commit `graph: squares, a menu and squared pipes`.

### Task 5: Overview map

- [ ] `tst_ui`: `theMapShowsOnlyWhenSomethingIsOutOfView` (and not when turned off) · `theMapMovesTheView` (click on a node's block: that node is in view; drag).
- [ ] Red, implement, green. Commit `graph: overview map`.

### Task 6: Docs

- [ ] `editor-ui.md` § The node editor rewritten; `qml-kit.md` (`GraphLayout`, singletons, `nodeCard`); `graph-rules.md` (selection, `removeNodes`); `testing-and-debugging.md`; counts. Commit `docs: the graph panel`.
