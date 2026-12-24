# Krave on Quilt — implementation plan

**Goal:** Krave's whole editor is drawn by [Quilt](https://github.com/KromaKobra/quilt)
v1.1.0: window, title bar, menus, docking, inspector, fields, buttons, tooltips, scroll
bars, icons and theme. Krave keeps no control of its own that Quilt already has.

**Architecture:** Krave's look becomes a Quilt `ThemeSpec` (the same Nocturne colours over
`QuiltLook`). The four panes become `DockPanel`s in a `DockArea`. Inspectors are Quilt
`Inspector`/`Section`/`PropertyRow` trees, one per node type, loaded for the selection.
The executable splits into a `kraveui` library plus `main.cpp`, so a test can load the
real QML.

**Tech stack:** C++17, Qt 6.8+, Quilt 1.1.0, CMake 3.21+.

**Request:** "Convert this entire app so that it is built completely on top of Quilt …
Construct a plan with phases, then implement."

## Global constraints

- Works with the **released** Quilt 1.1.0. A fix made in `../quilt` cannot reach Krave
  until a release has it, so nothing here may depend on one.
- Qt 6.8 stays the floor (the Windows presets use 6.8.3, Nix has its own Qt).
- Not touched: `VisualizerCanvas.qml`, `layers/`, shaders, DSP, export code, `.mvproj`.
  They are the product, shared with the exporter, and must stay free of theme and Quilt.
- Every invariant in `CLAUDE.md` still holds. The graph keeps its geometry and its mouse
  routing; only what it is drawn with changes.
- Every setting keeps its range, step, unit, condition, one-line help and long help.
- No commits. The user's staged changes stay as they are.

## Decisions

| Question | Decision | Why |
|---|---|---|
| Where Quilt comes from | The compiled v1.1.0 release when Qt is exactly 6.12.1 on Linux x86-64 or MSVC x64, otherwise its tagged source. A local checkout or an installed SDK wins over both. | Measured here: the release links against Fedora's Qt 6.12.1 and builds a test app in 2 s, against 22 s from source. It refuses any other Qt. |
| The theme's look | `QuiltLook` + Krave's palette, glyphs and a few named parts | Quilt documents this for "a theme that only wants other colours". A Look of our own would be a copy to maintain. |
| Document actions | Menus, plus Import and Export as buttons in the title bar | The two actions every session needs stay one click away. |
| Shortcuts | One `Command` per action, listed once; menus and per-window shortcuts both read that list | Panels can now live in other windows, where a main-window shortcut doesn't fire. |
| Default values | `NodeGraph::defaultValue(typeId, property)` in C++ | Gives Quilt's modified dot and "Reset to Default" the real C++ default. |
| Long help | In the row's right-click menu, as "About …"; the tooltip says so | Quilt's row has no slot for an info icon, and right-click is where it puts row actions. |

## Phase 1 — Build

- [x] `cmake/Quilt.cmake`: finds or fetches Quilt as decided above, both downloads pinned
      by SHA-256 or commit.
- [x] `src/app/CMakeLists.txt`: `kraveui` static library (engines, exporter, QML module
      `krave`, shaders); `krave` is `main.cpp` + `kraveui`. Resource paths don't change.
- [x] `EditorContext`: the one place that hands the C++ objects to QML, used by `main.cpp`
      and the test.
- [x] `NodeGraph::defaultValue`, with a test in `tst_graph`.
- [x] `tests/tst_ui.cpp`: loads `Main.qml` offscreen and fails on **any** QML warning.

**Done when** both routes build and all tests pass with the old UI still in place.

## Phase 2 — Theme and shell

- [x] `theme/`: `KraveTheme`, `KraveColors`, `KraveLook`, `Glyphs.js`; `Appearance.qml`
      singleton owns the theme, so it outlives every window. `Theme.qml` and `Icons.qml` go.
- [x] `shell/`: `Command`, `Commands`, `CommandShortcuts`, `EditorTitleBar`, `PanelWindow`.
- [x] `Main.qml`: frameless Quilt window, title bar, `DockArea` with Graph, Canvas (not
      closable), Properties and Timeline; layout remembered; View menu reopens and resets.
- [x] `controls/`: `AppDialog`, `NoteDialog`, `Tag`, `NoticeBar` rebuilt on Quilt parts.

## Phase 3 — Panels

- [x] Graph: cards, ports, edges on Quilt parts, icons, labels and tips; Quilt add-menu;
      a press in the graph takes the keyboard.
- [x] Canvas and Timeline on Quilt controls.
- [x] Export, error and rename dialogs.

## Phase 4 — Inspectors

- [x] Row types that bind one node property to one Quilt field: `NumberRow`, `CheckRow`,
      `SwitchRow`, `ChoiceRow`, `ComboRow`, `ColorRow`, over a shared `NodeRow`.
- [x] One inspector per node type, loaded for the selection.
- [x] Delete the old `controls/`.
- [x] `tst_ui`: every node type shows its rows; editing a row writes the node; reset
      restores the C++ default; every property the old inspectors edited still has a row.

## Phase 5 — Verify

- [x] Screenshots of the real app on a virtual display: main window, each inspector, menus,
      dialogs, a popped-out canvas.
- [x] An export of a short track matches one from before the change, frame for frame.
- [x] Build from source as well as from the release.

## Phase 6 — Documents and packaging

- [x] ADR-0023 (the editor is built on Quilt), `qml-kit.md`, `editor-ui.md`,
      `qt-quirks.md`, the guides, `docs/README.md`, `README.md`, `CLAUDE.md`.
- [x] `nix/package.nix`: Quilt's source as a fixed input, since the sandbox has no network.
  *Written and its hash checked, but never built: there is no Nix on the machine this was
  done on.*

## Review focus

Inputs no ordinary test reaches, and what should happen:

1. Delete or Space pressed while a number field has the keyboard: the field keeps it. The
   node is not deleted and playback does not start.
2. A panel popped out during an export: it cannot change the graph being exported.
3. The canvas popped out and brought back: it keeps drawing, blur nodes included.
4. The selected node deleted, or a project opened, while its inspector is showing.
5. A saved layout with every closable panel closed: the View menu brings them back.
