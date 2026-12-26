# Node graph redesign, stage 1: undo and unsaved changes — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Every edit to a project can be undone and redone, and Krave asks before throwing away unsaved changes.

**Architecture:** A `Snapshot` is the graph as plain data, the same data a project file holds. A `History` keeps a stack of them: it hears `graphChanged`, takes a snapshot when the edit is over, and puts one back through `NodeGraph::restore`, which changes only what differs. QML tells it when a gesture starts and ends, so a drag is one step.

**Tech Stack:** C++17, Qt 6.8+ (Core, Gui, Qml, Quick), QML, Quilt 1.1.0, CMake, Qt Test.

**Spec:** [`docs/superpowers/specs/2026-12-26-node-graph-redesign-design.md`](../specs/2026-12-26-node-graph-redesign-design.md), stage 1. Stages 2 and 3 get plans of their own.

## Global Constraints

- Works with the **released** Quilt 1.1.0.
- At least 100 steps are kept.
- Undo restores into the living nodes: a node in both states stays the same object.
- `m_nextNodeId` never goes down. A node brought back has its old id.
- Undoing a setting or a position does not emit `topologyChanged`.
- A live value is never recorded.
- Selection, view, playback and volume are not steps.
- New and Open clear the history; Save does not. Undoing to the saved state clears the unsaved dot.
- Undo and redo are off during an export.
- The `.mvproj` format does not change; `kFormatVersion` stays 4.
- Every new `.qml` is listed in `gui/CMakeLists.txt`. No colour, size or font literals outside `gui/theme/`.
- Comment the *why*, at the density of the surrounding file. User-facing strings go through `qsTr`/`tr`.

**Branch:** `node-graph-redesign`. One commit per task. Nothing is pushed.

**Build:** `cmake --build --preset linux-debug`

**One test:** `QT_QPA_PLATFORM=offscreen build/linux-debug/bin/<binary> <testName>`

## Review Focus

- Ctrl+Z while the mouse is still down on a slider → one clean undo, and the rest of the drag is one step, not fifty. (Task 3)
- Ctrl+Z after a number was typed and entered, with its field still focused → undoes in the project. (Task 4)
- Undoing the deletion of a node that was linked to music → the link is back and still moves the picture, and `live` is not left on the resting value. (Task 2)
- "Save" in the prompt when the file cannot be written → an error, and the project is still there. (Task 5)
- A gesture whose item disappears halfway (its node is deleted, the inspector swaps) → later edits still become steps. (Task 3)

## Files

| File | Responsibility |
|---|---|
| `src/document/Snapshot.{h,cpp}` (new) | The graph as data: taking one, comparing two, one node to and from JSON |
| `src/document/History.{h,cpp}` (new) | The stack, what counts as one step, and the unsaved dot after an undo |
| `src/document/NodeGraph.{h,cpp}` | `restore()` |
| `src/document/Project.{h,cpp}` | Saves and loads through `Snapshot`; says when it has saved |
| `src/engine/EditorContext.{h,cpp}` | Owns the `History`, as context property `history` |
| `gui/shell/Commands.qml`, `Command.qml`, `CommandShortcuts.qml`, `EditorTitleBar.qml` | Undo, redo, the Edit menu, asking before leaving |
| `gui/shell/UnsavedDialog.qml` (new) | Save / Don't save / Cancel |
| `gui/inspectors/NodeRow.qml`, `DriveRows.qml`, `gui/controls/VolumeRange.qml`, `gui/graph/NodeCard.qml`, `PortDot.qml` | Say when a gesture starts and ends |
| `tests/tst_history.cpp` (new) | Tasks 1 to 3, headless |

---

### Task 1: Snapshot

**Files:** Create `src/document/Snapshot.h`, `Snapshot.cpp`, `tests/tst_history.cpp`. Modify `src/document/Project.cpp`, `NodeGraph.h`, both `CMakeLists.txt`.

**Interfaces — Produces:**

```cpp
QJsonObject serializeNode(const Node *node);      // moved from Project.cpp, unchanged
Node *deserializeNode(const QJsonObject &object); // moved from Project.cpp, unchanged

struct Snapshot {
    QVector<QJsonObject> nodes;   // in model order
    QVector<NodeEdge> edges;
    QVector<DriveRecord> drives;
    bool operator==(const Snapshot &other) const;
    /// A node equal to one in `previous` shares its memory with it.
    static Snapshot of(const NodeGraph &graph, const Snapshot &previous = {});
};
```
`NodeEdge` and `DriveRecord` gain `operator==`.

- [ ] Write `aSnapshotChangesOnlyWithTheGraph`: two snapshots of an untouched `loadDefaults()` graph are equal; after `setProperty("graphX", 8)`, a `link`, and an `addDrive` each differs from the one before; after `Node::setLive` on a driven setting it does not.
- [ ] Run `tst_history`: fails to build.
- [ ] Implement, and have `Project::save` and `load` use it.
- [ ] Run `tst_history` and `tst_project`: pass, the round trips unchanged.
- [ ] Commit `document: the graph as a snapshot`.

### Task 2: NodeGraph::restore

**Files:** Modify `src/document/NodeGraph.{h,cpp}`. Test `tests/tst_history.cpp`.

**Interfaces — Produces:** `QSet<int> NodeGraph::restore(const Snapshot &to);` returns the ids of the nodes that exist afterwards and were changed: settings, position, inputs, or a link to them.

Each signal is emitted at most once, and only when its kind of thing changed. Missing nodes go back in at their old row. The drive list ends in the snapshot's order, or the restored graph would not compare equal.

- [ ] Write the tests, each ending in `QCOMPARE(Snapshot::of(graph), before)`:
  - `restoringASettingTouchesNothingElse`: change `graphX` and `fontScale` of one node; restore returns exactly that id; `topologyChanged` 0 times, `drivesChanged` 0 times; every `Node *` is the same pointer as before.
  - `restoringADeletedNodeBringsBackItsPipesAndLinks`: delete the separator that feeds the spectrum and drives a transform; restore; same id, same row, pipes back, `driveFor` returns the numbers it had, `topologyChanged` once; `setLive` on the setting is accepted again.
  - `restoringANodeAwayRemovesIt`: add a node, restore the state before, it is gone, `selectedNodeId` is 0 if it was selected.
  - `aRestoredGraphNeverReusesAnId`: add (id n), restore it away, add again: id is n + 1.
  - `restoringEveryPropertyOfEveryType`: walk `allNodeTypes()` and each writable stored property; change it; restore; compare.
- [ ] Run: fail to build. Implement. Run: pass. Also `tst_graph`: pass.
- [ ] Commit `graph: go back to a snapshot in place`.

### Task 3: History

**Files:** Create `src/document/History.h`, `History.cpp`. Modify `src/document/Project.{h,cpp}`, `CMakeLists.txt`. Test `tests/tst_history.cpp`.

**Interfaces — Consumes:** `Snapshot::of`, `NodeGraph::restore`. **Produces:**

```cpp
class History : public QObject {
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY changed)
public:
    static constexpr int kMaxSteps = 200;
    History(NodeGraph &graph, Project &project, QObject *parent = nullptr);
    /// Everything between begin and end is one step. `gesture` is whoever is making it; if it
    /// is destroyed, that ends it.
    Q_INVOKABLE void begin(QObject *gesture);
    Q_INVOKABLE void end(QObject *gesture);
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
};
// Project
void setModified(bool modified);   // now public
void saved();                      // signal, emitted by save() on success
```

With no gesture open, everything done in one turn of the event loop is one step. A step that changes nothing is no step. `undo()` inside a gesture takes back what the gesture has done so far and leaves the gesture open. After an undo, `selectedNodeId` becomes the one node it changed, if it was one.

- [ ] Write the tests: `oneTurnIsOneStep` · `aGestureIsOneStep` (50 writes over several turns between begin and end) · `undoInsideAGestureLeavesItOpen` · `aGestureWhoseOwnerDiesIsOver` · `aStepThatChangesNothingIsNoStep` (unlink then relink) · `anEditAfterAnUndoDropsTheRedo` · `undoingToTheSavedStateClearsTheDot` (and redoing past it sets it) · `newAndLoadClearTheHistory` · `theOldestStepsGoFirst` (`kMaxSteps + 10` edits, then exactly `kMaxSteps` undos) · `aLiveValueIsNotAStep` · `undoSelectsWhatItChanged`.
- [ ] Run: fail to build. Implement. Run `tst_history`: pass.
- [ ] Commit `document: undo history`.

### Task 4: Undo in the editor

**Files:** `EditorContext`, `Commands.qml`, `Command.qml`, `CommandShortcuts.qml`, `EditorTitleBar.qml`, `NodeRow.qml`, `DriveRows.qml`, `VolumeRange.qml`, `NodeCard.qml`, `PortDot.qml`. Test `tests/tst_ui.cpp`.

**Interfaces — Produces:** context property `history`; commands `undo` (`StandardKey.Undo`) and `redo` (`StandardKey.Redo`, plus whichever of Ctrl+Shift+Z and Ctrl+Y that leaves out); `VolumeRange` signals `editStarted()` and `editFinished()`.

`typable` commands stand down for a focused number field, because its first key starts typing. Undo must not: it stands down only for a real text cursor. `Command` gains `property bool textOnly: false` for that, and `CommandShortcuts` a second flag beside `typing`.

- [ ] Write the tests:
  - `everyEditInTheInspectorIsOneUndo_data/_()`: per node type, each row: paste a value as `anEditReachesTheNodeAndResetUndoesIt` does, `history.undo()`, the old value is back.
  - `draggingACardIsOneUndo`: real press, five moves, release; one undo returns `graphX`/`graphY`; `canUndo` false.
  - `movingAPipeIsOneUndo`: drag a wire off an input onto another; one undo restores both ends.
  - `draggingAVolumeHandleIsOneUndo`.
  - `ctrlZWorksWithANumberFieldFocused`: type into `posX`, Return, Ctrl+Z: the project undoes. And with a text cursor in `text`, Ctrl+Z leaves the graph's other edits alone.
  - `ctrlZUndoesADelete`: Delete, Ctrl+Z, the node and its card are back, no QML warnings.
- [ ] Run: fail. Implement; the Edit menu holds Undo, Redo and Delete node, which leaves Graph. Run: pass.
- [ ] Commit `editor: undo and redo`.

### Task 5: Save changes?

**Files:** Create `gui/shell/UnsavedDialog.qml`. Modify `Commands.qml`, `Main.qml`, `gui/CMakeLists.txt`. Test `tests/tst_ui.cpp`.

**Interfaces — Produces:** `signal leaveRequested(var then)` on `Commands`, sent by New, Open and Quit; `Main.qml` runs `then` at once when `project.modified` is false. `UnsavedDialog`: `property var then`, `signal saveRequested(var then)`, buttons with `objectName` `save`, `discard`, `cancel`.

Copy: title **Save changes?**, text **"%1 has changes that haven't been saved."**, buttons **Cancel · Don't save · Save**, Save being the primary one.

- [ ] Write the tests: `leavingAsksOnlyWhenThereAreChanges` (New and closing the window, clean and changed; Cancel keeps the graph and the window) · `dontSaveGoesOn` · `saveSavesAndGoesOn` (a project with a file: written, then new) · `aSaveThatFailsLeavesTheProject` (its file is in a folder that is gone: the error shows, nothing is replaced).
- [ ] Run: fail. Implement. A project without a file goes through the save dialog, and `then` runs only once that has saved. Run: pass.
- [ ] Commit `editor: ask before losing unsaved changes`.

### Task 6: Docs

- [ ] New ADR-0027, *Undo remembers the project*: context, decision, what was turned down, tests by name. Listed in `docs/decisions/README.md`.
- [ ] ADR-0007 gains the case of a node brought back; its `m_nextNodeId` rule is what makes that safe.
- [ ] `editor-ui.md` (shortcuts, component tree, context properties), `document-model.md`, `graph-rules.md` (signals; `restore`), `qml-kit.md` (`UnsavedDialog`, gestures), counts in `CLAUDE.md` and `qt-quirks.md`.
- [ ] Full suite passes. Commit `docs: undo and unsaved changes`.
