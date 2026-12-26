# 2 · Containers — the units and the thread model

**Sources:** `CMakeLists.txt`, `src/*/CMakeLists.txt`, `gui/CMakeLists.txt`, `gui/canvas/CMakeLists.txt`, `tests/CMakeLists.txt`, `cmake/Quilt.cmake`, `src/app/main.cpp`, `src/engine/EditorContext.cpp`, `src/core/AudioDecoder.cpp`, `src/engine/SpectrumEngine.h`, `src/engine/AudioEngine.cpp`

Zooming in one level from [1 · Context](../1-context/README.md): the single Krave box
splits into five static libraries, a small executable over them, and an external
subprocess. Each is one folder: **`src/` is the C++, `gui/` is the QML.**
→ [ADR-0024](../decisions/0024-cpp-in-src-qml-in-gui.md)

---

## The containers

```mermaid
graph TB
    main["<b>krave</b> — executable · src/app<br/>main.cpp: session restore, the icon, then the window"]

    krave_gui["<b>krave_gui</b> — static library · gui<br/>QML module 'krave': the editor.<br/>65 .qml files + 3 compiled shaders"]

    quilt["<b>Quilt</b> — fetched dependency<br/>window, docking, controls, inspector, theming"]

    krave_engine["<b>krave_engine</b> — static library · src/engine<br/>AudioEngine · SpectrumEngine · ExportController ·<br/>ElementPictures<br/>EditorContext, which wires them together<br/><br/>Qt Quick + Multimedia + GuiPrivate"]

    krave_canvas["<b>krave_canvas</b> — static library · gui/canvas<br/>QML module 'krave.canvas': the picture.<br/>8 .qml files + 4 compiled shaders<br/><br/>Qt Quick only. No Quilt, no editor."]

    krave_document["<b>krave_document</b> — static library · src/document<br/>The document model.<br/>Node · NodePorts · NodeGraph ·<br/>RenderList · Project · Session<br/><br/>Qt Core + Gui + Qml. No Quick, no Multimedia."]

    krave_core["<b>krave_core</b> — static library · src/core<br/>Decode, FFT, analysis, tool discovery.<br/>AudioBuffer · AudioDecoder · Fft ·<br/>SpectrumAnalyzer · FfmpegLocator · H264Encoder<br/><br/>Qt Core + Concurrent only. Headless."]

    ffmpeg["<b>ffmpeg / ffprobe</b><br/>subprocess"]

    main --> krave_gui
    krave_gui --> quilt
    krave_gui --> krave_engine
    krave_gui -->|preview| krave_canvas
    krave_engine -->|export| krave_canvas
    krave_engine --> krave_document
    krave_document --> krave_core
    krave_engine -->|QProcess| ffmpeg
    krave_core -->|QProcess| ffmpeg

    style krave_core fill:#9184d9,stroke:#6b5fb8,color:#ffffff
    style krave_document fill:#9184d9,stroke:#6b5fb8,color:#ffffff
    style krave_gui fill:#232532,stroke:#6b5fb8,color:#e9e9ed
    style krave_canvas fill:#232532,stroke:#6b5fb8,color:#e9e9ed
```

Eight test programs link whichever of these they are about.
→ [guides/testing-and-debugging](../guides/testing-and-debugging.md)

| Container | Links | Why it is separate |
|---|---|---|
| **`krave_core`** | `Qt6::Core`, `Qt6::Concurrent` | No GUI, no QML. Keeps the unit tests fast and headless, and lets the export path reuse the analysis code without pulling in the scene graph. |
| **`krave_document`** | `krave_core`, `Qt6::Core`, `Qt6::Gui` (for `QColor`), `Qt6::Qml` | The document model, extracted in `5b8c714` because `tests/CMakeLists.txt` used to list its `.cpp` files one by one, "so every split of the model silently dropped a file from the test build". Builds headless. |
| **`krave_canvas`** | `Quick` | What the preview shows and the exporter renders. A module apart so that C++ can use the picture without the editor, and so that the picture cannot come to depend on one. |
| **`krave_engine`** | `krave_document`, `krave_core`, `krave_canvas`, `Quick`, `Multimedia`, `GuiPrivate` | The three engines, `ElementPictures` and `EditorContext`. Out of `krave_document` so that one needs neither Quick nor Multimedia. |
| **`krave_gui`** | `krave_engine`, `krave_canvas`, `Quilt`, `QuickControls2` | All the editor's QML. A library rather than part of the executable so that `tst_ui` can load the real `Main.qml`. |
| **`krave`** | `krave_gui` and its QML plugin, `krave_guiplugin` | `main.cpp` only. |
| **Quilt** | `Quick`, `QuickControls2` | The UI kit. Fetched and pinned by `cmake/Quilt.cmake`. → [ADR-0023](../decisions/0023-the-editor-is-built-on-quilt.md) |
| **ffmpeg** | — | Both decoder and encoder. Found via `MV_FFMPEG` → `QSettings` → `PATH`. |

`Qt6::GuiPrivate` is an explicit dependency, not an accident: `QRhi` lives behind
private Gui headers and is required by the export path. See
[4 · export-pipeline](../4-code/export-pipeline.md).

### Build-level facts worth knowing before you edit

- There are two QML modules, `krave` (`gui/`) and `krave.canvas` (`gui/canvas/`). A file's
  path in its folder is its path in the module, so `gui/panels/TimelinePanel.qml` is
  `qrc:/qt/qml/krave/panels/TimelinePanel.qml`.
- **All 73 `.qml` files are listed explicitly. There is no glob.** Adding a file without
  adding it to its folder's `CMakeLists.txt` is the single easiest way to break this build.
- The five singletons (`Appearance`, `Fonts`, `NodeTypes`, `GraphLayout`, `GraphSettings`) are QML files
  marked `QT_QML_SINGLETON_TYPE TRUE` in CMake plus `pragma Singleton` in the file —
  **not** C++ types.
- Shaders are compiled by `qt_add_shaders`, each module's with that module's resource prefix
  (`/qt/qml/krave/canvas`, `/qt/qml/krave`), so the `.qsb` files sit beside the QML.
- A static QML module has to be linked together with its plugin (`krave_canvasplugin`,
  `krave_guiplugin`), or the engine cannot find it.

---

## How C++ reaches QML

**One mechanism only: `QQmlContext::setContextProperty`.** There is no `QML_ELEMENT`,
no `qmlRegisterType`, and no C++ singleton anywhere in `src/`. Ten names are
registered in `src/engine/EditorContext.cpp:36-46`:

| QML name | C++ type |
|---|---|
| `audioEngine` | `mv::AudioEngine` |
| `nodeGraph` | `mv::NodeGraph` (a `QAbstractListModel`) |
| `spectrumEngine` | `mv::SpectrumEngine` |
| `project` | `mv::Project` |
| `history` | `mv::History`: undo and redo |
| `elementPictures` | `mv::ElementPictures`: the pictures on the graph's cards, and what is under a click. Its images come through the provider `image://elements/` |
| `exportController` | `mv::ExportController` |
| `ffmpegAvailable` | `bool` snapshot |
| `ffmpegPath` | `QString` snapshot (currently unused by QML) |
| `sessionWarning` | `QString`, joined warnings |

`mv::Session` is deliberately **not** exposed — it is a pure C++ collaborator wired up
in `main.cpp`.

Node objects are set to `CppOwnership` (`NodeGraph.cpp:137`) so QML can never garbage
collect one.

> **Nothing in `gui/canvas/` reads a context property.** Those files are driven purely by the data handed to them. That self-containment is exactly
> what lets `ExportController` instantiate `VisualizerCanvas.qml` standalone in an
> offscreen window — see [3 · export](../3-components/export.md).

---

## The thread model

This is nowhere written down in the source, and it is the thing most likely to surprise
you.

```mermaid
sequenceDiagram
    participant T1 as T1 · GUI thread
    participant T2 as T2 · QtConcurrent pool
    participant T3 as T3 · SpectrumEngine thread
    participant T5 as T5 · QAudioSink callback
    participant P as ffmpeg subprocess

    T1->>T2: AudioDecoder::decode() → QtConcurrent::run
    T2->>P: ffprobe (duration), then ffmpeg (PCM)
    P-->>T2: f32le bytes
    T2-->>T1: progress() — queued
    T2-->>T1: QFutureWatcher::finished → decoded(buffer)
    T1->>T3: setBuffer / requestAnalysis — queued invokeMethod
    T3-->>T1: analysed(results, dt) — queued
    T1->>T1: applyResults → writes bands into Node objects, then moves the drives on
    T5->>T5: pulls PcmCursorDevice::readData()
    T5-->>T1: playbackFinished — explicitly QueuedConnection
```

| # | Thread | Owns | Crosses a boundary by |
|---|---|---|---|
| T1 | **GUI / main** | The engines, `NodeGraph`, every `Node`, `Project`, `Session`, the export render loop | — |
| T2 | **QtConcurrent pool** | The `AudioDecoder` decode lambda | `QFutureWatcher::finished`; `progress()` emitted from T2 and delivered queued |
| T3 | **`SpectrumEngine::m_thread`** | `SpectrumWorker` and its `unordered_map<int, SpectrumAnalyzer>` | queued `invokeMethod` in, `analysed()` out |
| T4 | **Qt Quick render thread** | The preview scene graph | Qt-internal sync against T1 |
| T5 | **`QAudioSink` callback** | Pulls `PcmCursorDevice::readData()` | `playbackFinished` is explicitly `Qt::QueuedConnection` |

Two facts make the whole picture legible:

**There is not one `QMutex`, `std::atomic`, `QSemaphore` or fence anywhere in `src/`.**
All cross-thread coordination is queued signal/slot delivery, `QFutureWatcher`, and the
atomic refcount inside implicitly-shared `QVector`.

**The PCM exists once.** `QVector<float>` is implicitly shared, so the ~115 MB for a
five-minute track is referenced by `AudioEngine::m_buffer`, `PcmCursorDevice`,
`SpectrumEngine`, the worker on T3 and the export worker — and nothing ever writes to it
after decode (`readData` uses `constData()`), so it never detaches.

### Why `playbackFinished` must be queued

`AudioEngine.cpp:99-102` states it:

> "Queued: playbackFinished fires from inside readData(), and stop() tears down the very
> sink and device that are mid-pull. Let the read return first."

### The one unsynchronized access

`PcmCursorDevice::m_cursorFrame` is a plain `qint64` written on T5 inside `readData()`
and read on T1 from `audibleFrame()`. On a 64-bit target the worst case is a stale value
that the surrounding `min()` treats as a ceiling, but it is formally undefined behaviour
and carries no comment. Flagged in
[Known discrepancies](../README.md#known-discrepancies).

### Export runs entirely on T1

`ExportController` calls `SpectrumEngine::renderFrameSync()`, which invokes a **separate**
export worker synchronously on the calling thread. So the export analyzers are touched
only by T1 while the preview analyzers are touched only by T3, and the two sets never
meet. The drives' smoothing is in two sets as well, though both of those live on T1. Nothing crosses a thread boundary in the export path.

---

## Where to go next

- **[3 · Components](../3-components/)** — inside each container.
- **[guides/build-and-run](../guides/build-and-run.md)** — actually building it.
- **[4 · qt-quirks](../4-code/qt-quirks.md)** — before you touch any QML.
