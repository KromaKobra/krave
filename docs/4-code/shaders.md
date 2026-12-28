# 4 · Shaders

**Sources:** `gui/canvas/shaders/*`, `gui/graph/shaders/*.frag`, `gui/stage/shaders/*.frag`, `gui/stage/ElementOutline.qml`, `gui/CMakeLists.txt`, `gui/canvas/LayerFrame.qml`, `gui/canvas/BlurPass.qml`, `gui/canvas/EffectChain.qml`, `gui/canvas/SpectrumCurve.qml`, `gui/canvas/LyricsLayerView.qml`, `gui/canvas/LyricsBlur.qml`, `gui/canvas/TextEffects.qml`, `gui/canvas/ParticlesLayerView.qml`, `gui/canvas/CMakeLists.txt`

The picture has eleven fragment shaders and one vertex shader, and the editor
[three of its own](#the-editors-own). All are `#version 440`, all use the standard `ShaderEffect`
contract (`qt_TexCoord0`, `qt_Matrix`, `qt_Opacity`, and, but for `spectrum_curve.frag` and `particles.frag`, `sampler2D source`), and all are
compiled to `.qsb` by `qt_add_shaders` with the prefix of their QML module — so they sit beside the
QML that references them.

| Shader | Used as | By |
|---|---|---|
| `blend_add.frag` | `layer.effect` | `LayerFrame`, when `blendMode == "add"` |
| `blend_screen.frag` | `layer.effect` | `LayerFrame`, when `blendMode == "screen"` |
| `blur_separable.frag` | `layer.effect` | `BlurPass`, run **twice** per blur node (V then H) |
| `chroma_split.frag` | `layer.effect` | `EffectChain`, once per blur node |
| `mask.frag` | `layer.effect` | `EffectChain`, once per mask node |
| `spectrum_curve.frag` | a plain `ShaderEffect` | `SpectrumCurve`, for a spectrum drawn as a curve, as fluid bars, or as round bars on an arc |
| `lyrics.frag` | a plain `ShaderEffect` | `LyricsLayerView`: the letters, the glow and the shadow at once |
| `lyrics_blur.frag` | two plain `ShaderEffect`s | `LyricsBlur`: for the glow and for the shadow of a line of lyrics, and for the light around a text |
| `lyrics_focus.frag` | `layer.effect` | `LyricsLayerView`, for each piece of a line that is out of focus |
| `text_effects.frag` | a plain `ShaderEffect` | `TextEffects`: a text that glitches or has light sweep over it |
| `particles.vert`, `particles.frag` | a plain `ShaderEffect` with a `GridMesh` | `ParticlesLayerView`: all the particles of a node at once |

---

## The premultiplied-alpha trick

Qt Quick has **no per-item blend mode**. Both blend shaders work by exploiting the fact
that the compositor does premultiplied source-over:

```
dst = src.rgb + (1 - src.a) * dst
```

So the alpha channel of the shader's output is not opacity here — it is a *lever on the
compositor*. → [ADR-0012](../decisions/0012-blend-via-premultiplied-alpha.md)

### `blend_add.frag`

```glsl
vec4 c = texture(source, qt_TexCoord0) * qt_Opacity;
fragColor = vec4(c.rgb, 0.0);
```

Forcing `src.a = 0` collapses the compositor equation to `dst = src + dst`. **Exactly
additive**, with no pipeline state change and no custom material.

### `blend_screen.frag`

```glsl
vec4 c = texture(source, qt_TexCoord0) * qt_Opacity;
float luma = max(max(c.r, c.g), c.b);
fragColor = vec4(c.rgb, luma);
```

Alpha becomes the channel maximum, giving `dst = src.rgb + (1 - max(src.rgb)) * dst`:
bright source pixels dominate while dark ones leave the backdrop alone.

This is an **approximation** and the file says so — true Screen is `1-(1-a)(1-b)`, which
needs the destination as an input. That is also why `multiply` is not offered at all.

> `LayerFrame` enables `layer.enabled` only for `add` and `screen`, and not for a view that
> [writes this alpha itself](#particles), so a `normal` layer
> costs no offscreen buffer. The blend group spans the **whole canvas**, not the layer
> box — a `layer.enabled` texture clips to its item, which would decapitate anything
> drawn outside the box.

---

## `blur_separable.frag`

The workhorse. One pass along one axis; `BlurPass` runs it twice (vertical then
horizontal) per enabled blur node.

### Uniforms

| Name | Type | Meaning |
|---|---|---|
| `gaussPx` | `float` | Gaussian radius **in pixels** (QML converts from the canvas-height fraction) |
| `chromaPx` | `float` | Chroma-blur radius in pixels |
| `chromaOn` | `float` | 0/1 flag |
| `dir` | `vec2` | `(0,1)` or `(1,0)` — the axis for this pass |
| `texSize` | `vec2` | Texture dimensions, for the pixel step and the aspect correction |
| `maskCentre` | `vec2` | Circle centre, normalized |
| `maskRadius` | `float` | Fraction of **height** |
| `maskSoft` | `float` | Fraction of the radius |
| `maskInvert` | `float` | 0/1 |
| `maskOn` | `float` | 0/1 |

### `maskAmount(uv)`

Returns `1.0` when the mask is off. Otherwise:

```glsl
float aspect = texSize.x / max(texSize.y, 1.0);
vec2  d      = vec2((uv.x - maskCentre.x) * aspect, uv.y - maskCentre.y);
float soft   = max(maskSoft * maskRadius, 1e-4);
float m      = 1.0 - smoothstep(maskRadius - soft, maskRadius + soft, length(d));
// inverted: m = 1 - m
```

Scaling x by the aspect ratio is what keeps the circle **circular at any canvas aspect**,
and it is why `maskRadius` is a fraction of height rather than width. A softness of 1
spreads the transition over `0 … 2r`.

### `blurAxis(uv, texStep, radiusPx)`

```glsl
const int kTaps = 12;
float sigma = radiusPx * 0.5;
vec4  sum   = texture(source, uv);
float total = 1.0;
for (int i = 1; i <= kTaps; ++i) {
    float d = radiusPx * float(i) / float(kTaps);
    float w = exp(-0.5 * d * d / (sigma * sigma));
    // symmetric pair at ±(texStep * d), weighted w
}
// normalised by the accumulated total
```

- Early-outs below 0.5 px.
- **12 tap pairs** because the last one weighs `exp(-2)` of the centre — beyond that the
  contribution is invisible.
- Blurring **premultiplied** RGBA directly is valid: premultiplication and a weighted sum
  are both linear and commute.

### Chroma blur, in the same pass

When `chromaOn`, a **second** tap loop runs at `chromaPx × mask` over the same texture.
Both results are un-premultiplied; **luma is taken from the sharp result**
(`dot(rgb, vec3(0.299, 0.587, 0.114))`) and **chroma from the wide one**, via BT.601:

```glsl
chromaOf(rgb) = vec2(dot(rgb, vec3(-0.168736, -0.331264,  0.5)),
                     dot(rgb, vec3( 0.5,      -0.418688, -0.081312)));
```

then recombined and re-premultiplied by the sharp alpha, so the silhouette does not grow.

Doing both in one pass keeps the common Gaussian-only case at **two** offscreen buffers
instead of four.

### The documented caveat

A radius that varies per fragment is **not exactly separable**. The error is a slight
asymmetry across the mask gradient, judged invisible at the radii offered; the
alternative is an O(r²) single-pass kernel.

---

## `chroma_split.frag`

Radial RGB separation — chromatic aberration.

### Uniforms

`splitPx`, `texSize`, `maskCentre`, `maskRadius`, `maskSoft`, `maskInvert`, `maskOn`, `smear`, `keep`,
`strength`, `sideways`.

`maskAmount` is **byte-identical** to the blur's, deliberately, so the two passes agree on
the mask edge to the last fragment.

### The maths

```glsl
float amount = splitPx * maskAmount(uv);       // early-out under 0.01
vec2  origin = maskOn > 0.5 ? maskCentre : vec2(0.5);
vec2  fromCentre = (uv - origin) * texSize;    // PIXEL space
vec2  offset = normalize(fromCentre) * amount / texSize;

fragColor.r = texture(source, uv + offset).r;
fragColor.g = texture(source, uv).g;
fragColor.b = texture(source, uv - offset).b;
fragColor.a = max(centre.a, outer.a, inner.a);
```

Computing the direction in **pixel** space means no aspect correction is needed and the
offset is the same pixel count in every direction.

The `max` on alpha stops shifted channels being clipped against a silhouette that no
longer covers them. And because all three samples are premultiplied, taking one channel
from each takes *colour × alpha* — so the fringe fades out with the layer's own edge
rather than ending abruptly.

### Smear

With `smear` above 0, each of the three samples becomes a **streak**: a Gaussian average of 12 tap
pairs along the same radius, `smear × amount` to either side of where the sample was. At 1 the
streaks of neighbouring colours meet, and an edge becomes a rainbow and not three edges.

It is one pass and one buffer, like the plain split, at 75 texture reads in place of 3. Below half
a pixel of streak it takes the plain path, so a project from before `smear` draws as it did.

### Keep

The separation makes its fringe out of the layer's own light. On a photograph every pixel has
neighbours to take from, but the rim of a spectrum is a few pixels wide: once `splitPx` is more than
that, the red and the blue have both left and none of the rim's colour remains. The bars are then
drawn over one side of it, which is why such a rim looked **red** along the top and blue only on the
outward sides.

`keep` draws the layer over the separated copies, by its own alpha, and gives the copies that share of
their other two channels:

```glsl
fringe = max(outer * (1, keep, keep), inner * (keep, keep, 1));
result = mix(split, own + fringe * (1 - own.a), keep * (2 - keep));
```

The layer comes back faster than the fringe loses its red and blue, so the middle of the range is the
layer's colour with a fringe beside it. At 1 an opaque picture is itself again. At 0 the branch is not
taken. Pinned by `TestCanvas::aSeparationCanKeepTheColour`.

`strength` is how solid the copies are: it mixes the plain separation with the untouched layer, and
multiplies `fringe` above. At 1, the default, neither changes anything.

### Sideways

A spectrum is at the bottom of the picture, so the radius there is mostly vertical and the red lands
on the **tops** of the bars. With `sideways` the direction is `(±1, 0)`: a flat top slides along
itself, so only the sides of the bars get a fringe. The sign changes at the centre, over a twentieth
of the height, so that a mirrored spectrum stays mirrored and there is no seam in the middle.
Pinned by `TestCanvas::aSidewaysSeparationLeavesTheTopsAlone`.

---

## `mask.frag`

Cuts a layer out with a second picture. `source` is the layer, `stencil` is a texture of everything on
the mask node's `mask` port, both as large as the canvas.

```glsl
vec2  at = (moved * vec4(qt_TexCoord0 * texSize, 0.0, 1.0)).xy / texSize;
float there = texture(stencil, at).a * within.x * within.y;
fragColor = texture(source, qt_TexCoord0) * mix(there, 1.0 - there, invert) * qt_Opacity;
```

All four channels are multiplied alike, because the layer is premultiplied.

**`moved`** is what the transforms between the mask and the layer do. They are only applied later, to the
layer with the mask already on it, so here the mask is looked up where the point is going to be
(`LayerFrame.matrixInside`). It may land outside the canvas; `within` is 0 there, as a texture goes on
past its edge with its last pixels and the mask does not.

→ [ADR-0034](../decisions/0034-a-mask-cuts-each-layer-with-a-picture-of-its-own.md)

---

## `spectrum_curve.frag`

The one shader that is not an effect on something already drawn. It has no `source`: it takes the
**levels**, one texel a bar, and works out for each fragment whether that is inside the outline.

- **Why not a filled `Shape`.** That was the first version. Triangulating an outline of a thousand
  points left pinholes between the triangles, single pixels of the layer behind, sparkling as the
  bars moved. About 17 a frame at 1080p, and invisible in a small preview.
- **The levels travel in two bytes**, whole 255ths in red and the rest in green. In one byte, a
  tall curve moves in steps of several pixels at 4K. Blue is whether the bar is drawn at all.
- **The base line is one of three forms**: straight, bent, a ring. All become the same two numbers,
  how far along (`u`) and how far out (`away`), and everything after that is shared.
- **The colours are straight rgba in a `vec4`**, not a QML `color`, which would arrive
  premultiplied. Bars mix straight colours, and the two have to agree.

It covers its whole item, so its cost follows the size of the layer and not the number of bars.

### Fluid bars

With `fluid` on, the same fragment asks how far it is from the nearest two bars and from the ground,
and joins the two distances with a rounded corner (`joined`). Being a distance, it has a clean edge
at any size, where rounding a `Rectangle` is in pixels and looks different in a small preview.

- **The ground is the curve**, turned down by `melt`. So it swells where the bars are tall.
- **The corner is half the gap**, which is what makes two neighbours meet in one round valley.
- **Between two standing bars the ground is level.** On a slope the valley would be a slanted notch.
  That makes a step from one valley to the next, always inside a bar.
- **A bar at rest is sunk below the ground** (`tipOf`). Level with it, it would still round the
  corner between them, and a silent spectrum would be a row of beads.

### Round bars

With `rounded` on, the outline is the distance to a row of boxes with round tops: bars that match the
arc, with `roundCorners` ticked. `FanWedge` in `BarLayerView` draws the same bars with square ones.

- **They taper by themselves.** A bar's width is a share of its slot, and a slot is as long as the arc
  is at that distance from its centre.
- **There is no ground**, and the row is not cut off at its ends: a bar wider than its slot reaches
  past them, as the square ones do. Only the bottoms are cut, and stay square.
- **A bar left out is left out**, which blue says. At rest it would be a stub with round corners.
- **A corner is never rounder than fits**: half the bar, or all of its height.
- **Two bars' shares of a pixel are added up**, and not the nearer one's taken. A gap thinner than a
  pixel has some of either in it, and a small preview is full of those (`aThinGapIsAsDarkAsItIsWide`).

From a `barWidthRatio` of 1 they **touch, and are one shape**. Then the distance is to a single step
(`stepDistance`):

- **Two bars are enough.** Each has a flat top at its middle, so between two middles there is one step
  and nothing else. An inside corner has the room from the tall bar's side to the short one's middle,
  and is never larger than that.
- **Both corners of a step have one radius.** A step lower than two of them has no room for two quarter
  turns, and two shorter arcs of the same radius still meet without a kink. So bars of nearly one
  height are joined by a soft S, which grows out of a flat line as they part.
- **Colour and brightness blend** from the middle of one to the middle of the next. Separate bars
  have one colour each.
- **From two slots wide there are no sides.** A bar covers its neighbours up to their middles then, and
  a soft edge there would show as a crack.

`roundBarsStandWhereSquareOnesDo` draws both with no radius and compares the pictures.

---

## A line of lyrics

```
the letters, as pieces ─→ texture ─┬─────────────────────────────→ lyrics.frag ─→ the canvas
                                   ├─→ LyricsBlur (across, down) ─→ as the glow
                                   └─→ LyricsBlur (across, down) ─→ as the shadow
```

**The textures do not hold a picture.** A letter is written as

```
(f, 0, 1) · how much of the pixel it covers          f: how far on the letter is
```

A blur is a weighted sum, and so is every pixel at the edge of a letter. A sum of those is still one
of them. So `r / a` is always how far on the letters near that pixel are, and `a` is how much of them
there is. That is what lets a glow fade with *its* letter in one shader for the whole line.

**Everything is put together as if the letters were all there**, each covering the glow behind it and
the glow covering the shadow, and only then faded. Otherwise a letter that is half on shows its own
shadow through itself.

**An emoji keeps its colours.** Anything not written as above is one: it is drawn as it is, and has
faded already, by the opacity of its piece.

**The blurs are not `blur_separable.frag`.** A glow is made up to six times as strong as the blur it
comes from, which shows two things that nobody sees in an ordinary one: the step where a bell curve is
cut off, so this one is moved down to end at exactly 0, and the steps of 8 bits, so it goes into 16.

**A line in one piece** fades by the `opacity` of the last `ShaderEffect`. Its textures then stay as
they are for as long as the line is on, and the blurs are drawn once and not once a frame.

**The texture is as large as a line can reach**, for its movements as well as for its glow, and no
larger than a canvas more on each side. A graphics card draws nothing at all into one beyond its limit,
often 16384 pixels.

`tst_canvas` looks at all of this on real pixels, from
`theGlowFadesWithItsLetter` to `everyWayOfComingOnMovesThePicture`.
→ [ADR-0032](../decisions/0032-a-line-of-lyrics-is-a-function-of-the-track.md)

---

## A text that glitches

```
the Text, hidden ─→ texture ─┬───────────────────────────→ text_effects.frag ─→ the canvas
                             └─→ LyricsBlur (across, down) ─→ as the light around the letters
```

**The light first, then the tear.** `lit()` is the text with its streak of light, at any point. The
shader asks it for the point that has jumped to here, three times a little apart, and takes red from
one, green from the next and blue from the last. So a glitch tears the light along with the letters.

**The texture starts on a whole pixel of the canvas**, wherever the box is. The text is then drawn into
it exactly as it would be onto the canvas, and between two glitches nobody can tell that it takes this
way. `anEffectAtRestChangesNothing` compares the two.

**It is as large as the written line and what reaches out of it**, not as the box, in steps of 64
pixels: a font size that follows the music would make a new texture every frame.

**Neither changes how see-through the text is.** The streak mixes its colour into the letters and
leaves their alpha alone.

**The nine jumps come as two `vec4` and a `float`**, since a `ShaderEffect` cannot pass on an array.

→ [ADR-0030](../decisions/0030-a-wiggle-is-a-function-of-the-track.md)

## Particles

```
time in the track ─→ travel, swayTurns, twinkleTurns ─┐
                                                      ├─→ particles.vert ─→ particles.frag ─→ the canvas
settings (live) ──────────────────────────────────────┘   once a corner     once a pixel
```

**The mesh holds nothing but numbers.** It is a `GridMesh` one column wide with three rows a particle: a
point, two corners, a point. That is a square on its tip. A mesh joins each row to the next, and what
joins two particles is a line, with no area. `particles.vert` throws the mesh's own places away and
makes every corner anew from the particle's number.

**What adds up over time comes in as one number**, multiplied in C++ in doubles. In the shader it meets
only what cannot be linked to audio. Everything live is applied to the place that comes out, or a beat
would throw all of them across the picture. → [ADR-0033](../decisions/0033-particles-are-a-function-of-the-track.md)

**One that leaves the box is gone before it comes back.** The way round is as much longer than the box as
the particle is wide, blur and stretch included.

**None is drawn smaller than a pixel.** It would come and go between pixels as it moves. It is drawn as
large as one and as much dimmer, so a small preview has as much light in it as a 4K video.

**One that gives no light has no area.** It is what makes a high count of twinkling ones cheap.

**Out of focus is a wider edge.** A disc blurred by a disc is flat in the middle and falls off over the
width of the smaller one, which is written down directly. No texture, and no Blur node.

**Light and things are not alike.** A light that is spread out gets weaker. A petal covers what is behind
it until it is more blur than petal, or it looks like smoke; and it is never seen quite edge on, which
looks like a scratch.

**The blend modes are done here**, by alpha, as [above](#the-premultiplied-alpha-trick). So particles add
up among themselves, and what is too bright for its colour goes over into white.

**The random numbers are a hash without a sine in it.** Sines differ between cards, and which
arrangement a pattern is belongs to the look of a finished project.

---

## How the passes nest

`EffectChain` wraps one level per enclosing blur or mask node, **outermost first**:

```
blurV   (layer.effect = BlurPass dir=(0,1))
└ blurH (layer.effect = BlurPass dir=(1,0))
  └ split (layer.effect = chroma_split)
    └ cut (layer.effect = mask)
      └ next level, or the content hole
```

A level is one node, so it is either the first three or the last.

**Nesting rather than sequencing**, because `layer.enabled` renders a subtree to one
texture for one `ShaderEffect` — a second pass must be a second wrapping `Item`.

The chroma split sits **inside** the blur so its fringe is softened along with everything
else. Each `layer.enabled` is individually gated, so a disabled effect costs no offscreen
buffer at all, and an all-off blur node is free.

All sizes come from the chain's own height, never from the layer box — see
[3 · rendering](../3-components/rendering.md).

---

## The editor's own

None of these is in an exported picture.

| Shader | By | Does |
|---|---|---|
| `card_picture.frag` | `CardPicture` | A node's picture over a checkerboard, with the card's round corners |
| `outline_grow.frag` | `ElementOutline`, four times | Grows a shape, or shrinks it, along one axis |
| `outline_edge.frag` | `ElementOutline` | Draws a line at the edge of a shape |

**An outline is a closing and then a distance.** The element is copied at half its size. Grown by a
few pixels and shrunk by as many, it keeps its outside and loses the gaps between bars or letters.
Then for each pixel of the screen, the share of a small disc about it that lies in the shape says
how far the edge is, whichever way that runs:

```
distance ≈ |share - ½| · π · radius / 2
```

**How much of an element there is** is the largest of its alpha *and* its three colours. An `add`
element leaves its shader with an alpha of 0 (above), and would otherwise have no shape at all.
`ElementPictures` goes by the same.

**The frame's edge** counts as empty when the line is drawn, so that something as large as the
canvas is outlined just inside it, and as more of the same when the shape is shrunk, or it would
come away from the edge.

---

## Adding a shader

See [guides/add-a-shader-effect](../guides/add-a-shader-effect.md). The short version:
add the `.frag` to the `qt_add_shaders` `FILES` list in `gui/canvas/CMakeLists.txt`,
reference it as `qrc:/qt/qml/krave/canvas/shaders/<name>.frag.qsb`, and bind uniforms by giving
the `ShaderEffect` QML properties with **exactly the uniform names**.

---

## See also

- [3 · rendering](../3-components/rendering.md) — where these sit in the layer stack
- [node-reference § Blur](node-reference.md#blurnode--blur) — the properties that drive them
- [ADR-0012](../decisions/0012-blend-via-premultiplied-alpha.md) · [ADR-0013](../decisions/0013-transform-is-identity-blur-is-approximation.md) · [ADR-0033](../decisions/0033-particles-are-a-function-of-the-track.md) · [ADR-0034](../decisions/0034-a-mask-cuts-each-layer-with-a-picture-of-its-own.md)
