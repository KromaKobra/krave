# Audio links Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Any decimal setting on a node that draws, moves or blurs can follow the volume of an audio source, shown as a dashed line in the graph.

**Architecture:** A `Drive` object joins one source node to one setting. Each frame a `DriveRunner` turns the source's volume into a value and publishes it to the target's *live* map (a `QQmlPropertyMap`), which the canvas draws. The setting itself is never written, so nothing is saved mid-beat and the project is not marked changed.

**Tech Stack:** C++17, Qt 6.8+ (Core, Gui, Qml, Quick), QML, Quilt 1.1.0, CMake, Qt Test.

**Spec:** [`docs/superpowers/specs/2026-12-24-audio-links-design.md`](../specs/2026-12-24-audio-links-design.md)

## Global Constraints

- Works with the **released** Quilt 1.1.0. Nothing may depend on a change to Quilt.
- `gui/canvas/` imports neither Quilt nor `krave`.
- The code and the save file say **drive**; the screen says **link**. `NodeGraph::link()` already means a wire.
- Smoothing is a time constant: `1 - exp(-dt/tau)`, never a per-frame factor.
- No `mapToItem` in a binding. Dashed-line geometry is arithmetic over `graphX`/`graphY`.
- Adding, removing or editing a drive never emits `topologyChanged`. A live value emits neither `changed` nor `graphChanged`.
- No colour, size or font literals outside `gui/theme/`.
- Every new `.qml` is listed in `gui/CMakeLists.txt`.
- Comment the *why*, at the density of the surrounding file. Docs link to code and do not restate it.
- User-facing strings go through `qsTr`/`tr`.

**Branch and commits:** work on a branch `audio-links` off `main`. Its first commit is the spec and this plan, then one commit per task. Nothing is pushed.

**Build:** `cmake --build --preset linux-debug`

**One test:** `QT_QPA_PLATFORM=offscreen build/linux-debug/bin/<binary> <testName>`

**Full check** — every test, about 6 s instead of the 30 s of `build.sh --test`. The cases come from the binary, so none can be forgotten. Expected: `ui=0 rest=0`.

```bash
export QT_QPA_PLATFORM=offscreen; B=build/linux-debug/bin/tst_ui
ctest --test-dir build/linux-debug -E '^tst_ui$' -j 6 --output-on-failure & rest=$!
$B -functions 2>/dev/null | tr -d '()' | xargs -P 6 -I{} sh -c "$B {} || { echo FAILED {}; exit 1; }"; ui=$?
wait $rest; echo "ui=$ui rest=$?"
```

Two cases skip here, as they do today, because offscreen has no GPU API. **Export check** runs them on a hidden display; it can run beside the full check. Expected: 4 passed, 0 skipped.

```bash
QT_QPA_PLATFORM=xcb xvfb-run -a build/linux-debug/bin/tst_ui \
    poppedOutPanelsAreLockedDuringAnExport anExportEndsWhenFfmpegDies
```

## Review Focus

1. **Seeking while a link is active:** the picture drops to its quiet value and follows from there, with no swell left over from the old position. (Task 5, `resettingDropsWhatWasBuiltUp`)
2. **Exporting after playing:** frame 0 starts from rest whatever the preview was doing, so exporting twice gives the same video. (Task 5, `aLinkMovesThePictureWithoutTouchingTheProject`)
3. **Deleting the source, or opening another project, while its link is open in the inspector:** the link's rows close; no crash, no warning. (Task 7, `aLinkOpensUnderItsRowAndLeavesWithItsSource`)
4. **A hand-edited file with a reversed range, a negative time, or two links on one setting:** it opens and behaves predictably. (Task 4, `aRangeWithNoWidthIsASwitch`; Task 5, `aNegativeTimeIsInstant`; Task 6, `aBadDriveIsDroppedAlone`)
5. **Linking an image's crop or size:** the file is decoded once, not every frame. (Task 3, `aDrivenImageDecodesOnce`)

## File Structure

| File | Responsibility |
|---|---|
| `src/document/Drive.{h,cpp}` (new) | One link: who drives what, its five numbers, and volume → amount |
| `src/document/DriveRunner.{h,cpp}` (new) | One run's smoothing; publishes live values each frame |
| `src/document/Node.{h,cpp}` | Which settings are drivable, the live map, a source's `level` |
| `src/document/NodeGraph.{h,cpp}` | Owns the drives; add, remove, look up, cascade on delete |
| `src/document/Project.{h,cpp}` | The `drives` list; format 4, still reads 3 |
| `src/engine/SpectrumEngine.{h,cpp}` | One runner for preview, one for export |
| `gui/canvas/*.qml` | Draw live values |
| `gui/inspectors/NumberRow.qml`, `DriveRows.qml` (new), `SourceMenu.qml` (new) | Make, edit and remove a link |
| `gui/controls/VolumeRange.qml` (new) | Live meter with two handles |
| `gui/graph/DriveLine.qml` (new), `GraphLayout.qml`, `GraphCanvas.qml`, `NodeTypes.qml` | Dashed lines and their labels |

---

### Task 1: One Scale for both axes

**Files:**
- Modify: `src/document/Node.h` (`TransformNode`), `gui/canvas/LayerFrame.qml` (`composedMatrix`), `gui/inspectors/TransformInspector.qml`
- Test: `tests/tst_canvas.cpp`, `tests/tst_project.cpp` (`transformNodesRoundTripTheirPlacement`)
- Docs: `docs/4-code/node-reference.md`

**Interfaces:**
- Produces: `TransformNode` property `qreal scale`, default `1.0`. In `tst_canvas`: `std::unique_ptr<QQuickItem> makeCanvas(QQmlEngine &, NodeGraph &)` (320 × 180, `layers` set) and `QQuickItem *frameAt(QQuickItem *canvas, int layer)` (the `LayerFrame` in that Loader), extracted from `drawsEveryVisualNodeByItself`.

- [ ] **Step 1: Write the failing tests.** Add `transform->setProperty("scale", 1.3)` to the round-trip test, and:

```cpp
void TestCanvas::scaleMultipliesBothAxes()
{
    // graph: background -> transform -> output
    transform->setProperty("scale", 1.5);
    transform->setProperty("scaleX", 2.0);
    QVariant m;
    QVERIFY(QMetaObject::invokeMethod(frameAt(canvas.get(), 0), "composedMatrix",
                                      Q_RETURN_ARG(QVariant, m)));
    QCOMPARE(m.value<QMatrix4x4>()(0, 0), 3.0f);
    QCOMPARE(m.value<QMatrix4x4>()(1, 1), 1.5f);
}
```

- [ ] **Step 2: Build and run `tst_canvas scaleMultipliesBothAxes`.** Expected: FAIL, `(0, 0)` is 2.
- [ ] **Step 3: Implement.** `Q_PROPERTY(qreal scale MEMBER m_scale NOTIFY changed)`; the matrix scales by `t.scale * t.scaleX` and `t.scale * t.scaleY`. Inspector row above Scale X: name `scale`, label "Scale", info "Grows or shrinks the group evenly about the pivot. Scale X and Scale Y stretch it on top of this.", `from: 0; to: 4`.
- [ ] **Step 4: Run the full check.** Expected: `ui=0 rest=0`. `tst_ui` already requires the new row.
- [ ] **Step 5: Document** the property in `node-reference.md` and commit: `transform: one scale for both axes`.

---

### Task 2: Live values beside the settings

**Files:**
- Modify: `src/document/Node.h`, `src/document/Node.cpp`
- Test: `tests/tst_graph.cpp`
- Docs: `docs/4-code/node-reference.md`

**Interfaces:**
- Produces, on `Node`:

```cpp
Q_PROPERTY(QQmlPropertyMap *live READ live CONSTANT)
QQmlPropertyMap *live();                 // one key per drivable setting, made on first use
QStringList drivableSettings() const;    // empty for an AudioSourceNode
bool isDriven(const QString &setting) const;
void setDriven(const QString &setting, qreal loudest);   // also called when loudest is edited
void clearDriven(const QString &setting);
qreal loudestOf(const QString &setting) const;           // the setting's own value if not driven
void setLive(const QString &setting, qreal value);       // ignored unless driven
Q_SIGNAL void drivenChanged();           // from setDriven and clearDriven
```

- [ ] **Step 1: Write the failing tests**

```cpp
void TestGraph::onlyThePictureCanBeDriven()
{
    const auto of = [](const char *type) {
        std::unique_ptr<Node> n(NodeGraph::createNode(QString::fromLatin1(type)));
        const QStringList s = n->drivableSettings();
        return QSet<QString>(s.begin(), s.end());
    };
    QCOMPARE(of("background"), (QSet<QString>{"layerOpacity", "posX", "posY", "sizeW", "sizeH",
                                              "layerRotation"}));
    QCOMPARE(of("transform"), (QSet<QString>{"offsetX", "offsetY", "scale", "scaleX", "scaleY",
                                             "rotation", "pivotX", "pivotY"}));
    QCOMPARE(of("blur"), (QSet<QString>{"gaussianAmount", "chromaBlurAmount", "chromaSplitAmount",
                                        "maskX", "maskY", "maskRadius", "maskSoftness"}));
    for (const char *type : {"audio", "separator", "merge", "output"})
        QVERIFY2(of(type).isEmpty(), type);
}

void TestGraph::aLiveValueFollowsItsSettingUntilDriven()
{
    // t: a transform node; live(x) is t->live()->value(x).toReal()
    t->setProperty("scale", 1.2);
    QCOMPARE(live("scale"), 1.2);
    t->setDriven("scale", 1.5);
    t->setLive("scale", 1.35);
    QCOMPARE(live("scale"), 1.35);
    QCOMPARE(t->property("scale").toReal(), 1.2);   // the setting is untouched
    t->setProperty("scale", 1.1);
    QCOMPARE(live("scale"), 1.35);                  // an edit does not flicker for a frame
    t->clearDriven("scale");
    QCOMPARE(live("scale"), 1.1);
    t->setLive("rotation", 90.0);
    QCOMPARE(live("rotation"), 0.0);                // not driven
}

void TestGraph::aLiveValueIsNotAnEdit()
{
    QSignalSpy edits(t, &Node::changed);
    t->setDriven("scale", 1.5);
    t->setLive("scale", 1.4);
    t->clearDriven("scale");
    QCOMPARE(edits.count(), 0);
}
```

- [ ] **Step 2: Build.** Expected: FAIL to compile, no `drivableSettings`.
- [ ] **Step 3: Implement.** A setting is drivable when it is writable, stored, of metatype `double`, and declared past `Node`'s own properties (which leaves out `graphX`/`graphY`). Fill the map on the first call to `live()` and not in the constructor, where `metaObject()` is still `Node`'s. After that, a slot on `changed` copies every undriven setting across. The header comment says why the live value is separate: writing the property would dirty the project 60 times a second, save a value mid-beat, and fight the slider.
- [ ] **Step 4: Run `tst_graph`.** Expected: PASS.
- [ ] **Step 5: Document** `live` in `node-reference.md` as read-only and never saved, and commit: `nodes: live values beside the settings`.

---

### Task 3: The canvas draws live values

**Files:**
- Modify: `gui/canvas/LayerFrame.qml`, `BarLayerView.qml`, `TextLayerView.qml`, `ImageLayerView.qml`, `BlurChain.qml`, `BlurPass.qml`; `src/document/Node.{h,cpp}` (`ImageNode`); `tests/CMakeLists.txt` (`MV_CANVAS_DIR` for `tst_canvas`, like `MV_EXAMPLES_DIR`)
- Test: `tests/tst_canvas.cpp`
- Docs: `docs/guides/add-a-node-property.md`, `docs/guides/add-a-node-type.md`

**Interfaces:**
- Consumes: Task 1's test helpers; Task 2's `live`, `setDriven`, `setLive`, `loudestOf`.
- Produces: `ImageNode` read-only `qreal decodeW`, `decodeH`, `NOTIFY decodeChanged`.

- [ ] **Step 1: Write the failing tests.** The first is the one that matters: a view reading the setting itself looks right until someone links it.

```cpp
void TestCanvas::everyDrivableSettingIsReadLive()
{
    QSet<QString> settings;   // drivableSettings() of every type in allNodeTypes()
    // code: every gui/canvas/*.qml under MV_CANVAS_DIR joined, with // comments stripped
    for (const QString &s : settings) {
        const QRegularExpression raw(QStringLiteral("\\b(layerData|node|t)\\.%1\\b").arg(s));
        QVERIFY2(!code.contains(raw), qPrintable(s + " is read past its live value"));
        QVERIFY2(code.contains(QRegularExpression(QStringLiteral("\\blive\\.%1\\b").arg(s))),
                 qPrintable(s + " is not drawn"));
    }
}

void TestCanvas::aLiveValueMovesThePicture()
{
    // graph: background -> output
    node->setDriven("sizeW", 1.0);
    node->setLive("sizeW", 0.5);
    QCOMPARE(frameAt(canvas.get(), 0)->property("box").value<QQuickItem *>()->width(), 160.0);
    QCOMPARE(node->property("sizeW").toReal(), 1.0);
}

void TestCanvas::aDrivenImageDecodesOnce()
{
    // graph: image (the 8 x 8 picture) -> output; `image` is the QQuickImage under its frame
    node->setDriven("sizeW", 1.5);
    QCOMPARE(image->property("sourceSize").toSize().width(), 480);   // 1.5 x 320
    node->setLive("sizeW", 1.25);
    QCOMPARE(image->property("sourceSize").toSize().width(), 480);
    node->setDriven("cropW", 0.5);
    QCOMPARE(image->property("sourceSize").toSize().width(), 960);
}
```

- [ ] **Step 2: Build and run `tst_canvas`.** Expected: all three FAIL.
- [ ] **Step 3: Implement.** Read every drivable setting as `layerData.live.x`, `node.live.x` or `t.live.x`, keeping the existing null guards. Booleans, strings and colours stay as they are. `decodeW` = max(`sizeW`, `loudestOf("sizeW")`) ÷ max(0.01, min(`cropW`, `loudestOf("cropW")`)); `decodeH` likewise. `ImageLayerView` sets `sourceSize` to `decodeW * frame.width` by `decodeH * frame.height`, which is what it asks for today when nothing is driven.
- [ ] **Step 4: Run the full check.** Expected: `ui=0 rest=0`.
- [ ] **Step 5: Document** in both guides that a view reads `live.x`, naming the test, and commit: `canvas: draw live values`.

---

### Task 4: Drives in the graph

**Files:**
- Create: `src/document/Drive.h`, `src/document/Drive.cpp`
- Modify: `src/document/NodeGraph.{h,cpp}`, `src/document/CMakeLists.txt`
- Test: `tests/tst_graph.cpp`
- Docs: `docs/4-code/graph-rules.md`

**Interfaces:**
- Consumes: Task 2's `drivableSettings`, `setDriven`, `clearDriven`.
- Produces:

```cpp
class Drive : public QObject {   // `setting`, not `property`: that would hide QObject::property()
    Q_PROPERTY(int sourceId READ sourceId NOTIFY sourceChanged)
    Q_PROPERTY(int targetId READ targetId CONSTANT)
    Q_PROPERTY(QString setting READ setting CONSTANT)
    Q_PROPERTY(qreal loudest MEMBER m_loudest NOTIFY changed)   // starts at the setting's value
    Q_PROPERTY(qreal quietAt MEMBER m_quietAt NOTIFY changed)   // 0
    Q_PROPERTY(qreal loudAt  MEMBER m_loudAt  NOTIFY changed)   // 1
    Q_PROPERTY(qreal riseMs  MEMBER m_riseMs  NOTIFY changed)   // 0
    Q_PROPERTY(qreal fallMs  MEMBER m_fallMs  NOTIFY changed)   // 0
public:
    qreal amountFor(qreal volume) const;                        // 0..1
};

// NodeGraph
Q_PROPERTY(QVariantList driveLines READ driveLines NOTIFY drivesChanged)
    // one per (source, target): { fromId, toId, fromNode, toNode, settings: [names] }
Q_INVOKABLE bool isDrivable(int nodeId, const QString &setting) const;
Q_INVOKABLE bool canDrive(int sourceId, int targetId, const QString &setting) const;
Q_INVOKABLE bool hasAudio(int sourceId) const;                  // its audioRoot() resolves
Q_INVOKABLE mv::Drive *addDrive(int sourceId, int targetId, const QString &setting);
Q_INVOKABLE void removeDrive(int targetId, const QString &setting);
Q_INVOKABLE mv::Drive *driveFor(int targetId, const QString &setting) const;
const QVector<Drive *> &drives() const;
Q_SIGNAL void drivesChanged();           // added, removed or given another source
```

- [ ] **Step 1: Write the failing tests**

```cpp
void TestGraph::aNewDriveMovesNothing();
    // scale set to 1.2 first: loudest 1.2, quietAt 0, loudAt 1, riseMs 0, fallMs 0
void TestGraph::audioSettingsCannotBeDriven();
    // canDrive is false for (audio, separator, "minHz"), (text, transform, "scale"),
    // (audio, transform, "nonsense") and (audio, transform, "graphX"); addDrive returns nullptr
void TestGraph::aSettingHasOneDrive();
    // loudest = 1.5, then addDrive from another source: same Drive*, new sourceId,
    // loudest still 1.5, drives().size() == 1
void TestGraph::deletingEitherEndRemovesTheDrive();
    // deleting the source: drives() empty and the target's isDriven is false
    // deleting the target: drives() empty
void TestGraph::renamingASourceKeepsItsDrives();
void TestGraph::drivesAreNotTopology();
    // add: topologyChanged 0, drivesChanged 1, graphChanged 1
    // edit loudest: topologyChanged 0, drivesChanged 0, graphChanged 1
    // remove: topologyChanged 0, drivesChanged 1, graphChanged 1
void TestGraph::driveLinesJoinPairsOfNodes();
    // one source on scale and rotation of one node, and on posY of another: two lines,
    // settings {"scale", "rotation"} and {"posY"}

void TestGraph::aVolumeRangeMapsToAnAmount()
{
    // quietAt 0.30, loudAt 0.80
    QCOMPARE(d->amountFor(0.10), 0.0);
    QCOMPARE(d->amountFor(0.30), 0.0);
    QCOMPARE(d->amountFor(0.55), 0.5);
    QCOMPARE(d->amountFor(0.80), 1.0);
    QCOMPARE(d->amountFor(0.95), 1.0);
}

void TestGraph::aRangeWithNoWidthIsASwitch()
{
    // quietAt 0.5, loudAt 0.5; then quietAt 0.9, loudAt 0.5, as only a file can say
    QCOMPARE(d->amountFor(0.49), 0.0);
    QCOMPARE(d->amountFor(0.50), 1.0);
}
```

- [ ] **Step 2: Build.** Expected: FAIL to compile, no `Drive`.
- [ ] **Step 3: Implement.** Drives are children of the graph with `CppOwnership`. The graph connects each one's `changed` to `setDriven(setting, loudest)` on its target, then `graphChanged`. `removeNode` drops drives at either end before the node goes, and `clearNodes` drops them all. Removed drives go through `deleteLater`, as nodes do, because QML may still be evaluating one. `addDrive` with the source it already has returns it and emits nothing.
- [ ] **Step 4: Run `tst_graph`.** Expected: PASS.
- [ ] **Step 5: Document** the rules (sources are audio nodes, targets never are, so no loop is possible) in `graph-rules.md` and commit: `graph: drives, from an audio source to a setting`.

---

### Task 5: Drives run every frame

**Files:**
- Create: `src/document/DriveRunner.h`, `src/document/DriveRunner.cpp`
- Modify: `src/document/Node.{h,cpp}` (`level`), `src/core/SpectrumAnalyzer.{h,cpp}` (`blendFactor`), `src/engine/SpectrumEngine.{h,cpp}`, `src/document/CMakeLists.txt`
- Test: `tests/tst_graph.cpp`, `tests/tst_ui.cpp`
- Docs: `docs/4-code/dsp-pipeline.md`, `docs/3-components/audio-and-analysis.md`, `docs/2-containers/README.md`, `docs/4-code/node-reference.md`

**Interfaces:**
- Consumes: Task 2's `setLive`; Task 4's `drives()`, `amountFor`.
- Produces: `qreal AudioSourceNode::level() const` as a read-only property notified by `bandsChanged` (moved up from `AudioNode`, whose `applyFrame` override goes); `float blendFactor(double tau, double dt)` declared in `SpectrumAnalyzer.h`; and:

```cpp
class DriveRunner {   // one run's smoothing: the preview has one, the exporter another
public:
    void advance(const NodeGraph &graph, double dt);
    void reset();
};
```

- [ ] **Step 1: Write the failing tests.** In `tst_graph`, feed a wired Separator with `applyFrame`:

```cpp
void TestGraph::levelIsTheAverageOfTheBandsThatMeanSomething();
    // bands {1, 1, 0.5, 0.3}, activeFrom 2 -> 0.4; activeFrom 4 (none left) -> 0
void TestGraph::aDriveMovesItsSettingBetweenItsEnds();
    // scale 1.0, loudest 1.12, range 0.30..0.80; volumes 0.30, 0.55, 0.80
    // -> live scale 1.0, 1.06, 1.12; property("scale") stays 1.0
void TestGraph::anUnwiredSourceIsSilent();
    // volume 1, then unlink the separator's audio: live scale back at 1.0

void TestGraph::driveSmoothingIsFrameRateIndependent()
{
    // scale 1, loudest 2, fallMs 200. One frame at volume 1, then 0.5 s of silence.
    const double at60 = fallFor(60), at30 = fallFor(30);
    QVERIFY(qAbs(at60 - at30) < 0.02);
    QVERIFY(at60 > 1.02 && at60 < 1.2);   // still falling, so two broken runs cannot pass
}

void TestGraph::aNegativeTimeIsInstant();
    // fallMs -50: one silent frame after a loud one -> 1.0
void TestGraph::resettingDropsWhatWasBuiltUp();
    // fallMs 10000, a loud frame, reset(), a silent frame -> 1.0, not 2.0
```

In `tst_ui`, through the real engine:

```cpp
void TestUi::aLinkMovesThePictureWithoutTouchingTheProject()
{
    // audio node -> a new transform's scale, loudest 1.5; project saved to a temp file;
    // engine.stop(); engine.setBuffer(two seconds of a 100 Hz sine at 0.5)
    const auto render = [&] {
        engine.resetExportState();
        QList<qreal> seen;
        for (int f = 0; f < 10; ++f) {
            engine.renderFrameSync(0.5 + f / 30.0, 1.0 / 30.0);
            seen << node->live()->value(QStringLiteral("scale")).toReal();
        }
        return seen;
    };
    const QList<qreal> first = render();
    QVERIFY(first.last() > 1.001);
    QCOMPARE(render(), first);
    QCOMPARE(node->property("scale").toReal(), 1.0);
    QVERIFY(!m_editor->project.property("modified").toBool());
}
```

- [ ] **Step 2: Build.** Expected: FAIL to compile, no `DriveRunner`.
- [ ] **Step 3: Implement `advance`.** For each drive: volume = the source's `level()`, or 0 if its `audioRoot()` is null; target = `amountFor(volume)`; tau = (target > amount ? `riseMs` : `fallMs`) / 1000; `amount += (target - amount) * blendFactor(tau, dt)`; publish `quiet + (loudest - quiet) * amount`. Amounts are keyed by `(targetId, setting)`, start at 0, and are dropped when their drive is gone.
- [ ] **Step 4: Wire it into `SpectrumEngine`.** Two members, `m_previewDrives` and `m_exportDrives`. `analysed` and `applyResults` carry the frame's `dt`, and `applyResults` takes the runner and advances it after the sources have their frames. `reset()` and `setBuffer()` clear the preview's; `resetExportState()` clears the exporter's.
- [ ] **Step 5: Fix the lost time in `tick()`.** Move the `m_inFlight` check above the lines that read the clock and store `m_lastTickNs`, so a skipped tick's time is in the next `dt`. No test: it needs a stalled worker thread. Say so in the comment.
- [ ] **Step 6: Run the full check and the export check.** Expected: `ui=0 rest=0`; 4 passed, 0 skipped.
- [ ] **Step 7: Update** the four docs pages and commit: `engine: run drives in the preview and the export`.

---

### Task 6: Save and load

**Files:**
- Modify: `src/document/NodeGraph.{h,cpp}` (`resetNodes`), `src/document/Project.{h,cpp}`
- Test: `tests/tst_project.cpp`
- Docs: `docs/4-code/project-format.md`, `docs/decisions/0018-no-in-app-migration.md`

**Interfaces:**
- Consumes: Task 4's `addDrive`.
- Produces: `Project::kFormatVersion = 4`, `Project::kOldestReadableVersion = 3`, and:

```cpp
struct DriveRecord {
    int fromId = 0, toId = 0;
    QString setting;
    std::optional<qreal> loudest;   // absent: the setting's own value
    qreal quietAt = 0.0, loudAt = 1.0, riseMs = 0.0, fallMs = 0.0;
};
void resetNodes(const QVector<Node *> &nodes, const QVector<NodeEdge> &edges,
                const QVector<DriveRecord> &drives = {});
```

On disk, beside `connections`: `"drives": [{ "from", "to", "property", "loudest", "quietAt", "loudAt", "riseMs", "fallMs" }]`.

- [ ] **Step 1: Write the failing tests**

```cpp
void TestProject::drivesRoundTrip();
    // all five numbers off their defaults, on two settings of one node; compared one by one
void TestProject::savingMidBeatWritesTheQuietValue();
    // scale 1.0, driven, setLive 1.4: the file has "scale": 1 and no "live" key
void TestProject::version3FilesStillOpen();
    // writeProject(path, 3, ...) loads, has no drives, and saves again as version 4
void TestProject::aBadDriveIsDroppedAlone();
    // one good drive, then: an unknown node id, a setting that does not exist, and a second
    // drive on the good one's setting. Three warnings; the good one keeps its numbers
```

- [ ] **Step 2: Build and run `tst_project`.** Expected: FAIL.
- [ ] **Step 3: Implement.** Drives resolve after the edges, through `canDrive`, each failure a `qWarning` that names it. A second drive on one setting is dropped, not merged. The message for a file older than 3 says this build reads formats 3 and 4, and still names `tools/migrate_v2_to_v3.py`.
- [ ] **Step 4: Run `tst_project`.** Expected: PASS, `everyExampleProjectLoads` included; the examples stay at version 3.
- [ ] **Step 5: Document.** The new list in `project-format.md`. In ADR-0018, an amendment: 3 still opens because nothing in it changed meaning, so there is no migration code to carry. Commit: `project: save drives, format 4`.

---

### Task 7: Links in the inspector

**Files:**
- Create: `gui/controls/VolumeRange.qml`, `gui/inspectors/DriveRows.qml`, `gui/inspectors/SourceMenu.qml`
- Modify: `gui/inspectors/NumberRow.qml`, `gui/graph/NodeTypes.qml`, `gui/CMakeLists.txt`
- Test: `tests/tst_ui.cpp`
- Docs: `docs/4-code/qml-kit.md`

**Interfaces:**
- Consumes: Task 4's graph API; Task 5's `level`.
- Produces:
  - `NodeTypes.settingLabel(setting)`: "Scale" for `scale`, "" if unknown. One entry per drivable setting, worded as its row's label.
  - `NumberRow`: adds read-only `drivable` and `drive` (a `Drive` or null). Everything the tests read today still works: `name`, `node`, `label`, `info`, `details`, `from`, `to`, `step`, `integer`, `unit`, `held`, `initial`, `modified`, `control`.
  - `VolumeRange`: `level`, `quietAt`, `loudAt`, `signal edited(real quietAt, real loudAt)`, `moveQuiet(v)`, `moveLoud(v)`.
  - `SourceMenu`: a `Menu` with `sources` (`[{ id, text }]`), `refresh()`, `signal picked(int nodeId)`.

- [ ] **Step 1: Write the failing tests**

```cpp
void TestUi::everyDrivableSettingOffersALink();     // _data: allTypes()
    // for each NumberRow: row.drivable == node->drivableSettings().contains(row.name),
    // and if so NodeTypes.settingLabel(row.name) == row.label
void TestUi::aLinkOpensUnderItsRowAndLeavesWithItsSource()
{
    // a separator drives the scale of the transform on show
    QCOMPARE(itemsOf(inspector, "DriveRows").size(), 1);
    graph.removeNode(separator);
    QTest::qWait(30);
    QCOMPARE(itemsOf(inspector, "DriveRows").size(), 0);
    // again from the audio node, then another project while it is open
    m_editor->project.newProject();
    QTest::qWait(30);
    NO_QML_WARNINGS();
}
void TestUi::theHandlesOfAVolumeRangeCannotCross();
    // drive at 0.3..0.8: moveQuiet(0.9) -> quietAt 0.8; moveLoud(0.1) -> loudAt 0.8;
    // moveQuiet(-1) -> 0
void TestUi::sourcesWithOneNameCanBeToldApart();
    // two separators named "Bass", 40-150 and 200-900 Hz: their `text` differs
```

- [ ] **Step 2: Build and run the four.** Expected: FAIL.
- [ ] **Step 3: Restructure `NumberRow`.** A `PropertyRow` is one line high, so the link's rows go under it. The control must stay the slot's first child, or reset, scrubbing and paste stop working:

```qml
Column {
    NodeRow {                      // forwards everything listed above
        fill: false                // the field leaves room for the button
        NumberField { width: parent.width - (link.visible ? link.width + 4 : 0) }
        IconButton { id: link; iconName: "link"; visible: root.drivable }
    }
    Loader { active: root.drive !== null; sourceComponent: DriveRows { } }
}
```

`drive` must read `nodeGraph.driveLines` before calling `driveFor`, since a method call alone is not reactive. The button is in the accent colour when linked. It opens `SourceMenu`; picking calls `addDrive`, which on a linked setting changes its source and keeps its numbers.

- [ ] **Step 4: Write `SourceMenu`.** Every node whose `outputKindFor` is `audio`, in model order: "Audio · whole track", "Bass · 40–150 Hz" (a negative low cut shows as 0). It calls `refresh()` as it opens.
- [ ] **Step 5: Write `VolumeRange`.** A track filled to `level`, the span between the handles marked, the two numbers under it. Drags follow `TimelinePanel`'s idiom. Values clamp to 0..1 and to the other handle.
- [ ] **Step 6: Write `DriveRows`,** indented under its row, from plain `PropertyRow`s. Not `NumberRow`s: `tst_ui` takes each of those for a property of the node. Guard every read of the drive with `?.`: it goes null a moment before the rows do.

| Row | Control | Help |
|---|---|---|
| the source's name | "×" button, tip "Remove link" | |
| At loudest | `NumberField` with the parent row's range, step and unit | "Where this setting goes when the source is loud. Lower than the setting itself makes it shrink on hits." |
| Volume range | `VolumeRange` on the source's `level` | "The volume that counts as quiet, and the volume that counts as loud. If quiet sections move as much as loud ones, turn down the Separator's auto-gain." |
| Rise | `NumberField` 0–1000 ms, step 5 | "Extra smoothing on the way up, on top of the source's own." |
| Fall | `NumberField` 0–2000 ms, step 5 | "Extra smoothing on the way down, on top of the source's own." |

When `!nodeGraph.hasAudio(drive.sourceId)`, an `InspectorNote` with `warning: true`: "%1 isn't connected to any audio, so nothing will move." Read `nodeGraph.connections` first so it reacts to rewiring.

- [ ] **Step 7: Run the full check.** Expected: `ui=0 rest=0`. Then `./scripts/build.sh --run`, link a Transform's Scale with a track playing, and look at it.
- [ ] **Step 8: Update `qml-kit.md`** and commit: `inspector: link a setting to an audio source`.

---

### Task 8: Dashed lines in the graph

**Files:**
- Create: `gui/graph/DriveLine.qml`
- Modify: `gui/graph/GraphLayout.qml`, `gui/graph/GraphCanvas.qml`, `gui/CMakeLists.txt`
- Test: `tests/tst_ui.cpp`
- Docs: `docs/3-components/editor-ui.md`, `docs/4-code/qml-kit.md`

**Interfaces:**
- Consumes: Task 4's `driveLines`; Task 7's `settingLabel`.
- Produces: `GraphLayout.driveEnds(from, to)` → `{ p1, p2, d1, d2 }` (`d` is +1 when the line leaves that card to the right, -1 to the left) and `GraphLayout.driveMid(ends)`; `DriveLine` with `required property var line` and read-only `text`.

- [ ] **Step 1: Write the failing test**

```cpp
void TestUi::dashedLinesFollowTheirNodes()
{
    // the separator drives scale, rotation and offsetY of one transform, in that order; the
    // transform sits more than a card's width to its right
    QQuickItem *line = itemsOf(item("GraphCanvas"), "DriveLine").value(0);
    QCOMPARE(itemsOf(item("GraphCanvas"), "DriveLine").size(), 1);
    QCOMPARE(line->property("text").toString(), QStringLiteral("scale, rotation +1"));
    // moving the transform's graphX by 80 moves the line's label by 40
    // editing `loudest` leaves the same DriveLine object there: no rebuild
    // selecting something else, then clicking the label, selects the transform
    NO_QML_WARNINGS();
}
```

- [ ] **Step 2: Build and run it.** Expected: FAIL, no `DriveLine`.
- [ ] **Step 3: Add the geometry.** Ends sit halfway down the cards' sides. With `dx = to.graphX - from.graphX`: `|dx| < nodeWidth` leaves and enters on the right, so stacked cards get a line that bows round them; otherwise the line runs between the facing sides. Control points are horizontal, `max(28, |p2.x - p1.x| * 0.4)` out from each end; the label sits at `(p1 + 3*c1 + 3*c2 + p2) / 8`.
- [ ] **Step 4: Write `DriveLine`,** modelled on `EdgeLink`: `portColor("audio")`, `ShapePath.DashLine`, `dashPattern: [4, 4]`, brighter when either end is selected. Its label is a `Tag`: the first two setting labels in lower case, then "+N". Clicking it sets `nodeGraph.selectedNodeId = line.toId`. The Repeater goes in `GraphCanvas` between the edges and the rubber band.
- [ ] **Step 5: Run the full check.** Expected: `ui=0 rest=0`.
- [ ] **Step 6: Update** both docs pages and commit: `graph: dashed lines for links`.

---

### Task 9: Example, decision record, and the real thing

**Files:**
- Create: `examples/bass-pulse.mvproj`, `docs/decisions/0026-a-drive-moves-a-live-value.md`
- Modify: `docs/decisions/README.md`, `docs/README.md`, `CLAUDE.md`, `README.md`, `docs/guides/build-and-run.md`, `docs/guides/testing-and-debugging.md`

- [ ] **Step 1: Write the example** (version 4, no image file). Background → Transform "Pulse" → Spectrum → Output, with the Spectrum on the usual Separator. A second Separator, "Bass" (40–150 Hz, `bandNormalization` 0), drives `scale` (loudest 1.12, range 0.30–0.80, fall 200 ms). A flat full-screen background shows no pulse, so make it a box: `sizeW` 0.6, `sizeH` 0.6, a colour that stands out from the canvas.
- [ ] **Step 2: Write ADR-0026** in the format of its neighbours. Context: a link must move a setting without editing it. Decision: a drive publishes to a live map, and the canvas reads only that. Rejected: writing the property, an audio port per node, and formulas that name nodes. Pinned by `everyDrivableSettingIsReadLive`, `aLiveValueIsNotAnEdit` and `driveSmoothingIsFrameRateIndependent`.
- [ ] **Step 3: Update `CLAUDE.md`.** A new invariant: "**The canvas reads `live.x`, never the setting itself**, for any decimal setting. *Silent* until somebody links it." with a link to ADR-0026. A table row for `src/document/Drive*` → `graph-rules.md`, and the two counts: 26 ADRs, 59 `.qml` files (check with `find gui -name '*.qml' | wc -l`).
- [ ] **Step 4: Update the remaining pages:** the same counts wherever they appear, the new tests in `testing-and-debugging.md`, and one line about links in the README's feature list.
- [ ] **Step 5: Run the full check and the export check.** Expected: `ui=0 rest=0`; 4 passed, 0 skipped.
- [ ] **Step 6: Try it for real,** in the app with a track:
  - open `bass-pulse.mvproj`, play, pause and seek
  - link an Image's Y position and a Blur's amount
  - rename the Separator, then delete it
  - save, reopen, and export a few seconds; compare the video with the preview at the same moments

  Report anything that could not be checked as not checked.
- [ ] **Step 7: Commit:** `audio links: example, ADR-0026, docs`.
