# 4 · Node reference

**Sources:** `src/document/Node.h`, `src/document/Node.cpp`, `src/document/Wiggle.*`, `src/document/Lyrics.*`, `gui/inspectors/*.qml`, `gui/panels/PropertyPanel.qml`, `src/core/SpectrumAnalyzer.h`

Every node type and every property. This is the lookup table — for *why* a node exists,
read its header comment in `Node.h`, which is the authoritative prose.

---

## How to read this

**Thirteen concrete types** over four base classes:

```
Node                          abstract — identity, name, graph position
├── PlacedNode                abstract — has a place on the canvas; the wiggle
│   ├── VisualNode            draws; placement + compositing
│   │   ├── SpectrumNode      "spectrum"
│   │   ├── BackgroundNode    "background"
│   │   ├── TextNode          "text"
│   │   ├── LyricsNode        "lyrics"
│   │   ├── ParticlesNode     "particles"
│   │   └── ImageNode         "image"
│   └── TransformNode         "transform"  organises, draws nothing
├── AudioSourceNode           abstract — owns a SpectrumAnalyzer
│   ├── AudioNode             "audio"      essential
│   └── SeparatorNode         "separator"
├── MergeNode                 "merge"      organises, draws nothing
├── BlurNode                  "blur"       organises, draws nothing
├── MaskNode                  "mask"       organises, draws nothing
└── OutputNode                "output"     essential, the root of the render
```

`MergeNode`, `TransformNode`, `BlurNode`, `MaskNode` and `OutputNode` are deliberately **not**
`VisualNode`s. That single fact is what keeps them out of the render list with no
filtering code anywhere — see [render-list](render-list.md).

**Serialization is automatic and you cannot forget it.** Properties are declared
`Q_PROPERTY(… MEMBER … NOTIFY changed)`, and `Snapshot.cpp` saves by walking the
`QMetaObject`. Every *writable, stored* property persists with zero extra code.
Read-only properties — `typeId`, `nodeId`, `bands`, `barCount`, `inactiveEdgeBars`,
`level`, `bass`, `mid`, `treble`, what a `LyricsNode` has read and shows, and how far a
`ParticlesNode` has gone — are skipped, because
they are derived or live data. So is one that can be written and is marked `STORED false`:
`TextNode::bold`, which is there to read old projects with.
→ [ADR-0020](../decisions/0020-member-properties-and-meta-walk.md)

**All properties share one `changed()` signal.** QML re-evaluates affected bindings on
it; the slight over-invalidation is far cheaper than a signal per property. This is why
a property edit reaches the canvas the same frame with no apply step.

**Nothing validates a property value.** Enum properties are plain `QString` with the
fallback applied at *use* time, and numeric ranges exist only as the range an
inspector field drags over. `setProperty` from a loaded file bypasses both — the bundled
`examples/arc-bars.krv` stores `minHz: -72`, well outside the
field's 10..500. See [Enums and their fallbacks](#enums-and-their-fallbacks).

Column meanings: **Default** is the C++ member initializer. **Range** is the inspector
field's drag range, *not* a clamp: a typed value may pass it. **Panel label** is the text beside the control in the
property panel, which often differs from the property name; "—" means **the property has
no interface at all** and can only be set by editing the file.

---

## `Node` — base

`src/document/Node.h:73-192`. Present on every node.

| Property | Type | Default | Range | Panel label | Notes |
|---|---|---|---|---|---|
| `typeId` | `QString` | per subclass | — | — | CONSTANT. Written as the `type` sibling key, not inside `props`. |
| `nodeId` | `int` | assigned on adoption | ≥ 1 | — | Read-only. Written as the `id` sibling key. **Never reused within a session** → [ADR-0007](../decisions/0007-node-ids-are-never-reused.md) |
| `name` | `QString` | per subclass, via `tr()` | — | Name | Card title. |
| `graphX` | `qreal` | `0.0` | — | — (drag) | Graph-space X. Negative values are legal. |
| `graphY` | `qreal` | `0.0` | — | — (drag) | Graph-space Y. |

`graphX`/`graphY` are properties rather than plain members so the drag handler writes
them directly *and* the meta-walk persists them — "the same bargain the rest of the
property set already makes" (`Node.h:82-84`).

**`live` is not in the table because nobody sets it.** It is a read-only map, never saved,
holding what to draw this frame: one key per *drivable* setting, which is every decimal
property a non-audio type adds to `Node`, less the few that `canBeDriven` turns down. A key equals its setting until a drive moves it.
**The canvas reads `node.live.x` and the inspector reads `node.x`.**
→ [ADR-0026](../decisions/0026-a-drive-moves-a-live-value.md)

---

## `PlacedNode` — base for everything with a place on the canvas

`src/document/Node.h:200-240`. The drawn types and `TransformNode`. It adds one thing, random
motion: the **Wiggle** section of the inspector.

| Property | Type | Default | Range | Panel label | Notes |
|---|---|---|---|---|---|
| `wiggleX` | `qreal` | `0.0` | 0 … 0.2 step 0.001 | Wiggle X | The furthest it goes to either side, as a fraction of canvas **width**. |
| `wiggleY` | `qreal` | `0.0` | 0 … 0.2 step 0.001 | Wiggle Y | Up and down, as a fraction of canvas **height**. |
| `wiggleRotation` | `qreal` | `0.0` | 0 … 45 step 0.1 | Wiggle rotation | Degrees to either side. |
| `wiggleSpeed` | `qreal` | `0.5` | 0 … 12 step 0.05 | Wiggle speed | New directions a second. **Cannot be linked to audio**, as nothing can that a place is multiplied up from. |
| `wiggleSeed` | `int` | `0` | 0 … 99 | Wiggle pattern | Same seed and speed, same motion. |

`wiggle` is read-only and never saved: where the motion is this frame, as three values within
-1..1 (across, down, round). It depends on the time in the track alone, and the canvas multiplies
it by the amounts. → [ADR-0030](../decisions/0030-a-wiggle-is-a-function-of-the-track.md)

---

## `VisualNode` — base for everything that draws

`src/document/Node.h:245-276`. Placement and compositing live here rather than on `Node`,
"because a separator has no position and an output has no opacity — and when they did,
the inspector showed seven dead controls for them".

| Property | Type | Default | Range | Panel label | Notes |
|---|---|---|---|---|---|
| `layerVisible` | `bool` | `true` | — | Visible | Also the `layerVisible` role in the node model. |
| `layerOpacity` | `qreal` | `1.0` | 0 … 1 | Opacity | Per-layer alpha. |
| `blendMode` | `QString` | `"normal"` | enum | Blend mode | `normal` · `add` · `screen`. `ParticlesNode` overrides to `add`. → [ADR-0012](../decisions/0012-blend-via-premultiplied-alpha.md) |
| `posX` | `qreal` | `0.5` | -0.5 … 1.5 | Centre X | Layer **centre** X, normalized to canvas. |
| `posY` | `qreal` | `0.5` | -0.5 … 1.5 | Centre Y | Centre Y. `SpectrumNode` overrides to `0.75`, `TextNode` to `0.25`, `LyricsNode` to `0.043`. |
| `sizeW` | `qreal` | `1.0` | 0 … 2 | Width | Width as a fraction of canvas. On a spectrum this is the **horizontal fill**: measured on the bundled bass preset, 0.7 fills 55% of the frame, 1.0 fills 78%, 1.28 reaches edge to edge. |
| `sizeH` | `qreal` | `1.0` | 0 … 2 | Height | Height. `SpectrumNode` overrides to `0.5`. |
| `layerRotation` | `qreal` | `0.0` | -180 … 180 | Rotation | Degrees. |

All geometry is normalized 0..1 so a project renders identically at 1280×720 preview and
3840×2160 export. → [ADR-0019](../decisions/0019-normalized-geometry.md)

> For a type with no inspector of its own, `PropertyPanel.qml` decides whether to show the
> Placement section by **duck-typing**: `node.posX !== undefined`. Give a non-visual node a
> `posX` and it grows a placement section it cannot use.

---

## `AudioSourceNode` — base for things that run an FFT

`src/document/Node.h:282-319`.

| Property | Type | Access | Notes |
|---|---|---|---|
| `bands` | `QList<qreal>` | read-only | Live analysis output. Not serialized. |
| `level` | `qreal` | read-only | Volume 0..1: the average of the bands from `activeFrom` up. What a drive follows. |

Key method: `audioRoot()` walks the `audio` input chain back to the `AudioNode` holding
the PCM, with its own cycle guard. `nullptr` means "not plugged into anything", which is
how `SpectrumEngine` knows to skip the source entirely.
→ [ADR-0002](../decisions/0002-audio-edge-selects-a-source.md)

---

## `AudioNode` — `"audio"`

`src/document/Node.h:331-376`. **Essential** — exactly one exists, cannot be created or
deleted. The track itself, as a one-band analysis over the full range.

Its settings are the **remix**: what is done to the track before anything else hears it. A drag
covers the range below; what is typed may go on to the limit after it.
→ [remix-pipeline](remix-pipeline.md)

| Property | Type | Default | Range | Panel label | Notes |
|---|---|---|---|---|---|
| `speed` | `qreal` | `1.0` | 0.5 … 2, limit 0.25 … 4 | Speed | Takes the pitch along, unless `keepPitch`. |
| `keepPitch` | `bool` | `false` | — | Keep the pitch | |
| `pitch` | `qreal` | `0.0` | ±12 step 0.5, limit ±24 | Pitch | Semitones, on top of what the speed does. |
| `eqBass` | `qreal` | `0.0` | ±12 dB step 0.5, limit ±24 | Bass | Shelf below 110 Hz. |
| `eqLowMids` | `qreal` | `0.0` | the same | Low mids | Around 300 Hz. |
| `eqMids` | `qreal` | `0.0` | the same | Mids | Around 1000 Hz. |
| `eqHighMids` | `qreal` | `0.0` | the same | High mids | Around 3500 Hz. |
| `eqTreble` | `qreal` | `0.0` | the same | Treble | Shelf above 8000 Hz. |
| `semitones` | `qreal` | — | — | in the note under Pitch | Read-only: speed and pitch together. |
| `remixed` | `bool` | — | — | lights the Remix button | Read-only: whether any of this changes the sound. |

**The property holds what was set, `remix()` what is used.** A file can say anything, so the limits
are applied on the way out, and only there. None of them can be linked to the music.

Its analysis parameters are fixed in `Node.cpp:273-286`: `bandCount 1`, `20 Hz … 20 kHz`, Decibel,
`attackTau 0.01`, `decayTau 0.15`, `bandNormalization 0.0`.

With one band, its `level` is that band: the overall loudness. It deliberately exposes that and **not** `bass`/`mid`/`treble`: with a single band the
centre frequency lands in exactly one of those three buckets and the other two read 0.0,
"which would be a trap rather than an API".

---

## `SeparatorNode` — `"separator"`

`src/document/Node.h:388-526`. **32 settable properties** — the largest surface in the
program, and the reason spectrum nodes carry only appearance. Draws nothing.

One separator can feed any number of spectrum nodes, and the FFT runs **once per
separator** rather than once per thing drawing it.

### Resolution

| Property | Type | Default | Range | Panel label | Notes |
|---|---|---|---|---|---|
| `bandCount` | `int` | `48` | 4 … 256 step 1 | Band count | Clamped to ≥ 1 in `analysisParams()`. |
| `windowMs` | `qreal` | `85.0` | 10 … 400 step 5 | Window | Analysis window length. Converted to samples at a **hard-coded 48 kHz** (`Node.cpp:314`). Sets frequency resolution: a tone spreads over ≈ `2 × rate / windowSamples` Hz. |
| `minHz` | `qreal` | `40.0` | 10 … 500 step 5 | Low cut | **May be negative** — that insets the lowest audible band from the display edge. → [ADR-0016](../decisions/0016-unresolvable-bands-are-flagged.md) |
| `maxHz` | `qreal` | `14000.0` | 200 … 22000 step 100 | High cut | |
| `hzLinearFactor` | `qreal` | `0.0` | 0 … 1 | Linear ←→ log spacing | 0 = logarithmic band spacing (equal width per octave), 1 = linear (equal width per Hz). |
| `averageCount` | `int` | `1` | 1 … 16 step 1 | Windows averaged | Welch averaging over half-overlapped windows. Costs one extra transform each. |

> `Node.h:395-396` claims `windowMs` is "Rounded up to a power of two internally". **It is
> not** — the transform is zero-padded instead, precisely so resolution is continuously
> adjustable. The comment is stale; `Node.cpp:309-313` and `SpectrumAnalyzer.h:72-77`
> are correct. → [ADR-0014](../decisions/0014-zero-pad-the-analysis-window.md)

### Conditioning

The **Mode** column matters: Linear amplitude mode ignores four of these outright, while
the inspector still shows all four fields.

| Property | Type | Default | Range | Panel label | Mode | Notes |
|---|---|---|---|---|---|---|
| `bandMeasure` | `QString` | `"rms"` | enum | Band measure | both | `rms` averages the bins in a band; `peak` takes the loudest and is the single biggest source of frame-to-frame jitter. |
| `amplitudeMode` | `QString` | `"db"` | enum | Amplitude | — | `db` fills the display evenly but lifts the noise between partials; `linear` leaves a flat floor with discrete peaks. |
| `linearGain` | `qreal` | `30.0` | 0.5 … 60 step 0.5 | Gain | **linear only** | Magnitude multiplier to reach 0..1. |
| `linearFloor` | `qreal` | `0.0` | — | **none** | **linear only** | Black level, subtracted after the gain then rescaled. **No interface exists** — file-only. → [ADR-0015](../decisions/0015-linear-amplitude-and-expansion.md) |
| `lowFreqMagnitude` | `qreal` | `1.0` | 0 … 1 | Low-frequency level | both | Gain at the bottom of the range, ramping to 1.0 at the top. A straight ramp over **band index**, not octaves. |
| `tiltDbPerOctave` | `qreal` | `0.0` | 0 … 9 step 0.25 | Treble lift | both | Treble lift, compensating music's natural roll-off. |
| `bandNormalization` | `qreal` | `0.7` | 0 … 1 | Per-band auto-gain | **dB only** | Per-band auto-gain against each band's own slow-moving **average** — not its recent peak, which would flatten dynamics to nothing. |
| `normalizationTau` | `qreal` | `3.0` | 0.2 … 10 step 0.1 | Auto-gain adapt | **dB only** | Seconds for that reference to follow a change. |
| `floorDb` | `qreal` | `-78.0` | -100 … -20 step 1 | Floor | **dB only** | Bottom of the display window. |
| `ceilingDb` | `qreal` | `-4.0` | -40 … 6 step 1 | Ceiling | **dB only** | Top of the window. |
| `gateDb` | `qreal` | `8.0` | 0 … 24 step 1 | Gate | **dB only** | Soft gate width above the floor; larger means emptier gaps between hits. |
| `scalingCurve` | `QString` | `"power"` | enum | Scaling curve | both | `linear` · `log` · `power`. |
| `gamma` | `qreal` | `3.0` | 0.2 … 4 | Gamma | both | Exponent for `power`. Above 1 it is an **expander** — pushes mid-level bands down while leaving peaks tall. Inert unless the curve is `power`. |

### Motion

| Property | Type | Default | Range | Panel label | Notes |
|---|---|---|---|---|---|
| `smoothingMode` | `QString` | `"attackDecay"` | enum | Smoothing | `attackDecay` rises fast and falls slow; `symmetric` uses one constant both ways; `weighted` takes `attackMs` and `decayMs` and gives the bars mass, so they gather speed and coast. |
| `smoothMs` | `qreal` | `60.0` | 0 … 400 step 5 | Smoothing | Symmetric mode only. |
| `attackMs` | `qreal` | `5.0` | 0 … 300 step 1 | Attack | Rise constant. |
| `decayMs` | `qreal` | `220.0` | 10 … 1500 step 5 | Decay | Fall constant. |
| `spatialSmoothing` | `qreal` | `0.15` | 0 … 1 | Neighbour smoothing | Blends each band toward its neighbours. Needs > 2 bands to do anything. |
| `peakFocus` | `qreal` | `0.0` | 0 … 1 | Peak focus | Lowers each band by how far it is below the tallest one near it, so notes stand as towers. The opposite of `spatialSmoothing`, and applied after it. Never raises anything. |
| `shapePillars` | `bool` | `false` | — | Set pillar width | Draws each note `pillarWidth` wide instead of as wide as the window smears it. |
| `pillarWidth` | `qreal` | `0.12` | 0 … 0.6 | Pillar width | A share of the row; 0 is a single bar. Shown only when `shapePillars` is on. Not for what stands in, which has `standInWidth`. |
| `floorLevel` | `qreal` | `0.0` | 0 … 0.3 step 0.001 | Resting level | Minimum drawn level, so idle bars stay visible. |

All three time values are authored in **milliseconds** and converted to seconds as time
constants. They are never per-frame factors.
→ [ADR-0010](../decisions/0010-smoothing-is-a-time-constant.md)

### While the range is empty

| Property | Type | Default | Range | Panel label | Notes |
|---|---|---|---|---|---|
| `standInHeight` | `qreal` | `0.0` | 0 … 1 | Stand-in height | How tall the bands get from another range where there is nothing in their own, such as a verse without bass. 0 is off. Links from this node follow along. → [dsp-pipeline § 5c](dsp-pipeline.md#5c--stand-in-standin-374-452) |
| `standInMinHz` | `qreal` | `150.0` | 50 … 1000 step 10 | Stand-in from | Shown only when the height is above 0. |
| `standInMaxHz` | `qreal` | `2000.0` | 500 … 12000 step 100 | Stand-in to | Shown only when the height is above 0. |
| `standInWidth` | `qreal` | `2/9` | 0 … 0.6 | Stand-in pillar width | How wide each of those notes is, as a share of the row; 0 is a single bar. Shown only when the height is above 0. |

### Live data (read-only, not serialized)

`bands` (inherited), `bass`, `mid`, `treble`.

---

## `SpectrumNode` — `"spectrum"`

`src/document/Node.h:532-662`. The primary visualizer. Inherits all eight `VisualNode`
properties; constructor overrides `sizeH → 0.5`, `posY → 0.75`.

**It carries only how the bars look.** Everything about turning audio into numbers lives
on the separator wired to its `audio` input.

### Shape

| Property | Type | Default | Range | Panel label | Notes |
|---|---|---|---|---|---|
| `shape` | `QString` | `"bars"` | enum | Draw as | `bars` · `curve`: one filled outline running smoothly near the tops of the bars, drawn by `SpectrumCurve.qml`. A curve ignores `barWidthRatio`, `cornerRadius` and `barsMatchArc`. `fluid`: bars with round tops and round valleys between them, from the same file; of those three it has only `barWidthRatio`. |
| `barWidthRatio` | `qreal` | `0.65` | 0.05 … 1 | Bar width | Bar width as a fraction of its slot. Not to be confused with `sizeW` ("Width"), which scales the whole row. From 1 up, bars with `roundCorners` join into one shape. |
| `melt` | `qreal` | `0.35` | 0 … 1 | Melt | Fluid only: how far the ground follows the bars up. 0 keeps it flat. |
| `cornerRadius` | `qreal` | `2.0` | 0 … 24 step 0.5 | Corner radius | Pixels of the project's canvas, scaled with the picture. → [ADR-0019](../decisions/0019-normalized-geometry.md) |
| `minHeight` | `qreal` | `0.005` | 0 … 0.5 step 0.001 | Min height | Fraction of the layer box. |
| `maxHeight` | `qreal` | `0.8` | 0.05 … 1 | Max height | |

### Placement

| Property | Type | Default | Range | Panel label | Notes |
|---|---|---|---|---|---|
| `orientation` | `QString` | `"linear"` | enum | Orientation | `linear` · `radial`. A retired third value `"mirrored"` is folded to `linear` + `mirrorBars` by the migration script. |
| `mirrorBars` | `bool` | `false` | — | Mirror bars | **Vertical** mirror: each bar grows both ways from its base line. Works in both orientations. |
| `mirrorSpectrum` | `bool` | `false` | — | Mirror spectrum | **Frequency-axis** mirror: band order repeated back on itself. Doubles `barCount`, less what `singleCentreBar` takes off. Independent of `orientation`. |
| `bassInner` | `bool` | `false` | — | Bass in the centre | Which end meets in the centre. `false` puts the lowest band at both outer edges. Only meaningful with `mirrorSpectrum`. |
| `singleCentreBar` | `bool` | `false` | — | Single centre bar | The two halves share the band they meet at, so it is one bar and not two side by side: 2n − 1 bars, or 2n − 2 on a ring, which has two such places. Only meaningful with `mirrorSpectrum`; the panel shows it only then. `SpectrumNode::takeFrame` and `barActive` in `BarLayerView.qml` both work out which band a bar shows, and have to agree. |
| `innerRadius` | `qreal` | `0.35` | 0.05 … 0.9 | Inner radius | Radial only: hole size as a fraction of the layer's smaller dimension. |
| `arc` | `qreal` | `0.0` | -1 … 1 | Arc | Linear only: bows the base line into an arc subtending `abs(arc) × 180°`. Positive = dome, negative = bowl. |
| `barsMatchArc` | `bool` | `false` | — | Bars match arc | Bars taper to fill their angular slot, so an arced spectrum has no wedge gaps. Only meaningful with `arc`. Square corners, unless `roundCorners` is on. |
| `roundCorners` | `bool` | `false` | — | Round corners | Round tops for bars that match the arc, and round inside corners where they touch, by `cornerRadius`. Drawn by `SpectrumCurve.qml`. Only meaningful with `barsMatchArc`; the panel shows it only then, and `cornerRadius` only with it. |
| `growUpward` | `bool` | `true` | — | **none** | Growth direction. Read by `BarLayerView.qml:324,379` but **no interface exists** — file-only. |

The two mirrors are easy to confuse and are explicitly disambiguated at `Node.h:552-561`:
`mirrorBars` is vertical, `mirrorSpectrum` is the frequency axis.

### Colour

| Property | Type | Default | Range | Panel label | Notes |
|---|---|---|---|---|---|
| `colorMode` | `QString` | `"gradient"` | enum | Mode | `solid` · `gradient` · `spectrum` (hue swept across the bars). |
| `colorA` | `QColor` | `#4cc9f0` | — | Colour A | Primary. |
| `colorB` | `QColor` | `#f72585` | — | Colour B | Gradient end. |
| `reactiveBrightness` | `qreal` | `0.0` | 0 … 2 | Reactive brightness | Extra brightness in proportion to a bar's level; 0 = off. |

### Live data (read-only, not serialized)

| Property | Type | Notes |
|---|---|---|
| `bands` | `QList<qreal>` | **Already mirrored** when `mirrorSpectrum` is set, so the view just draws it. |
| `barCount` | `int` | `bands.size()`. |
| `inactiveEdgeBars` | `int` | Bars at each outer edge that carry no distinct content and must not be drawn — they come from bands below the window's lowest resolvable frequency and all collapse onto one bin. → [ADR-0016](../decisions/0016-unresolvable-bands-are-flagged.md) |
| `bass` / `mid` / `treble` | `qreal` | Aggregates. |

`SpectrumNode` is **not** an `AudioSourceNode` — it runs no FFT, it is *fed* a frame by
`SpectrumEngine`. Adding ten spectrum nodes costs no extra analysis. An unconnected
audio input makes it draw **nothing**, with no fallback.

---

## `BackgroundNode` — `"background"`

`src/document/Node.h:665-677`. Flat colour behind everything else; a picture is an
`ImageNode`'s job.

| Property | Type | Default | Panel label |
|---|---|---|---|
| `color` | `QColor` | `#0b0b12` | Colour |

---

## `TextNode` — `"text"`

`src/document/Node.h:684-784`. Constructor overrides `posY → 0.25`.

| Property | Type | Default | Range | Panel label | Notes |
|---|---|---|---|---|---|
| `text` | `QString` | `"Track title"` | — | text field | Bound directly rather than via `target`/`propertyName`. A "Use track title" button fills it from `audioEngine.trackTitle`. |
| `fontFamily` | `QString` | `""` | — | Font | By name. Empty is the desktop's own font. One that is not installed is kept, named and drawn in another. |
| `fontWeight` | `int` | `700` | 100 … 900 | Weight | 400 is regular. The list offers the weights this font has. |
| `italic` | `bool` | `false` | — | Italic | |
| `fontScale` | `qreal` | `0.06` | 0.01 … 0.3 step 0.001 | Font size | Point size as a **fraction of canvas height**, so text scales with resolution. |
| `color` | `QColor` | `#ffffff` | — | Colour | |
| `alignment` | `QString` | `"center"` | enum | Alignment | `left` · `center` · `right`. |

### Glitch and light sweep

Off at first, and then the text is one plain `Text` item. Where both are at a moment comes from
`src/document/TextEffects.h`. → [ADR-0030](../decisions/0030-a-wiggle-is-a-function-of-the-track.md),
[shaders](shaders.md#a-text-that-glitches)

| Property | Type | Default | Range | Panel label | Notes |
|---|---|---|---|---|---|
| `glitchEnabled` | `bool` | `false` | — | Glitch | |
| `glitchAmount` | `qreal` | `0.5` | 0 … 1 step 0.01 | Glitch amount | At 1 a slice jumps up to half the font size. The one to link to a kick, itself at 0. |
| `glitchOften` | `qreal` | `0.25` | 0 … 1 step 0.01 | How often | The share of half seconds that may glitch. |
| `glitchSplit` | `qreal` | `0.06` | 0 … 0.5 step 0.01 | Colour split | Fraction of the font size. |
| `sweepEnabled` | `bool` | `false` | — | Light sweep | |
| `sweepEvery` | `qreal` | `4.0` | 0.5 … 30 step 0.1 | Every | Seconds of the video. Cannot be linked. |
| `sweepTakes` | `qreal` | `1.0` | 0.1 … 10 step 0.1 | Takes | The same. More than `sweepEvery` counts as that. |
| `sweepWidth` | `qreal` | `0.15` | 0.02 … 1 step 0.01 | Streak width | From its middle to its end, as a fraction of the written line and not of the box. |
| `sweepColor` | `QColor` | `#ff5fa2` | — | Streak colour | |
| `sweepGlow` | `qreal` | `0.6` | 0 … 1 step 0.01 | Streak glow | |

`glitchChance`, `glitchSlices` and `streak` are what to draw this frame. Read-only and not saved.

`bold` is what a project had before there were weights. It still reads and writes, as
`fontWeight >= 600`, and is not saved.

The fonts in the list come from `SystemFonts` (`src/engine/SystemFonts.h`), in QML as
`systemFonts`. It lives in the engine, because the document has no business knowing which computer
it is on. The exporter needs nothing of it: a name is all the canvas asks for.

---

## `LyricsNode` — `"lyrics"`

`src/document/Node.h:802-994`. The words of a song, each line at its time. Constructor overrides
`posY → 0.043`, `sizeW → 0.9`, `sizeH → 0.087`: a strip along the top.

The words are the text of an `.lrc` file, **in the project**, and are read by `readLyrics`
(`src/document/Lyrics.h`). Which line is on and how far each piece of it has moved is a function of
the time in the track. → [ADR-0032](../decisions/0032-a-line-of-lyrics-is-a-function-of-the-track.md)

**Two kinds of seconds.** The times in the file, `delay` and `longestLine` are seconds of the *song*, so a
remix that is faster takes them along. `lineGap`, `inTime` and `outTime` are seconds of the *video*, so
a fade stays a fade.

### Words

| Property | Type | Default | Range | Panel label | Notes |
|---|---|---|---|---|---|
| `lyrics` | `QString` | `""` | — | Words | With the times, as in the file. |
| `delay` | `qreal` | `0.0` | -10 … 10 step 0.05 | Delay | Above 0 every line comes later. |
| `longestLine` | `qreal` | `5.0` | 0.5 … 20 step 0.1 | Longest line | For a line that neither the file nor the next line ends. |
| `lineGap` | `qreal` | `0.1` | 0 … 1 step 0.01 | Gap between lines | How long before the next line this one is gone. |

### Type

`fontFamily`, `fontWeight`, `italic`, `color` and `alignment` are as on `TextNode`.

| Property | Type | Default | Range | Panel label | Notes |
|---|---|---|---|---|---|
| `fontScale` | `qreal` | `0.05` | 0.01 … 0.3 step 0.001 | Font size | |
| `letterSpacing` | `qreal` | `0.0` | -0.1 … 0.5 step 0.005 | Letter spacing | Fraction of the font size. |
| `capitals` | `QString` | `"asWritten"` | enum | Capitals | `asWritten` · `upper` · `lower`. |
| `tooLong` | `QString` | `"shrink"` | enum | Too long | `shrink` · `wrap`. Shrinking fits the height too where a line has two rows, as a translation does. |

### Glow and shadow

Sizes and distances are fractions of the canvas's **height**, both ways.

| Property | Type | Default | Range | Panel label |
|---|---|---|---|---|
| `glowEnabled` | `bool` | `true` | — | Glow |
| `glowColor` | `QColor` | `#4a63d8` | — | Glow colour |
| `glowSize` | `qreal` | `0.007` | 0 … 0.05 step 0.001 | Glow size |
| `glowStrength` | `qreal` | `3.0` | 0 … 6 step 0.1 | Glow strength |
| `shadowEnabled` | `bool` | `true` | — | Shadow |
| `shadowColor` | `QColor` | `#a0101030` | — | Shadow colour |
| `shadowSize` | `qreal` | `0.01` | 0 … 0.05 step 0.001 | Shadow size |
| `shadowX` | `qreal` | `0.0` | -0.05 … 0.05 step 0.001 | Shadow X |
| `shadowY` | `qreal` | `0.004` | -0.05 … 0.05 step 0.001 | Shadow Y |

### Coming on and going off

Every one of these is there twice, as `in…` and as `out…`. Coming on, it says what a piece is like
before; going off, after. They all add up. **None of them can be linked to audio.**

| Property | Type | Default | Range | Panel label | Notes |
|---|---|---|---|---|---|
| `…Time` | `qreal` | `0.2` | 0 … 3 step 0.05 | Time | Of the whole line, however many pieces it is in. |
| `…Pieces` | `QString` | `"line"` | enum | In pieces | `line` · `words` · `letters`. |
| `…Overlap` | `qreal` | `0.5` | 0 … 1 | Overlap | 0 has the pieces one after another, 1 all at once. |
| `…Order` | `QString` | `"forward"` | enum | Order | `forward` · `backward` · `middle` · `random`. |
| `…Fade` | `bool` | `true` | — | Fade | |
| `…SlideX` | `qreal` | `0.0` | -0.5 … 0.5 step 0.005 | Slide X | Fraction of canvas **width**. |
| `…SlideY` | `qreal` | `0.0` | -0.5 … 0.5 step 0.005 | Slide Y | Fraction of canvas **height**; above 0 is below. |
| `…Zoom` | `qreal` | `1.0` | 0 … 3 step 0.05 | Zoom | |
| `…Turn` | `qreal` | `0.0` | -180 … 180 | Turn | Degrees, about the piece's own middle. |
| `…Blur` | `qreal` | `0.0` | 0 … 0.05 step 0.001 | Blur | Fraction of canvas height. |
| `…Movement` | `QString` | `"even"` | enum | Movement | `even` · `soft` · `overshoot`. |

Read-only and never saved: `lineCount`, `untimedLines`, `firstTime`, `lastTime` are what was read;
`line`, `pieces`, `leaving` and `amounts` are this frame, and have signals of their own,
`lineChanged` and `moved`, because neither is an edit.

---

## `ParticlesNode` — `"particles"`

`src/document/Node.h:1011-1126`. What floats in the air: dust, snow, petals, lights. Constructor overrides
`blendMode → "add"`.

Where each particle is, is a function of its number, the pattern and the time in the track, worked out
in `particles.vert`. → [ADR-0033](../decisions/0033-particles-are-a-function-of-the-track.md),
[shaders § Particles](shaders.md#particles)

Sizes and distances are fractions of the canvas **height**, both ways, and speeds are heights a second.
**No link** marks the decimal settings that cannot follow audio.

| Property | Type | Default | Range | Panel label | Notes |
|---|---|---|---|---|---|
| `shape` | `QString` | `"glow"` | enum | Shape | `glow` · `disc` · `star` · `petal`. |
| `count` | `int` | `160` | 0 … 1000 | Number | Never more than 10000, whatever the file says: a mesh has room for no more. |
| `size` | `qreal` | `0.008` | 0 … 0.1 step 0.0005 | Size | Of one half way between near and far. |
| `sizeVariation` | `qreal` | `0.6` | 0 … 1 | Size variation | |
| `stretch` | `qreal` | `0.0` | 0 … 20 step 0.1 | Stretch | Longer along the way they go. Not for stars and petals. |
| `seed` | `int` | `0` | 0 … 99 | Pattern | Two nodes with one pattern lie on top of each other. |
| `colorA` | `QColor` | `#ffffff` | — | Colour A | Each particle has a colour between the two. |
| `colorB` | `QColor` | `#ffd9b8` | — | Colour B | |
| `brightness` | `qreal` | `1.0` | 0 … 5 step 0.05 | Brightness | Above 1 their middles burn out to white. |
| `twinkle` | `qreal` | `0.5` | 0 … 1 | Twinkle | How dark each goes in between. |
| `twinkleSpeed` | `qreal` | `0.25` | 0 … 4 step 0.01 | Twinkle speed | Times a second. **No link.** |
| `motion` | `QString` | `"drift"` | enum | Movement | `drift` across the box · `flight` out of its middle. |
| `speed` | `qreal` | `0.03` | 0 … 1.5 step 0.005 | Speed | In flight, how often a second one gets here. **No link.** |
| `direction` | `qreal` | `20.0` | 0 … 360 | Direction | Clockwise from straight up. Drift only. **No link.** |
| `spread` | `qreal` | `120.0` | 0 … 360 | Spread | How far apart their directions are. Drift only. **No link.** |
| `sway` | `qreal` | `0.03` | 0 … 0.3 step 0.005 | Sway | How far each strays from its line. |
| `swaySpeed` | `qreal` | `0.1` | 0 … 2 step 0.01 | Sway speed | Times a second. Petals turn over by it too. **No link.** |
| `push` | `qreal` | `0.0` | 0 … 1 step 0.01 | Push | Out from the middle, the near ones furthest. **What to link to a kick.** |
| `depth` | `qreal` | `0.6` | 0 … 1 | Depth | How much larger and faster the near ones are. Drift only. **No link.** |
| `defocus` | `qreal` | `0.03` | 0 … 0.3 step 0.001 | Out of focus | How large a point gets that is as far out of focus as they go. |
| `focus` | `qreal` | `0.4` | 0 … 1 | Focus | What is sharp: 0 is the furthest, 1 the nearest. |
| `edgeFade` | `qreal` | `0.05` | 0 … 0.5 | Edge fade | How much of the box, from each side, they fade over. |

Read-only and never saved: `travel`, `swayTurns` and `twinkleTurns` are how far everything has gone by
this frame, with a signal of their own, `drifted`. `restSize` is the box as it was set, without what a
link does to it.

---

## `ImageNode` — `"image"`

`src/document/Node.h:1133-1175`. A still picture from disk. **Has no visual input** — stacking
one thing over another is what Merge is for.

| Property | Type | Default | Range | Panel label | Notes |
|---|---|---|---|---|---|
| `source` | `QString` | `""` | — | file dialog | A `file://` URL, stored **absolute**, exactly as the dialog hands it over. The inspector shows a missing-file state rather than relocating it. |
| `fillMode` | `QString` | `"crop"` | enum | Fill mode | `stretch` · `fit` · `crop`. |
| `cropX` | `qreal` | `0.0` | 0 … 1 | Left | Crop rect, **normalized to the source image** — so the node needs to know nothing about the file's pixel dimensions and survives the image being swapped for one of a different size. |
| `cropY` | `qreal` | `0.0` | 0 … 1 | Top | |
| `cropW` | `qreal` | `1.0` | 0.01 … 1 | Width | |
| `cropH` | `qreal` | `1.0` | 0.01 … 1 | Height | |

---

## `MergeNode` — `"merge"`

`src/document/Node.h:1187-1194`. **Zero properties, and no code on the class at all.**

This is the node that makes the graph a graph rather than a chain — until it existed,
every visual type had at most one visual input and the flatten could only produce a
straight line.

All of its behaviour is **port order**: input 0 is `background`, input 1 is
`foreground`, and `RenderList::flatten` walks inputs in index order. Swap the two edges
and the compositing order flips.
→ [ADR-0021](../decisions/0021-port-index-is-compositing-order.md)

It is deliberately not a `VisualNode` and its inspector has nothing but its name.

---

## `TransformNode` — `"transform"`

`src/document/Node.h:1213-1246`. Moves, scales and rotates its **entire upstream subgraph** as
one unit. Draws nothing, has no box of its own.

| Property | Type | Default | Range | Panel label | Notes |
|---|---|---|---|---|---|
| `offsetX` | `qreal` | `0.0` | -1 … 1 | Offset X | Translation as a fraction of canvas **width**. |
| `offsetY` | `qreal` | `0.0` | -1 … 1 | Offset Y | Fraction of canvas **height**. |
| `scale` | `qreal` | `1.0` | 0 … 4 | Scale | Both axes at once; multiplies `scaleX` and `scaleY`. |
| `scaleX` | `qreal` | `1.0` | 0 … 4 | Scale X | |
| `scaleY` | `qreal` | `1.0` | 0 … 4 | Scale Y | |
| `rotation` | `qreal` | `0.0` | -180 … 180 | Rotation | Degrees about the pivot, clockwise. |
| `pivotX` | `qreal` | `0.5` | 0 … 1 | Pivot X | Fraction of the **canvas** — not of the group's bounding box, which no node knows. |
| `pivotY` | `qreal` | `0.5` | 0 … 1 | Pivot Y | |

It needs **no offscreen buffer**, and the argument matters: an affine map about a
canvas-relative pivot distributes over a group, so transforming each member individually
is mathematically identical to transforming the group. That exactness is why this node
has no group opacity and no group blend — those would *not* distribute.
→ [ADR-0013](../decisions/0013-transform-is-identity-blur-is-approximation.md)

---

## `BlurNode` — `"blur"`

`src/document/Node.h:1275-1333`. Three independently switchable effects plus a circle mask.
Draws nothing. **Every amount is a fraction of canvas height, never a pixel count**, so
a 4K export matches the preview.

| Property | Type | Default | Range | Panel label | Notes |
|---|---|---|---|---|---|
| `gaussianEnabled` | `bool` | `false` | — | Gaussian | Plain Gaussian softening. |
| `gaussianAmount` | `qreal` | `0.02` | 0 … 0.2 step 0.001 | Radius | Radius, fraction of canvas height. |
| `chromaBlurEnabled` | `bool` | `false` | — | Chroma blur | Blurs Cb/Cr only, leaving luma sharp — the look cheap video compression gives. |
| `chromaBlurAmount` | `qreal` | `0.05` | 0 … 0.3 step 0.001 | Chroma radius | |
| `chromaSplitEnabled` | `bool` | `false` | — | Chromatic separation | Radial RGB separation (chromatic aberration). |
| `chromaSplitAmount` | `qreal` | `0.01` | 0 … 0.05 step 0.001 | Separation | |
| `chromaSplitSmear` | `qreal` | `0.0` | 0 … 1 | Smear | Blurs each colour along the radius, as a share of `chromaSplitAmount`. 0 is three sharp copies. |
| `chromaSplitKeep` | `qreal` | `0.0` | 0 … 1 | Keep colour | How much of the layer's own colour stays in place. For anything thinner than `chromaSplitAmount`, which otherwise becomes only red and blue. |
| `chromaSplitStrength` | `qreal` | `1.0` | 0 … 1 | Strength | How solid the separated copies are. 0 is the layer without a separation. |
| `chromaSplitDirection` | `QString` | `outward` | `outward`, `sideways` | Direction | Along the radius, or along the width only: red and blue at the sides of bars and not along their tops. |
| `maskEnabled` | `bool` | `false` | — | Limit to circle | Circle that scales how much effect each pixel gets. |
| `maskX` | `qreal` | `0.5` | 0 … 1 | Centre X | Centre, fraction of canvas. |
| `maskY` | `qreal` | `0.5` | 0 … 1 | Centre Y | |
| `maskRadius` | `qreal` | `0.3` | 0 … 1 | Radius | Fraction of canvas **height**; the shader applies aspect correction so it stays circular. |
| `maskSoftness` | `qreal` | `0.5` | 0 … 1 | Soft edge | Fraction of the **radius**. |
| `maskInvert` | `bool` | `false` | — | Invert | Off: inside the circle is blurred. On: outside is — which is what the node was built for. |

**It blurs each upstream layer separately, not the composited group**, and unlike
Transform that is an *approximation* rather than an identity: convolution does not
distribute over a group, so two overlapping layers give `blur(A) over blur(B)`. A flat
Background upstream stays looking sharp, because blurring a solid colour returns it
unchanged. To smear two layers together, blur each arm **before** the Merge.
→ [ADR-0013](../decisions/0013-transform-is-identity-blur-is-approximation.md)

The selected blur node's mask circle is drawn as an editor guide on the canvas
(`CanvasStage.qml:183-231`).

---

## `MaskNode` — `"mask"`

`src/document/Node.h:1335-1375`. Shows what comes into `visual` only where the picture on its `mask` port is.
That picture is not seen itself. Draws nothing.

| Property | Type | Default | Range | Panel label | Notes |
|---|---|---|---|---|---|
| `invert` | `bool` | `false` | — | Invert | Off: what the mask covers stays. On: what it covers goes. |
| `matte` | `RenderList *` | — | read-only | — | What the mask is drawn from. Not saved. |

- **How solid the mask is counts, not its colour.** Black bars and white ones cut the same hole, and half
  opacity lets half through.
- A **soft edge** is a Blur between the mask and this node.
- A **Transform** between the picture and this node moves the picture behind a mask that stands still. After
  this node, it moves both.
- With nothing on `mask` everything shows, and the port has the amber ring.
- It costs two textures as large as the canvas **for each layer upstream**, so mask the one thing that needs
  it.

→ [ADR-0034](../decisions/0034-a-mask-cuts-each-layer-with-a-picture-of-its-own.md)

---

## `OutputNode` — `"output"`

`src/document/Node.h:1382-1389`. **Essential**, zero properties. Exactly one exists and it
cannot be deleted.

Walking its visual input backwards produces the draw order — which is the whole reason
layering needs no array index. It is not a `VisualNode`, so it never enters the render
list itself.

---

## Enums and their fallbacks

Every enum property is a plain `QString`. **Nothing validates it on load or on write.**
The mapping happens at use time, and each has a permissive fallback — so a typo does not
error, it silently selects the fallback.

| Property | Values | Unknown value becomes | Mapped at |
|---|---|---|---|
| `blendMode` | `normal` · `add` · `screen` | treated as `normal` | `LayerFrame.qml:141-143` |
| `orientation` | `linear` · `radial` | — | `BarLayerView.qml` | Orientation 
| `shape` | `bars` · `curve` · `fluid` | treated as `bars` | `BarLayerView.qml` | Draw as 
| `colorMode` | `solid` · `gradient` · `spectrum` | — | `BarLayerView.qml` | Mode 
| `alignment` | `left` · `center` · `right` | treated as `center` | `TextLayerView.qml`, `LyricsLayerView.qml` | Alignment 
| Particles' `shape` | `glow` · `disc` · `star` · `petal` | treated as `glow` | `ParticlesLayerView.qml` | Shape
| `motion` | `drift` · `flight` | treated as `drift` | `ParticlesLayerView.qml` | Movement
| `fillMode` | `stretch` · `fit` · `crop` | — | `ImageLayerView.qml` | Fill mode 
| `bandMeasure` | `rms` · `peak` | **`Rms`** | `Node.cpp:320-321` | Band measure 
| `amplitudeMode` | `db` · `linear` | **`Decibel`** | `Node.cpp:322-323` | Amplitude 
| `scalingCurve` | `linear` · `log` · `power` | **`Power`** | `Node.cpp:341-346` | Scaling curve 
| `smoothingMode` | `attackDecay` · `symmetric` · `weighted` | **`AttackDecay`** | `Node.cpp:327-332` | Smoothing 

So `"dB"` silently means Decibel, and `"Power"` silently means Power for the wrong
reason. If you add an enum value, add it to the inspector's model *and* the mapping
function — the fallback will otherwise hide the omission.

---

## Properties with no interface

Set only by hand-editing a `.krv`. Each is real, serialized, and read by the
renderer:

| Property | Node | What it does |
|---|---|---|
| `linearFloor` | Separator | Black level in linear amplitude mode. Load-bearing for the "low body, tall spikes" look — see [ADR-0015](../decisions/0015-linear-amplitude-and-expansion.md). |
| `growUpward` | Spectrum | Bar growth direction. |

---

## See also

- [graph-rules](graph-rules.md) — which ports each type has, and what may connect
- [dsp-pipeline](dsp-pipeline.md) — where each Separator property lands in the DSP chain
- [project-format](project-format.md) — how these persist
- [guides/add-a-node-type](../guides/add-a-node-type.md) — adding a thirteenth type
