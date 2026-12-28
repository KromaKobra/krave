# Working on Krave

A desktop music visualizer: C++17 core, Qt Quick/QML front end built on Quilt, ffmpeg for
decode and encode. Scene graphs of typed nodes, previewed live and exported to video.

## Start here

**[`docs/README.md`](docs/README.md)** — the documentation index, organised on the C4 model
(Context → Container → Component → Code) with an "I want to…" table that routes you to the
right level for your task.

Do not read the whole tree. Enter at the scope matching your change:

| Task | Entry point |
|---|---|
| Add a node type | [`docs/guides/add-a-node-type.md`](docs/guides/add-a-node-type.md) |
| Add a property to a node | [`docs/guides/add-a-node-property.md`](docs/guides/add-a-node-property.md) |
| Change the audio analysis | [`docs/4-code/dsp-pipeline.md`](docs/4-code/dsp-pipeline.md) |
| Touch anything in QML | [`docs/4-code/qt-quirks.md`](docs/4-code/qt-quirks.md) **first**, then [`qml-kit.md`](docs/4-code/qml-kit.md) |
| Change what a remix does to the sound | [`docs/4-code/remix-pipeline.md`](docs/4-code/remix-pipeline.md) |
| Change the save format | [`docs/4-code/project-format.md`](docs/4-code/project-format.md) |
| Understand draw order | [`docs/4-code/render-list.md`](docs/4-code/render-list.md) |
| Make a release, or change what is in one | [`docs/guides/release.md`](docs/guides/release.md) |
| Know why something is so | [`docs/decisions/`](docs/decisions/README.md) — 35 ADRs |

## Where things are

`gui/` is all the QML, `src/` is all the C++, and a folder in either is a library.
→ [ADR-0024](docs/decisions/0024-cpp-in-src-qml-in-gui.md)

| Folder | Holds |
|---|---|
| `gui/` | the editor, QML module `krave`: `Main.qml`, `shell/`, `panels/`, `inspectors/`, `graph/`, `stage/` (what lies over the canvas), `controls/`, `theme/` |
| `gui/canvas/` | the picture, QML module `krave.canvas`: the preview and the exporter both draw it |
| `src/core/` | decode, remix, FFT, analysis, finding ffmpeg and an encoder. Qt Core only |
| `src/document/` | nodes, graph, render list, project, session. No Quick |
| `src/engine/` | playback, live analysis, export, the pictures on the cards, and `EditorContext`, what the QML binds to |
| `src/app/` | `main.cpp` |
| `packaging/` | `linux/` (the AppImage and the tar, launcher entry), `nix/` |

**Fedora and Arch are what has to work.** Windows and Nix files are kept in step, untested.

## Invariants — do not break these

Each is load-bearing, each has a record explaining why, and most fail loudly in `ctest` if
broken. The ones that fail *silently* are marked.

- **Smoothing is a time constant, never a per-frame factor.** Derive the blend factor as
  `1 - exp(-dt/tau)`. → [ADR-0010](docs/decisions/0010-smoothing-is-a-time-constant.md)
- **Never use `mapToItem` in a binding.** It is not binding-reactive: the result is correct
  on first paint and then *silently* never updates. In an event handler it is fine.
  → [qt-quirks](docs/4-code/qt-quirks.md)
- **Never use `drag.target` on a node card.** It destroys the `x: node.graphX` binding —
  the node moves on screen, nothing reaches the model, and it snaps back. *Silent.*
- **`SpectrumAnalyzer::setParams` must distinguish "rebuild buffers" from "a value
  changed".** It is called every frame; rebuilding unconditionally degrades attack/decay
  into a plain gain and stops auto-gain converging. *Silent, with a plausible picture.*
- **Never name a QML property or model role `layer`** — `QQuickItem::layer` is `FINAL`.
  Hence `layerObject` and `layerData`.
- **A `Loader` overwrites its item's `width`/`height`.** `LayerFrame`'s root therefore spans
  the canvas, which is why `frame.width` means the canvas, not the layer.
- **The canvas reads `live.x`, never the setting itself**, for any decimal setting. *Silent*
  until somebody links it. → [ADR-0026](docs/decisions/0026-a-drive-moves-a-live-value.md)
- **A wiggle is a function of the time in the track**, never something pushed along each frame, or
  the preview, a seek and an export stop agreeing. *Silent.*
  → [ADR-0030](docs/decisions/0030-a-wiggle-is-a-function-of-the-track.md)
- **So is a line of lyrics**, and of the speed the track is heard at. `LyricsLayerView`
  may take no time of its own: no animation, no `Qt.callLater`. *Silent* until a seek or an export.
  → [ADR-0032](docs/decisions/0032-a-line-of-lyrics-is-a-function-of-the-track.md)
- **And so are a text's glitch and light sweep** (`TextEffects.h`), so a glitch goes by chance in
  moments of a fixed length and never by counting hits. *Silent* until a seek or an export.
  → [ADR-0030](docs/decisions/0030-a-wiggle-is-a-function-of-the-track.md)
- **So is a particle**, and it is worked out in `particles.vert`. What its place is multiplied up from
  over time (the speeds, the direction, the spread, the depth, the box as it was set) may never be a
  live value, or a beat throws all of them across the picture. *Silent* until late in a track.
  → [ADR-0033](docs/decisions/0033-particles-are-a-function-of-the-track.md)
- **`NodeTypeSpec::visual` must agree with the class hierarchy** — `isVisual()` reads the
  flag, but `flatten` branches on `qobject_cast<VisualNode*>`. Nothing enforces this.
  *Silent.*
- **`topologyChanged` is for structure; `graphChanged` is for edits.** A drag writes
  `graphX` at 60 Hz; routing that to the render list strobes the canvas.
  → [ADR-0006](docs/decisions/0006-topology-vs-graph-changed.md)
- **`AudioEngine::buffer()` is the remixed track**, and every time in the editor is a time in it. The
  original is there for making the next remix only. → [ADR-0031](docs/decisions/0031-a-remix-is-a-new-track.md)
- **A remix is made in pieces of a fixed length**, never one that depends on the number of cores, or
  two computers export two different sounds. *Silent.*
- **Whether a separator's range is empty is asked of the track around the moment**, never of something
  that follows the frames, or a seek and an export disagree and the bars miss the first hit of a drop.
  *Silent.* → [ADR-0035](docs/decisions/0035-a-stand-in-asks-the-track.md)
- **What is on a `mask` port is never `stacked`**, and is drawn from a list of its own (`MaskNode::matte`).
  Hide it with `hideSource`, not `visible: false`, or its blurs are missing.
  → [ADR-0034](docs/decisions/0034-a-mask-cuts-each-layer-with-a-picture-of-its-own.md)
- **Node ids are never reused within a session.** Analyzer state is keyed by id.
  → [ADR-0007](docs/decisions/0007-node-ids-are-never-reused.md)
- **A drag of your own says when it starts and ends**: `history.begin(item)`,
  `history.end(item)`. Everything else is undone by itself; a drag that does not say takes fifty
  undos to reverse. *Silent.* → [ADR-0027](docs/decisions/0027-undo-remembers-the-project.md)
- **All geometry is normalized 0..1**, never pixels — preview and 4K export must agree.
  → [ADR-0019](docs/decisions/0019-normalized-geometry.md)
- **`.krv` must never contain an audio path.** It is a portable template; `session.json`
  holds machine state. → [ADR-0017](docs/decisions/0017-no-audio-path-in-project.md)
- **Every new `.qml` must be listed in `gui/CMakeLists.txt`** (`gui/canvas/CMakeLists.txt`
  for a layer view). All 92 are listed explicitly; there is no glob.
- **Do not write a control Quilt already has.** No colour, size or font literals outside
  `gui/theme/` either. → [ADR-0023](docs/decisions/0023-the-editor-is-built-on-quilt.md)
- **To copy an element, take `VisualizerCanvas.layerItem(row)`**, never something inside it, and hide
  a layer on that same item: a texture leaves out the item's own transform and visibility. *Silent*:
  the copy is in the wrong place. → [ADR-0028](docs/decisions/0028-an-elements-picture-is-a-copy.md)
- **How the graph looks is never written to the project**: not the look, not a position moved to
  suit one. → [ADR-0029](docs/decisions/0029-the-look-belongs-to-the-computer.md)
- **A card may not send a signal while it is being made or destroyed.** The render lists still hold
  deleted nodes then, and whoever hears it reads one. Queue it, as `ElementPictures::want` does.
- **Nothing in `gui/canvas/` imports Quilt, `krave` or a theme.** The exporter draws it with
  no editor around it.
- **Do not assume `libx264`.** Fedora's ffmpeg has none. Ask `ffmpeg::h264Arguments()`, which
  tries an encoder rather than trusting `ffmpeg -encoders`.
- **`krave` is the app's name to the desktop**: `setDesktopFileName()` in `main.cpp`,
  `krave.desktop` and `Icon=` have to agree, or Wayland shows a blank icon. *Silent.*
- **Never set `LD_LIBRARY_PATH` in the AppImage or the tar.** They bring their own libraries,
  and the system's ffmpeg, which Krave starts, would load those.
  → [ADR-0025](docs/decisions/0025-appimage-and-tar.md)
- **The editor can have several windows.** A modal dialog covers one of them; a shortcut
  belongs to one of them. New commands go in `gui/shell/Commands.qml`.

## If you change X, update Y

| Changed | Also update |
|---|---|
| `src/document/Node.h` | `docs/4-code/node-reference.md` |
| `src/core/SpectrumAnalyzer.*` | `docs/4-code/dsp-pipeline.md` |
| `src/core/Remixer.*` and its stages, `src/engine/RemixRenderer.*` | `docs/4-code/remix-pipeline.md` |
| `src/core/RemixSettings.h` limits | `gui/inspectors/AudioInspector.qml`, which has them as `minimum` and `maximum` |
| `third_party/signalsmith/` | its `README.md`, and `packaging/linux/THIRD-PARTY.md` if a license changes |
| `gui/canvas/BarLayerView.qml` geometry | `gui/canvas/SpectrumCurve.qml`, which places a curve, fluid bars and round bars where the bars would be |
| `gui/inspectors/LyricsMotionSection.qml` settings, or their defaults | `gui/controls/LyricsStyles.qml`, where a style is a value for every one of them |
| `gui/inspectors/ParticlesInspector.qml` settings, or their defaults | `gui/controls/ParticleStyles.qml`, where a style is a value for every one that makes the kind |
| `src/document/NodePorts.cpp` | `docs/4-code/graph-rules.md` (the port grid) |
| `src/document/Drive*` | `docs/4-code/graph-rules.md` (§ Drives) |
| `src/document/Snapshot.*`, `src/document/History.*` | `docs/4-code/graph-rules.md` (§ Undo) |
| `src/document/NodeClipboard.*` | `docs/4-code/graph-rules.md` (§ Copy and paste) |
| `src/document/RenderList.*` | `docs/4-code/render-list.md` |
| `Project.cpp` on-disk shape | `docs/4-code/project-format.md` **and bump `kFormatVersion`** |
| `src/engine/ExportController.cpp`, `src/core/H264Encoder.cpp` | `docs/4-code/export-pipeline.md` |
| `src/engine/ElementPictures.*`, `gui/stage/*` | `docs/3-components/editor-ui.md` (§ Pictures on the cards, § The canvas stage) |
| any `shaders/*` in `gui/` | `docs/4-code/shaders.md` |
| any new `.qml` | its `CMakeLists.txt` **and** `docs/4-code/qml-kit.md` |
| what a build needs | the lists in `scripts/build.sh` and `docs/guides/build-and-run.md`, `packaging/linux/Containerfile`, `packaging/nix/package.nix` |
| the version number | `CMakeLists.txt` and `packaging/nix/package.nix` |
| the Quilt version | `cmake/Quilt.cmake` **and** `packaging/nix/package.nix` |
| the Qt a release is built with | `packaging/linux/Containerfile` **and** `quilt_qt` in `cmake/Quilt.cmake` |
| a decision spanning files | a new ADR in `docs/decisions/` |

## How the docs are written

**Docs carry only what no single file can carry.** Class-local rationale stays in the
header comment, where an editor will see it — `Node.h` opens with a 30-line essay on why an
audio edge selects a *source*, and that is the right place for it. The docs carry
end-to-end flows, invariants spanning files, decision history, and navigation, and they
**link to `file:line`** rather than restating.

Do not copy header comments into markdown. That creates a second source of truth that rots.

Every page opens with a `**Sources:**` line. If you change those files, check that page.

Each ADR names **the test that pins it**. If you add a decision, name its test — or say
explicitly that none exists.

## Conventions

- Match the surrounding comment density. This codebase comments the *why*, at length, at
  the point of the decision. Follow that.
- `Q_PROPERTY(… MEMBER … NOTIFY changed)` for node properties — serialization and QML
  binding both come free from it.
- Build and test with `./scripts/build.sh --test`.

## Local notes

- **QML `console.log` prints nothing in this Qt build.** Debug via side effects — a visible
  property, a colour change. `qWarning` from C++ does work.
- **No command-line flags work.** `main.cpp` has no `QCommandLineParser`. The `--render`
  mode and `--audio` flag were removed in `5fa7fa8`; the README and
  `.vscode/launch.json` still reference them. See
  [Known discrepancies](docs/README.md#known-discrepancies).
