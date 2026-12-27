# Lyrics and fonts — design

**Status:** approved · **Date:** 2026-12-26

A Lyrics node that shows a song's words in time with the track, and a font picker for it and for
the Text node.

"My call" marks a decision nobody asked for. Those are the ones to check while reading.

## Why

Krave is for music videos in the style of nightcore channels such as Syrex. Those videos show the
lyrics, and Krave has no way to do it: its Text node holds one text that never changes.

It also has no way to choose a font. The kaylec examples use Noto Sans Condensed Light and Medium,
which the inspector cannot set, and a new Text node asks for Segoe UI, which this Fedora machine
does not have.

## The look to match

From 30 seconds each of [Wherever You Go](https://www.youtube.com/watch?v=o_HNk-Eoqyw),
[Stereo Love](https://www.youtube.com/watch?v=us7b73z9Qrc) and
[The Storm](https://www.youtube.com/watch?v=SnyPoHdjDCM), frame by frame:

- One line at a time, centred in a frosted strip along the top. `examples/kaylec-vis4.krv` already
  has that strip and the thin line under it.
- A line fades in over about 0.2 s and out over about 0.2 s. It does not move or react to the beat.
- It is gone before the next one comes. The strip stays empty while nobody sings.
- White, bold, rounded letters, a tight glow in a colour from the artwork, a soft dark shadow just
  below. Capitals are about 3.6% of the picture's height.

## Goals

- Import an `.lrc` file and have a finished-looking lyric video without touching another setting.
- When the Remix speed changes, the lyrics keep to the music.
- Many ways for a line to come on and go off, by the line, by the word or by the letter.
- Any font installed on the computer, for Lyrics and Text, found by typing part of its name.
- The preview, a seek and an export show the same words in the same place at the same moment.

## Not in this version

- Timing lines inside Krave, by tapping along or by dragging on the timeline.
- Words lighting up as they are sung. Times inside a line are read past.
- More than one line on screen, as in a scrolling list or a crossfade.
- Looking lyrics up online, or other formats than `.lrc`.
- Correcting an `.lrc` for a track that was sped up *before* it was imported (my call). The file has
  to fit the track as imported, at 1×.
- Glow and shadow for the Text node (my call).
- Fonts that come with Krave, or that travel inside a project.

## What would make it a failure

- The words drift from the music after a change of speed, or in the export.
- An existing project looks any different. The Text node changes underneath, so this is a real risk.
- Words shift sideways when a line is split into words or letters.
- An `.lrc` that is slightly out of the ordinary shows nothing and does not say why.
- Playback gets less smooth while a line is on.

---

## What somebody sees

Add → Lyrics. The new node sits in the top strip, white and bold with a blue glow, fading like
Syrex's. It shows nothing until it has words.

```
 Properties
 ≡ Lyrics                                  [Lyrics]
 ▾ Lyrics     [ Import .lrc…                      ]
              ┌───────────────────────────────────┐
              │ [00:12.40]Shoulder to shoulder    │
              │ [00:15.10]And even though we're…  │
              └───────────────────────────────────┘
              42 lines, 0:10 to 2:27.
              Delay                     [  0 s    ]
              Longest line              [  5 s    ]
              Gap between lines         [  0.1 s  ]
 ▾ Type       Font     [ Quicksand              ▾ ]
              Weight   [ Bold                   ▾ ]
              Italic · Size · Letter spacing · Capitals · Alignment · Too long · Colour
 ▾ Glow       [on]  Colour · Size · Strength
 ▾ Shadow     [on]  Colour · Size · Across · Down
 ▾ Coming on  (•Fade•) ( Rise ) ( Drop ) ( Zoom ) ( Focus ) ( Typewriter ) ( Word by word )
              Time · In pieces · Overlap · Order · Fade · Slide X · Slide Y · Zoom ·
              Turn · Blur · Movement
 ▾ Going off  the same
 ▸ Layer      ▸ Placement      ▸ Wiggle                              (as on every layer)
```

### Words and times

**Import .lrc…** copies the file's text into the project. The text box shows it and can be edited:
fix a typo or a time, or paste lyrics from a web page. The line under it says what Krave made of
it, or what is wrong: *3 lines have no time and are not shown.*

The project holds the words, not a path to the file, so it opens on another computer and undo
covers it. Reusing the project for another song means importing that song's words.

**What is understood** (my call, from what files in the wild contain):

- `[mm:ss]`, `[mm:ss.x]`, `[mm:ss.xx]`, `[mm:ss.xxx]`, `[mm:ss:xx]`. Several in front of one text
  repeat it, as a chorus.
- Times inside a line, `<mm:ss.xx>`, are taken out. One at the very end is when the line ends.
- `[offset:±ms]`: positive shows the words sooner. Other tags are skipped.
- Lines in any order. Two texts at the same time are one line with two rows, for a translation.
- UTF-8, UTF-16 with a byte order mark, and Latin-1 when it is neither.

**When a line is on.** It starts at its time. It ends at the first of these that the file has: its
own end time, or an empty line with a time. If it has neither, it ends *Longest line* after it
started. In every case it is gone by *Gap* before the next line starts.

**Delay** moves every line: above 0 the words come later, below 0 sooner. It is for a file made for
another edit of the song, with a longer intro say.

**Speed.** Times, Delay and Longest line belong to the song, so all three are divided by the Remix
speed. At 1.25× a line timed at 60 s is on at 48 s. The Gap and the times of coming on and going off
belong to the picture, and a 0.2 s fade stays 0.2 s at any speed (my call).

### Type

- **Size** is a fraction of the canvas's height, as on the Text node. **Letter spacing** is a
  fraction of the size, so it keeps its look at any size.
- **Capitals**: as written, all, or none.
- **Too long**: a line wider than the node's box is made smaller until it fits, or goes on in
  another row. Smaller is what a new node does, since the strip has room for one row.
- **Alignment** and **Colour** as on the Text node.

### Coming on and going off

Each has the same settings, and they add up: a line can rise, fade and sharpen at once.

| Setting | What it does | At first |
|---|---|---|
| Time | How long the whole line takes, 0–3 s | 0.2 s |
| In pieces | The whole line, words, or letters | the line |
| Overlap | How much neighbouring pieces overlap: 0 is one after another, 1 all together | 0.5 |
| Order | First to last, last to first, from the middle, random | first to last |
| Fade | On or off | on |
| Slide X, Slide Y | Where it comes from or goes to, as a fraction of the canvas. Above 0 is to the right and below | 0 |
| Zoom | The size it comes from or goes to. 1 is no zoom | 1 |
| Turn | The angle it comes from or goes to | 0° |
| Blur | How far out of focus it starts or ends | 0 |
| Movement | Even, Soft, or Overshoot | Even |

The buttons above fill these in, as the Remix styles do. The one that matches is lit.

Between lines the node draws nothing, and its card in the graph has no picture (my call).

A line too short for both gets both in proportion. Random is random but fixed: the same line always
comes on the same way.

### Fonts

The font list is a dropdown that narrows as you type. Each name is drawn in its own font, and
stepping through the closed list with the arrow keys tries each font on the canvas.

- **System font** comes first, and is what a new Text or Lyrics node has (my call; it was Segoe UI).
- **Weight** offers the weights that font has. Bold is always there, since Qt can make one.
- A font that isn't installed stays in the project. The list shows it as *not installed*, and a
  note names what is drawn in its place.
- Fonts that cannot draw their own name, such as symbols, are listed in the ordinary typeface.

---

## Approaches

**How a line comes on and goes off:**

| Approach | Trade-off |
|---|---|
| Move the line as one piece | Simple, and enough for Syrex. Nothing word by word. |
| **Make the line of pieces: itself, words or letters** | **Picked.** Every effect works on any of them. Each piece has to sit exactly where ordinary text would put it. |
| Sweep a mask over the finished line | Good wipes, but words cannot move by themselves. |

**The font picker:**

| Approach | Trade-off |
|---|---|
| Quilt's dropdown as it is | Works today, every name in one typeface. |
| **A searchable list with each name in its font** | **Picked.** |

The list becomes a small addition to Quilt, not a new control in Krave: an option of its `ComboBox`
may name a `font`. The dropdown already filters as you type, and any app that offers fonts needs the
same thing. Krave's released Quilt ignores the unknown field, so nothing breaks before the next
Quilt release: names are in one typeface until then.

A whole font control in Quilt was left out. Which weights exist and which fonts can draw their own
name are questions for C++, and Quilt's controls are QML.

## How it is built

- **`src/document/Lyrics.{h,cpp}`** (new): text in, timed lines out. It has no node and no clock, so
  every oddity of the format gets a plain test.
- **`LyricsNode`** in `src/document/Node.h`: the settings, and `showAt(seconds, speed)`, called once
  a frame beside `wiggleTo`. It works out the line, its pieces and how far each has come on, from
  the time alone, and remembers nothing from the frame before.
  → [ADR-0030](../../decisions/0030-a-wiggle-is-a-function-of-the-track.md)
- **`SpectrumEngine`** passes the time of the frame and the speed of the sound that frame was
  heard in. That is the speed playing, not the one set a moment ago and still being made.
- **`gui/canvas/LyricsLayerView.qml`** (new) places the pieces and draws them. A hidden `TextEdit`
  lays out the whole line and says where each piece starts, which keeps `gui/canvas/` free of C++
  types.
- **`gui/canvas/shaders/lyrics.frag`** (new) puts text, glow and shadow together in one pass.
  Letters carry how far they have come on in their colour, so the glow fades with its letter.
- **`src/engine/SystemFonts.{h,cpp}`** (new), context property `systemFonts`: the families, their
  weights, and what is drawn for one that is missing.
- **`TextNode`**: `bold` becomes `fontWeight`, and gets `italic`. A project that says `bold` still
  loads, as weight 700 or 400, which is what it asked for before.
- **Links to the music**: size, letter spacing, glow and shadow can be linked. Times and movements
  cannot (my call): they say how a moment looks, and a link would make it depend on how the
  playhead got there.
- The file format stays at 4. New settings and node types never changed it.

### Tried out first

| Question | Result |
|---|---|
| Do words and letters land where ordinary text has them? | Yes, pixel for pixel, for 5 lines with kerning, wrapping and Japanese. The one exception: joined letters such as "ffi" come apart when split into letters. |
| Does the glow fade evenly with the text? | Within 3 of 255 with Qt's curve text renderer. The default renderer is off by up to 59, because it smooths edges in colour. |
| Can 253 fonts each draw their own name? | All at once takes 0.2 s, so only the rows in view may load theirs. |

Scripts that join their letters, such as Arabic, are split into words even when letters are asked
for (my call).

## Order of work

Each step leaves Krave working.

1. Fonts: the Quilt option, `SystemFonts`, the Text node.
2. Lyrics: reading the file, the node, the plain line with its fade.
3. Glow, shadow, and the rest of coming on and going off.
4. An example project, the measurement, the documentation and an ADR. The example's words are written
   for it: a real song's lyrics are not ours to publish.

**Quilt 1.2.0** has to be released by its owner. Until then Krave stays on 1.1.0.

## How we know it is done

- `kaylec-vis4` with a Lyrics node and an `.lrc` looks like the reference beside a Syrex frame.
- At 1× and at 1.25×, the line on screen is the one being sung, in the preview and in an exported
  file.
- Every example opens and draws exactly the pixels it does now.
- With a lyric line on, `kaylec-vis4` plays at the frame rate it has without one, within the spread
  of repeated runs.

## Left to the builder

The numbers behind the style buttons, the ranges of the sliders, the wording of hints, the icon.
