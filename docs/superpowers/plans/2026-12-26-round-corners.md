# Round Corners on an Arc — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A checkbox that rounds the corners of bars matching the arc, and the inside corners between them where they touch.

**Architecture:** `spectrum_curve.frag` gets a third kind of outline beside the curve and fluid bars: the distance to the row of bars, corners included. `BarLayerView` hands over to it through the `SpectrumCurve` it already loads. Corner radius is first made to scale with the picture, so that preview and export agree.

**Tech Stack:** C++17, Qt 6.8+, QML, GLSL 440 through `qt_add_shaders`, Qt Test.

**Spec:** [`docs/superpowers/specs/2026-12-26-round-corners-design.md`](../specs/2026-12-26-round-corners-design.md)

| Phase | What you can see at the end of it |
|---|---|
| 1 | Existing round bars look the same in the preview and in the video |
| 2 | The checkbox, and separate bars with round tops on an arc |
| 3 | Touching bars join, with inside corners rounded inward |
| 4 | Checked on a real project, by eye and in an export |

## Global Constraints

- New property: `roundCorners`, `bool`, default `false`, label "Round corners". `kFormatVersion` stays 4.
- It acts only with `shape` bars, `orientation` linear, `|arc| >= 0.005` and `barsMatchArc` on.
- Bars join at `barWidthRatio >= 1`.
- The canvas reads `live.cornerRadius`, never the setting. Nothing in `gui/canvas/` imports Quilt or `krave`.
- Comments say why, at the density of the file around them.
- **Branch:** `round-corners`, from `main`, **in its own worktree**: the lyrics work is under way in the main checkout and touches some of the same files. Nothing staged there is part of this. Copy this plan and its spec over, and put them in the first commit.

**Build:** `cmake --build --preset linux-debug`
**Everything:** `./scripts/build.sh --test`. It runs offscreen, where **every test of a shader skips itself.**
**On a display:** `QT_QPA_PLATFORM=xcb xvfb-run -a build/linux-debug/bin/tst_canvas [testName]`, and `tst_ui` likewise. A skip there is a failure.

## Review Focus

- Silence, or nothing plugged in → an even strip with no bumps; nothing at all. (Task 3)
- A corner radius below 0 or far too large, a bar width of 3: typed, or driven there by the music → square, as round as fits, solid. (Task 3)
- Only one bar, as when a spectrum is wired straight to the Audio node → one round bar. (Task 2)
- Low bands with nothing in them, left out at the edge → the gap stays, and the bar beside it ends like the last in a row. (Task 2)
- A half-transparent colour with touching bars → one even tone, with no seams or darker overlaps. (Task 3)

## Files

| File | Change |
|---|---|
| `gui/canvas/VisualizerCanvas.qml` | `projectHeight`, `pixelScale` |
| `gui/canvas/BarLayerView.qml` | Scaled `cornerRadius`; when to hand over to the shader |
| `gui/canvas/SpectrumCurve.qml`, `shaders/spectrum_curve.frag` | The rounded bars |
| `gui/panels/CanvasStage.qml`, `gui/stage/PictureTaker.qml`, `src/engine/ExportController.cpp` | Tell the canvas the project's height |
| `src/document/Node.h`, `gui/inspectors/SpectrumInspector.qml` | The setting and its row |

---

## Phase 1

### Task 1: Corner radius scales with the picture

**Produces:**

```qml
// VisualizerCanvas
/// The height of the project's canvas, which a setting in pixels is in pixels of. 0: this item's own.
property real projectHeight: 0
readonly property real pixelScale: projectHeight > 0 ? height / projectHeight : 1
// BarLayerView
property real pixelScale: 1           // bound in VisualizerCanvas's barsComponent
readonly property real cornerRadius   // live.cornerRadius * pixelScale, never below 0; 0 without layerData
```

- [ ] **Failing test**, `tst_canvas::cornersKeepTheirShareOfThePicture`: a spectrum with `cornerRadius` 24, `arc` 0.3 and eight bands, canvas 320 × 180. Over every `QQuickRectangle` below `frameAt(canvas, 0)` that has a radius:

```cpp
canvas->setProperty("projectHeight", 1080.0);  // radii are all 4
canvas->setSize(QSizeF(1920, 1080));           // all 24
canvas->setProperty("projectHeight", 0.0);
canvas->setSize(QSizeF(320, 180));             // all 24: a canvas that was told nothing
```

- [ ] **Failing test**, `tst_ui::everyCanvasKnowsTheProjectsHeight`: every `VisualizerCanvas` in the canvas panel, the one in `PictureTaker` included, has `projectHeight == project.canvasHeight()`.
- [ ] **Failing test**, `tst_ui::anExportRoundsCornersLikeThePreview` (`NEEDS_A_DISPLAY`, skips without ffmpeg; track and exporter as in `anExportedFrameHasNoMarks`). A spectrum wired straight to the Audio node is one bar: `sizeW`, `sizeH`, `barWidthRatio` 1, `posX`, `posY`, `minHeight`, `maxHeight` 0.5, `cornerRadius` 24, solid white, alone over black. Export at 320 × 180 and take the first frame as a PNG through ffmpeg. The bar's corner is at (0, 90) and 4 px round, not 24:

```cpp
QVERIFY(frame.pixelColor(0, 90).value() < 100);
QVERIFY(frame.pixelColor(3, 93).value() > 160);
```

- [ ] Run all three (the last on a display). Expected: FAIL.
- [ ] Implement. All three places in `BarLayerView` that read `live.cornerRadius` use `cornerRadius` instead (`view.cornerRadius` in `FanBars`). `CanvasStage` binds `project.canvasHeight`, `PictureTaker` takes `taker.picture.projectHeight`, and `buildScene()` sets it beside `canvasColor`, from the project and not from `m_height`.
- [ ] Run again, then everything. Expected: PASS.
- [ ] Docs: ADR-0019 (`cornerRadius` is in pixels of the project's canvas, and the first two tests above pin it), `node-reference.md` § Shape, `export-pipeline.md` § The offscreen scene.
- [ ] Commit `corner radius looks the same in the preview and the video`.

---

## Phase 2

### Task 2: The checkbox, and round tops

**Consumes:** `BarLayerView.cornerRadius`.

**Produces:**

```qml
// BarLayerView: bars, curved, barsMatchArc and roundCorners. asCurve is true for these too, so that
// the Loader makes the SpectrumCurve and the fans make no bars.
readonly property bool roundBars
// SpectrumCurve, uniforms (also at the end of the shader's block, in this order)
property real rounded   // 0 or 1
property real corner    // view.cornerRadius
```

```glsl
/// How far outside a bar `tip` high a fragment is, `x` from its middle and `up` from the base line.
/// The corner is min(corner, halfBar, tip). The bottom is square, and `main` cuts it off.
float barDistance(float x, float up, float tip, float halfBar);
/// The same for the row, between bar `i` and the next. `tips` has the heights of the two, below 0
/// for one that is not drawn.
float roundedDistance(float f, float up, float slot, vec2 tips);
```

- [ ] **Failing tests** for the setting:
  - `tst_project::roundTripPreservesEveryProperty`: push `roundCorners` to `true`.
  - `tst_ui::roundCornersIsOfferedWhereItWorks`, by the `visible` of two rows of the spectrum's inspector:

| State | `roundCorners` | `cornerRadius` |
|---|---|---|
| new node; or `arc` 0.3 | hidden | shown |
| `arc` 0.3, `barsMatchArc` | shown | hidden |
| and `roundCorners` | shown | shown |
| and `shape` "curve" | hidden | hidden |
| `shape` "bars", `orientation` "radial" | hidden | shown |

- [ ] **Failing test**, `tst_canvas::roundBarsStandWhereSquareOnesDo` (display). Rows: `arc` ±0.6 × growing up, hanging, both ways × `barWidthRatio` 0.7, 1, 1.2. `sizeW` 0.6, `sizeH` 0.3, `cornerRadius` 0, 16 bands of uneven heights, `activeFrom` 2, gradient, `reactiveBrightness` 0.5. Draw with `roundCorners` off and on:
  - Whatever is lit in one has something lit within two pixels in the other, all but 0.2%. This is the comparison in `aCurveStandsWhereTheBarsWould`; move it into a helper that both use.
  - At width 0.7, a pixel with only lit ones within two pixels of it, in both pictures, has the same colour to 12 of 255 a channel.
  - After `clearFrame()` the picture is empty.
- [ ] **Failing test**, `tst_canvas::roundCornersRoundTheTops` (display). `arc` 0.01, which is bent but under 2 px from straight at this size; 320 × 180, `sizeW` and `sizeH` 1, `minHeight` 0.1, `maxHeight` 1, `barWidthRatio` 0.5, `cornerRadius` 10, solid white. Move `heightAt` out of the fluid test to share it. With `{0, 0, 0, 0.5, 0.5, 0, 0, 0}`:

```cpp
QVERIFY(qAbs(heightAt(two, 140) - 99) <= 3);
for (const int side : {131, 148})
    QVERIFY(heightAt(two, side) < 97 && heightAt(two, side) > 88);
QCOMPARE(heightAt(two, 160), 0);                      // a gap, down to the base line
QVERIFY(two.pixelColor(132, 174).value() > 200);      // square at the bottom
```

  And one bar alone, `{0.5}`: 99 ± 3 at x = 160, lower than that by 2 or more at x = 82, and 0 at x = 70.
- [ ] Run them. Expected: FAIL.
- [ ] Implement:
  - `Node.h`: `Q_PROPERTY(bool roundCorners MEMBER m_roundCorners NOTIFY changed)` after `barsMatchArc`.
  - Inspector: a `CheckRow` below "Bars match arc". Info: "Rounds the tops of the bars, and the inside corners where a bar touches a shorter one. Corner radius sets how much." "Bars match arc" loses its "Corner radius is ignored."
  - The level texture's blue channel is 1 for a bar that is drawn (`barActive`) and 0 for one that is not. The curve and fluid bars ignore it.
  - `roundedDistance`: `halfBar` is `0.5 * slot * clamp(barWidth, 0.05, 2.0)`, and the result the smaller of the two bars'. `slot` is `stretch / barCount`. A bar's height is `max(1, restLength + (fullLength - restLength) * level)`.
  - `main`: the cut at both ends of the row (`min(u, 1.0 - u)`) is not for these. Bars wider than their slot reach past it. `marginX` and `marginY` grow by that much: `max(0, barWidthRatio - 1) / 2 * theta / count * (arcRadius + extent)`.
  - Colour: that of the nearest bar, by its own index and its own level, as `barColor` does.
- [ ] Run again, then everything, then all of `tst_canvas` on a display. Expected: PASS.
- [ ] Docs: `node-reference.md` (the new row, `barsMatchArc`, `cornerRadius`), `shaders.md` (a "Round bars" section), `rendering.md` (§ Where the traps are: bars at the edge are left out here, not at rest).
- [ ] Commit `bars that match the arc can have round corners`.

---

## Phase 3

### Task 3: Inside corners

**Consumes:** `roundedDistance`, `barDistance`, `heightAt`.

**Produces:** `float stepDistance(float x, float up, float hi, float lo, float r)`.

Everything between the middle of one bar and the middle of the next is a single step down, so the two bars the shader has are enough. This was tried out at widths 0.7 to 1.9 and radii 0 to 60; the edge is clean in all of them.

```glsl
/// How far outside a step a fragment is, from a bar `hi` high down to one `lo` high. `x` is measured
/// from the tall one's side, towards the short one. Two arcs of one radius: a quarter turn each, or
/// where the step is too low for that, as much of it as gives a soft S.
float stepDistance(float x, float up, float hi, float lo, float r)
{
    float drop = hi - lo;
    if (drop >= 2.0 * r) {
        vec2 q = vec2(x + r, up - hi + r);
        float tall = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
        return joined(tall, up - lo, r);
    }
    float a = sqrt(max(r * drop - 0.25 * drop * drop, 0.0));
    if (x < -a)
        return up - hi;
    if (x > a)
        return up - lo;
    return x < 0.0 ? length(vec2(x + a, max(up - hi + r, 0.0))) - r
                   : r - length(vec2(x - a, min(up - lo - r, 0.0)));
}
```

- [ ] **Failing test**, `tst_canvas::touchingBarsRoundInwardToo` (display). As in `roundCornersRoundTheTops`, with `barWidthRatio` 1, so that bar 3 spans 120 to 160:

```cpp
const QImage one = draw({0, 0, 0, 0.5f, 0, 0, 0, 0});
QVERIFY(qAbs(heightAt(one, 140) - 99) <= 3);
QVERIFY(heightAt(one, 122) < 98 && heightAt(one, 122) > 90);  // rounded outward
QVERIFY(heightAt(one, 118) > 21 && heightAt(one, 118) < 30);  // and inward beside it
QVERIFY(qAbs(heightAt(one, 104) - 18) <= 2);
```

  Then, each with its own bands or setting:
  - **A soft S:** levels 0.5 and 0.55 side by side; no two neighbouring columns between their middles differ by more than 3 px.
  - **No seams, one tone:** `colorA` white at half alpha, widths 1 and 1.2; every pixel between 3 px above the base line and 3 px below the outline (found in the opaque picture) is within 3 of 255 of the others.
  - **Overlap:** at width 1.2 the bar reaches 4 px further: `heightAt(118) > 80`.
  - **Silence:** all levels 0; columns 10 to 309 are 18 ± 2 high.
  - **Wild values:** `cornerRadius` -5 draws what 0 does. 500 leaves the middle of bar 3 at 99 ± 3. `barWidthRatio` 3 leaves no dark pixel inside the outline.
  - **Linked to music:** `setDriven` and `setLive` on `cornerRadius` change the picture.
  - **Colour:** with a gradient, the middle of bar 3 is within 12 of what square bars have there, and half way to bar 4 lies between the two.
- [ ] Run it. Expected: FAIL at x = 118.
- [ ] Implement in `roundedDistance`: with `barWidth >= 1` and both bars drawn, return `stepDistance` with `x` = distance from the taller bar's middle, less `halfBar`, and `r = max(min(corner, slot - halfBar), 0.01)`. Otherwise as in Task 2. Colour of joined bars: `t` from `s`, and the level `mix(b, c, smoothstep(0.0, 1.0, f))`; beside a bar that is not drawn, the other one's.
- [ ] Run again, then everything, then all of `tst_canvas` on a display. `roundBarsStandWhereSquareOnesDo` must still pass at widths 1 and 1.2. Expected: PASS.
- [ ] Docs: `shaders.md` § Round bars gets the step, why two bars are enough, and why it is one radius for both corners; `node-reference.md` (`barWidthRatio`: from 1 up, round bars join).
- [ ] Commit `touching bars have round inside corners`.

---

## Phase 4

### Task 4: On a real project

- [ ] `./scripts/build.sh --test`, and all of `tst_canvas` and `tst_ui` on a display. Expected: no failures, and no skips on the display but those that name something this machine lacks.
- [ ] Copy `examples/kaylec-vis5.krv` from the main checkout, where it is staged and not committed yet, to a temporary folder and tick **Round corners** on its three spectrums, `cornerRadius` 6. It has widths 1, 1.12 and 1.2, which is the case this is for. Look at it with a track playing: the outlines stay even around the main bars, nothing flickers, and the fps readout is no lower than with **Draw as** on Curve.
- [ ] Export ten seconds at 1920 × 1080 and at 3840 × 2160. The same frame from both, scaled to one size, looks the same as the preview.
- [ ] Show the person who asked for this a picture of both. The examples in the repository stay as they are.
