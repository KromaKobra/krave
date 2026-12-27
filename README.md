<img src="assets/logo-512.png" alt="" width="96">

# Krave

A desktop music visualizer creator tool: import a track, wire up a
frequency-reactive visualizer as a **node graph**, preview it live against the audio, save
the configuration as a reusable project, and export a video with the visualizer burned in.

C++17 core, Qt Quick / QML front end on [Quilt](https://github.com/KromaKobra/quilt),
ffmpeg for decode and encode.

## The idea it is built on

The whole decoded track lives in memory and the playhead position is always known, so
**spectrum analysis is a pure function of `(pcmBuffer, timeSeconds)`** rather than a tap on
a live audio stream. Everything else follows from that:

- Preview asks for the spectrum at the playback cursor, 60 times a second.
- Export asks for the spectrum at `frameIndex / fps`, as fast as the GPU allows.
- Both render **the same `VisualizerCanvas.qml`** bound to **the same `Node` objects**, so
  the exported video cannot drift from what you previewed.

The scene is a **directed graph, not a stack**. Nodes have typed ports; an edge's colour
*is* its type — purple carries a rendered image, orange carries audio. Layering is a
consequence of topology: every visual node has at most one visual input, so the subgraph
reaching the **Output** node is a chain, and walking it backwards produces the draw order.

## Documentation

Full documentation lives in **[`docs/`](docs/README.md)**, organised on the
[C4 model](https://c4model.com/) — four levels of zoom, so you can enter at the scope that
matches what you are doing.

| I want to… | Go to |
|---|---|
| Understand what this is | [1 · Context](docs/1-context/README.md) |
| See how it is put together | [2 · Containers](docs/2-containers/README.md) |
| Work on a subsystem | [3 · Components](docs/3-components/) |
| Look up an exact value | [4 · Code](docs/4-code/) |
| Add a node type | [guides/add-a-node-type](docs/guides/add-a-node-type.md) |
| Know *why* something is so | [decisions/](docs/decisions/README.md) — 32 ADRs |
| Avoid the traps | [4 · qt-quirks](docs/4-code/qt-quirks.md) |

## Requirements

To build it. [To run it](#install), all you need is ffmpeg.

| | |
|---|---|
| Qt | 6.8+ with **Quick, QuickControls2, Multimedia, Concurrent, ShaderTools** and private Gui headers |
| Compiler | GCC 13+ or Clang 17+ |
| CMake | 3.21+, Ninja |
| ffmpeg | on `PATH`, or set `MV_FFMPEG` to its full path |

ffmpeg is required for both import and export — it is the decoder as well as the encoder.

The UI kit, Quilt, is fetched by the first configure, which therefore needs the network and
`git`. See [where Quilt comes from](docs/guides/build-and-run.md#where-quilt-comes-from).

## Install

On **Fedora**, **Arch**, and any other x86-64 Linux as new as Ubuntu 22.04 (glibc 2.35):

1. Install ffmpeg, unless you have it:

   ```bash
   sudo dnf install ffmpeg-free openh264      # Fedora
   sudo pacman -S ffmpeg                      # Arch
   sudo apt install ffmpeg                    # Ubuntu
   ```

2. Get `krave-<version>-x86_64.AppImage` from the
   [releases page](https://github.com/KromaKobra/krave/releases), allow it to run as a
   program in its properties, and open it.

For an entry in your launcher, open the AppImage with
[Gear Lever](https://flathub.org/apps/it.mijorus.gearlever). Or take
`krave-<version>-linux-x86_64.tar.gz` instead, unpack it where it can stay, and run
`./add-to-launcher` in it. The tar is also the one to use if the AppImage will not start.

**There is no release yet.** Until there is, `./packaging/linux/release.sh` makes both files, in
`build/dist`. It needs `podman`.

Windows and NixOS are not supported yet. The build files for them are here, and untested.

## Build

To work on Krave rather than install it:

```bash
./scripts/build.sh                  # debug build; says what to install if something is missing
./scripts/build.sh --config release
./scripts/build.sh --test           # build then run ctest
./scripts/build.sh --run            # build then launch
./scripts/build.sh --clean
```

Full build notes, VS Code / VSCodium setup, Windows, Nix and the preset table:
**[guides/build-and-run](docs/guides/build-and-run.md)**.

## Using it

```bash
./krave-0.0.0-x86_64.AppImage        # downloaded
./build/linux-debug/bin/krave        # from the build folder
```

- **Import audio** (`Ctrl+I`) loads mp3/wav/flac/aac/m4a/ogg. A waveform, a time ruler and
  a draggable playhead fill the timeline along the bottom; scrubbing seeks audio and
  visuals together.
- **Remix** (`R`, or the button in the timeline) makes the track nightcore, slowed or bass boosted in
  one click, or anything else with the settings under it: speed, pitch, a box that keeps the pitch
  when the speed changes, and a five-band equalizer. You hear it while the music plays, the visuals
  follow it, and it is in the exported video. It is saved with the project, so a project can turn
  any track you import into nightcore.
- The **node graph** (left) is where the scene is built. Drag from an output to an input to
  connect. Ctrl+scroll zooms, scrolling and middle-drag move the view, and a map appears when not
  all of it is in sight. Drag on empty space to select several nodes. Double-click to rename,
  `Del` to delete. The nodes can be only names, or have small or big pictures of what they draw;
  right-click the background for that, and for snapping and squared pipes.
- **Which node is which:** rest the pointer on a node and everything else on the canvas fades.
  Select it and its element gets an outline. Or click the element on the canvas to select its node;
  click again for what is behind it.
- **Undo** (`Ctrl+Z`) takes back anything that is saved in the project, one gesture at a time.
- The **property panel** (right) binds directly to the selected node's properties, so every
  edit shows on the canvas the same frame. There is no apply step. A dot marks a value that
  is not the default; click it to reset, or right-click the row for more.
- Any number on a node that draws, moves or blurs can **follow the music**. The link button on
  its row picks an audio source, and you set where the value goes when that source is loud.
  A dashed line in the graph shows each link. `examples/syrex-visualizer.krv` is one to start from.
- **Wiggle**, on anything drawn and on a Transform, is smooth random motion: a still picture that
  drifts like a hand-held camera. It goes by the time in the track, so the export moves as the
  preview did. Link its amount to a separator to be thrown about by the hits.
  `examples/kaylec-vis3.krv` does, along with smeared chromatic separation.
- **Lyrics** shows the words of the song in time with it. Import an `.lrc` file, or paste one, and
  each line fades in as it is sung; the words keep to the music when the remix changes its speed. A
  line can also come on word by word or letter by letter, rise, fall, zoom, turn or come into focus;
  a row of styles sets the common ones in one click. `examples/lyric-strip.krv` is one to start from.
- A text can **glitch**, torn into slices with its colours pulled apart, and have a **light sweep**
  across its letters every few seconds. Link the glitch to a separator that hears the kick, and
  *How often* keeps it to some of them. `examples/kaylec-vis6.krv` does both.
- Text and lyrics can be in **any font on your computer**. Type in the list to search it. A project
  holds the name of the font, so another computer needs that font too.
- A spectrum can be **drawn as** bars, one smooth curve, or fluid: round bars that flow up out of a
  ground which swells with them. **Peak focus**, on a separator, keeps notes standing as separate
  towers when the bass would lift everything into one block.
- **Panels** can be dragged to a new place, stacked as tabs, closed, or popped out into a
  window of their own — the canvas onto a second screen, say. The layout is remembered.
  **View → Reset the panel layout** puts it back.
- The **canvas** letterboxes the project's aspect ratio and toggles between Fit and 100%.
  Composition guides are an editor overlay only — they never reach an exported frame.
- **Save / Save as…** writes a `.krv` (format version 4). It stores the nodes, their
  properties, their positions and their connections, plus the canvas settings — and
  deliberately **no audio path**, so projects stay portable as reusable templates. Files
  from before version 3 are rejected.
- The editor **reopens where you left it** — last project, last track, volume. That state
  lives in `session.json` under the platform config directory, *not* in the project.
- **Export video…** (`Ctrl+E`) renders offscreen at the chosen resolution and pipes frames
  to ffmpeg.

Shortcuts: `Space` play/pause, `Ctrl+N/O/S/Shift+S` document, `Ctrl+I` import, `Ctrl+E`
export, `Ctrl+Q` quit, `Ctrl+Z` undo, `Ctrl+Shift+Z` or `Ctrl+Y` redo, `Ctrl+A` select all nodes,
`F2` rename and `Del` delete the selected node, `F` fit the graph, `1` graph at 100%.

> **There are no command-line flags.** `main.cpp` does no argument parsing.

## Layout

```
gui/            all the QML: Main, shell/, panels/, inspectors/, graph/, stage/, controls/,
                theme/
  canvas/       the picture itself, which the preview and the exporter share; shaders/
src/            all the C++
  core/         decode, FFT, analysis, finding ffmpeg. Qt Core only
  document/     the nodes, the graph, the project file, the session
  engine/       playback, live analysis, export, the pictures on the nodes
  app/          main.cpp
packaging/      linux/ (the AppImage and the tar), nix/
assets/         the logo
cmake/          where Quilt comes from
examples/       projects to open
scripts/        build.sh, build.ps1
tests/          one program per library, and one for the whole editor
docs/           the C4 documentation tree
```

See [2 · Containers](docs/2-containers/README.md) for what links what and why.

## Status

**Implemented:** audio import and playback (mp3/wav/flac/aac/m4a/ogg), live FFT preview,
the node graph editor (pan, zoom, drag, box select, drag-to-connect with type checking and cycle
rejection, pictures of what each node draws, undo), the spectrum node (linear or radial, mirrored and arced), background, text
and image nodes, the merge and transform nodes, the blur node (Gaussian, chroma blur and
chromatic separation, with a circle mask), visibility, `add`/`screen` blend modes, live
property editing, project save/load, and export to MP4 (H.264) and MOV (ProRes 422 HQ) with
resolution and frame-rate settings, optional audio, progress, ETA and cancellation.

**Not implemented:** `multiply` blending, video backgrounds, any
command-line interface, and any effect that needs a group render target rather than a
per-layer pass. Each is explained in [decisions/](docs/decisions/README.md).

**Removed in the move to a graph:** the particle layer, and the background layer's still
image. Both are recoverable from git; the still image's role now belongs to an Image node.

**Verified end to end:** duration matches `ffprobe` within one frame across all six input
formats; export frame 0 is pixel-identical in content to the preview at the same timestamp;
cancelling mid-render leaves no partial file.
