# ADR-0023 — The editor is built on Quilt, and duplicates nothing it has

**Status:** Accepted · **Source:** `cmake/Quilt.cmake`, `gui/theme/`, `gui/shell/` · **Pinned by:** `tst_ui`, as a whole: `loadsWithoutWarnings`, `everyPropertyHasARow`, `everyCommandWithKeysHasItsShortcut`, `theCanvasSurvivesBeingPoppedOut`

## Context

Krave drew its own controls: fifteen files of buttons, sliders, fields, tooltips and scroll
bars, plus a `Theme` and an `Icons` singleton. They were adequate, and every one was
Krave's to maintain — keyboard handling, accessibility, disabled states, the lot.

Quilt is a UI kit with the same aims (dense, dark, for editors) and more of it: docking with
pop-out windows, a property grid, a title bar with menus. Kroma Player already runs on it.

## Decision

Quilt provides the window, the docking, the controls, the inspector, the menus and the
icons. Krave keeps only what Quilt has no equivalent of, and that is drawn from Quilt's
parts.

- **No local copy of anything Quilt has.** The old kit was deleted, not wrapped. A wrapper
  keeps the old API alive, and with it the question of which one to use.
- **The look is a theme, over Quilt's own look.** `KraveLook` starts from `QuiltLook` and
  changes two parts, so a control Krave says nothing about still looks finished.
- **Defaults come from C++.** Quilt's rows show which values were changed and can reset
  them. `NodeGraph::defaultValue` answers from an untouched node, so the defaults stay in
  one place: the member initializers in `Node.h`.
- **One list of commands.** `Commands.qml` feeds the menus, the buttons and the keyboard.
  A panel can now be in a window with no menu bar, so shortcuts could no longer belong to
  the main window.
- **The canvas is out of bounds.** Nothing in `gui/canvas/` imports Quilt or any theme.
  The exporter draws it with no editor around them, and a theme change must
  not be able to alter a rendered video. → [ADR-0024](0024-cpp-in-src-qml-in-gui.md)

### Where Quilt comes from

A compiled release if it was built for exactly the Qt in use, and otherwise the same
version's source, built along with Krave. The compiled one saves about twenty seconds, but
its libraries hold QML compiled against one Qt's private API, so it cannot be the only
route. Both are pinned, by checksum and by commit. → [`cmake/Quilt.cmake`](../../cmake/Quilt.cmake)

## Consequences

Panels can be moved, stacked, closed and popped out, and the layout is remembered.

**There can now be more than one window**, which three things had to be built around:
modality covers one window only, so an export disables the panels as well as covering them;
shortcuts exist once per window; and the theme lives in a singleton that outlives them all.

`krave_gui` is a library, with the executable just `main.cpp` over it, so that a test can load
the real `Main.qml`. The QML had never been covered by a test. A mistyped property is one
line on stderr and a control that does nothing, so `tst_ui` fails on *any* QML warning.

The first build needs the network, to fetch Quilt.

### What was given up

Quilt's number field fills from the left. The old slider could fill from a zero in the
middle, which read a little better for arc, offset and scale.

## Revisiting it

Moving to another Quilt is the block at the top of `cmake/Quilt.cmake`, the pin in
`packaging/nix/package.nix` and the Qt in `packaging/linux/Containerfile`, then `tst_ui`. If Quilt lacks something, the first choice is to add it
there; `gui/controls/` is for what only Krave would want.

To test an unreleased Quilt, configure with
`-DFETCHCONTENT_SOURCE_DIR_QUILT=/path/to/quilt`.
