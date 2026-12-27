# Glitch and Light Sweep for Text — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Two switches on the Text node: a glitch that can follow the music, and a streak of light that crosses the letters every few seconds.

**Architecture:** Two pure functions in `krave_document` say, from the time in the track alone, how the text is torn and where the streak is. `TextNode` publishes both, told the time by `SpectrumEngine::moveTo` like a wiggle. `TextEffects.qml`, loaded only while a switch is on, takes the text as a texture and draws both effects in one shader.

**Tech Stack:** C++17, Qt 6.8+, QML, GLSL 440 through `qt_add_shaders`, Qt Test.

**Spec:** [`docs/superpowers/specs/2026-12-26-text-glitch-and-light-sweep-design.md`](../specs/2026-12-26-text-glitch-and-light-sweep-design.md)

## Global Constraints

- What is on screen depends on the time in the track and the settings. Nothing is kept from the frame before, nothing is a QML animation.
- Both switches are off by default, and then a text is drawn by the same single `Text` item as today.
- New `TextNode` properties and defaults: `glitchEnabled` false, `glitchAmount` 0.5, `glitchOften` 0.25, `glitchSplit` 0.09; `sweepEnabled` false, `sweepEvery` 4 s, `sweepTakes` 1 s, `sweepWidth` 0.15, `sweepColor` `#ff5fa2`, `sweepGlow` 0.6.
- Can be linked: `glitchAmount`, `glitchOften`, `glitchSplit`, `sweepWidth`, `sweepGlow`. Cannot: `sweepEvery`, `sweepTakes`. The canvas reads `live.x` for the first five.
- Nine slices, a new tear 20 times a second, moments of half a second. All texts share the pattern. Randomness is written out, not the library's.
- `gui/canvas/` imports QtQuick only. Sizes are fractions of the font size or of the written line. `Project::kFormatVersion` stays 4.
- New `.qml` in its `CMakeLists.txt`; text through `qsTr`; comments say why, at the density around them.
- **Branch:** `worktree-text-effects`, in its own worktree. Particles are being built in the main checkout and touch `Node.h`, `SpectrumEngine.cpp` and `gui/canvas/CMakeLists.txt` too: keep edits there small.

**Build:** `cmake --build --preset linux-debug`. **On a display:** `QT_QPA_PLATFORM=xcb xvfb-run -a build/linux-debug/bin/tst_canvas [testName]`; a skip there is a failure. `tst_ui` takes 2½ minutes in one go: run its functions in several processes at once.

## Review Focus

1. Amount, How often or Width driven or typed out of range (below 0, above 1, width 0) → clamped; no slice flies off, no division by nothing. (Task 2)
2. Takes longer than Every, Every of 0, a time before 0 → a streak that is always somewhere sensible. (Task 1)
3. An empty text, or one with several rows → nothing and no warning; the tear and the streak cover all rows. (Task 2)
4. Font size linked to the music while an effect is on → no new texture every frame. (Task 2)
5. A half-transparent text (the artist is `#d0ffffff`), turned or blurred, with an effect on → as see-through as before. (Task 2)

---

### Task 1: What happens when

**Files:** create `src/document/TextEffects.{h,cpp}`; modify `src/document/CMakeLists.txt`, `Node.h`, `Node.cpp`, `src/engine/SpectrumEngine.cpp` (`moveTo`); test `tests/tst_graph.cpp`, `tests/tst_project.cpp`, `tests/tst_ui.cpp`.

**Produces:**
- `struct Tear { double chance; QList<qreal> slices; }` and `Tear tearAt(double seconds)`: `chance` 0..1, the same for a whole half second; `slices` nine values in -1..1, 0 for one that stays, new every 1/20 s.
- `double sweepAt(double seconds, double every, double takes)`: 0..1 while a streak crosses, -1 while it waits.
- On `TextNode`: the ten settings; `STORED false` readable `qreal glitchChance`, `QList<qreal> glitchSlices`, `qreal sweepAt`, all `NOTIFY effectsMoved`; `void effectsTo(double seconds)`.

- [ ] Failing tests in `tst_graph`: `aTearDependsOnTheTimeAlone` (60 Hz, 24 Hz and a jump agree; the chance holds within a half second and the slices within a twentieth; nine slices, each within 1, some 0 and some not; pinned numbers for one moment), `aShareOfTheMomentsGlitches` (of 4000 half seconds, 25 % ± 3 have a chance below 0.25), `aStreakCrossesAndWaits` (every 4, takes 1: 0 at 0 and 4 s, 0.5 at 0.5 and 4.5, -1 at 1 and 3.9; takes 9 of 4 counts as 4; every 0 and seconds -1 give -1..1 and finite), `textEffectsAreNotAnEdit` (paused: one `effectsMoved`; never `changed`; with both off, none at all).
- [ ] `onlyThePictureCanBeDriven` gets `text`: background's, `fontScale` and the five.
- [ ] `tst_project`: `textsRoundTripTheirEffects`, every one of the ten off its default.
- [ ] `tst_ui`: `anExportShowsTheSameEffects` (preview by a time source and `renderFrameSync` agree at five times), after `anExportShowsTheSameLines`.
- [ ] Implement; run the three; commit.

### Task 2: Drawing it

**Files:** create `gui/canvas/TextEffects.qml`, `gui/canvas/shaders/text_effects.frag`; modify `gui/canvas/TextLayerView.qml`, `gui/canvas/CMakeLists.txt`; test `tests/tst_canvas.cpp`.

**Consumes:** the `TextNode` properties of Task 1.
**Produces:** `TextEffects { required property Text words; required property var node }`, placed over `words` in the same parent. It hides `words` while it exists.

How it is drawn: a `ShaderEffectSource` of `words` with a `sourceRect` that reaches past the item for the tears and the glow, its corner on a whole canvas pixel (or the letters blur), its size in steps of 64 (or a linked font size makes a texture a frame). The shader builds the lit picture at a point (letters mixed with the streak's colour, its glow behind them from `LyricsBlur`), and reads it three times, a split apart, at the place the slice came from. Red from one, green from the next, blue from the last, alpha the largest.

- [ ] Failing tests in `tst_canvas`: `effectsThatAreOffCostNothing` (no `TextEffects` item; one appears with either switch), `anEffectAtRestChangesNothing` (glitch on in a moment that is out, streak waiting: largest difference to both off ≤ 3; also at a half-transparent colour, a turned box, an uneven position), `aGlitchTearsTheLine` (in: differs, nothing lit is lost at the box's edges, no pixel brighter than the text; `glitchOften` 0 or `glitchAmount` 0: does not), `aStreakLightsWhereItIs` (white text, no glow, half way: pixels in the middle take the colour, those at both ends are untouched; right-aligned text in a wide box: the streak is on the text), `effectsTakeAnyValue` (amount and often -1 and 9, width 0 and -1, split 5, an empty text, two rows: no warning, no crash, and the text is still there), `aSizeThatFollowsTheMusicKeepsItsTexture`.
- [ ] `everyDrivableSettingMovesThePicture`: a text with both on, at a moment that has a tear and a streak.
- [ ] Implement; run offscreen and on a display; look at pictures of both at 1080p; commit.

### Task 3: The settings, an example and the documentation

**Files:** modify `gui/inspectors/TextInspector.qml`, `gui/graph/NodeTypes.qml` (`settings`); create `examples/kaylec-vis6.krv`; documentation: `node-reference.md`, `shaders.md`, `qml-kit.md`, `rendering.md`, `document-model.md`, ADR-0030 (one more thing it covers), `CLAUDE.md` (the invariant and the count of `.qml` files), and wherever else counts appear.

Labels: Glitch, Glitch amount, How often, Colour split; Light sweep, Every, Takes, Streak width, Streak colour, Streak glow. Rows show while their switch is on. Ranges: 0–1, but for split 0–0.5, Every 0.5–30 s, Takes 0.1–10 s, width 0.02–1.

- [ ] `everyPropertyHasARow`, `everyDrivableSettingOffersALink`, `everyEditInTheInspectorIsOneUndo` fail for the new settings; write the sections; they pass.
- [ ] `kaylec-vis6.krv`: `kaylec-vis5` as committed, both effects on for nodes 25 and 26, amount 0 linked to node 28 (Kick) with 1 at the loudest, quiet and loud at 0.52 and 0.92 as its other links. Nothing else differs.
- [ ] The documentation.
- [ ] Every older example draws exactly the pixels it did before the branch.
- [ ] `kaylec-vis6` against `kaylec-vis5`: frames per second in a release build, three runs each, taking turns.
- [ ] Export a few seconds of `kaylec-vis6` and compare frames with the preview at the same moments.
- [ ] Everything, offscreen and on a display. The spec, line by line. Commit.
