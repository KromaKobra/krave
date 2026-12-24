# ADR-0024 — C++ in `src/`, QML in `gui/`, and the canvas a module of its own

**Status:** Accepted · **Source:** `CMakeLists.txt`, `gui/CMakeLists.txt`, `gui/canvas/CMakeLists.txt`, `src/engine/CMakeLists.txt` · **Pinned by:** `tst_canvas::drawsEveryVisualNodeByItself`

## Context

Everything but the audio analysis was in `src/app`: the document model, the engines,
`main.cpp`, the shaders, and four levels down, 55 QML files. One `CMakeLists.txt` built all
of it. The folder said nothing about what depended on what.

Splitting the QML from the C++ meets one obstacle. The exporter is C++, and it loads
`VisualizerCanvas.qml`. Were all the QML one module, the engine would need the editor and the
editor the engine.

## Decision

- **`src/` is C++ and `gui/` is QML.** No exceptions in either direction, so there is never a
  question of where a file goes.
- **A folder is a library.** `src/core`, `src/document`, `src/engine`, `gui/canvas` and `gui`
  each build one, named after it, and `src/app` is `main.cpp`. The root `CMakeLists.txt` lists
  them in the order they build on each other.
- **The canvas is its own QML module, `krave.canvas`.** It is what the editor and the exporter
  share, and it links Qt Quick and nothing else. So `src/engine` depends on the picture and not
  on the editor, and the graph has no loop.

```
core ← document ← engine ← gui ← app
                    ↑        ↑
                    └ canvas ┘
```

- **`packaging/` is everything about installing**, a folder per system. The logo stays in
  `assets/`, once, for the packages and the program both.

## Consequences

A file's path in `gui/` is its path in the module. The old build stripped a `qml/` prefix from
each file with a loop, and that is gone.

"The canvas imports neither Quilt nor a theme" ([ADR-0023](0023-the-editor-is-built-on-quilt.md))
was a rule to remember. `tst_canvas` is a program that contains the canvas and no Quilt, so now
a file that breaks the rule fails to load there.

The four QML singletons moved from the module's root to the folder each belongs to. That is
invisible to the files using them: `import krave` finds a type wherever it is.

A shader or canvas URL now has `canvas/` in it: `qrc:/qt/qml/krave/canvas/…`.

### What was left alone

The C++ namespace is still `mv` and the environment variable `MV_FFMPEG`. Neither is a file,
and the second is something people have set.

## Revisiting it

If a second program ever needs the editor without the engines — a viewer, say — the thing to
split is `src/engine`, which holds playback and export together because nothing has yet wanted
one without the other.
