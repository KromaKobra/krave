# Particles — Implementation Plan

**Goal:** A `particles` node, and two of them in `examples/kaylec-vis5.krv`.

**Spec:** [`docs/superpowers/specs/2026-12-26-particles-design.md`](../specs/2026-12-26-particles-design.md)

**Architecture:** `ParticlesNode` holds the settings and, once a frame, how far everything has moved by
that time in the track. `ParticlesLayerView` hands both to a `ShaderEffect` on a `GridMesh`. The vertex
shader works out every particle from its number; the fragment shader draws its shape.

## Constraints

- Nothing in `gui/canvas/` imports Quilt or `krave`; decimal settings are read as `live.x`.
- Whatever a place is multiplied up from is read from the settings and cannot be linked.
- The staged change to `examples/kaylec-vis5.krv` is the owner's. Add to it; change none of it.
- Nothing is committed: that is the owner's to ask for.

## Tasks

- [x] **1. The node.** `Node.{h,cpp}`, `NodePorts.cpp`, `NodeGraph.cpp`, `SpectrumEngine::moveTo`. Tests: the type set, the exact drivable set, a round trip, goes by the track.
- [x] **2. The picture.** `particles.vert`, `particles.frag`, `ParticlesLayerView.qml`, `VisualizerCanvas`, `LayerFrame.blendsItself`. Tests on a display: any order of frames, no jump from a link late in the track, the same at every size, wraps out of sight, no texture without a blur.
- [x] **3. The editor.** `ParticlesInspector`, `ParticleStyles`, `NodeTypes`, a glyph, `PropertyPanel`, CMake lists. Tests: a style is one undo, the matching one is lit.
- [x] **4. The project.** Render `kaylec-vis5` before and after; place, colour and link the particles; look at stills.
- [x] **5. Measure.** Export speed with and without; the cost at 1080p and 4K.
- [x] **6. Docs.** ADR-0033, node-reference, shaders, graph-rules, rendering, qml-kit, qt-quirks, testing, counts, CLAUDE.md.
