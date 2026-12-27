# Glitch and light sweep for text — design

**Status:** approved · **Date:** 2026-12-26

Two effects for the Text node that keep a title interesting for the length of a song: a glitch that
answers the music, and a streak of light that crosses the letters every few seconds.

"My call" marks a decision nobody asked for. Those are the ones to check while reading.

## Why

In the kaylec examples the artwork pulses, drifts and splits its colours, while the artist and title
under it never change for three minutes. The two effects were picked from eight moving sketches. They
share the work: the sweep is there in quiet parts, and the glitch lands on the drop.

## What somebody sees

Two new sections in the Text inspector, after Type. Both are off at first.

```
▾ Glitch         [on]
   Amount         [ 0.5   ]   can be linked to the music
   How often      [ 0.25  ]
   Colour split   [ 0.09  ]
▾ Light sweep    [on]
   Every          [ 4 s   ]
   Takes          [ 1 s   ]
   Width          [ 0.15  ]
   Colour         [ pink  ]
   Glow           [ 0.6   ]
```

### Glitch

The line is torn into nine flat slices. Some of them jump sideways, and red, green and blue come
apart. The pattern changes 20 times a second while it lasts.

- **Amount** is how violent it is. 0 is nothing, 1 throws a slice about half a letter's height. To
  glitch on the kick, set it to 0 and link it to the kick, with 1 at the loudest.
- **How often** is the share of moments that may glitch. Time is cut into half seconds, and each is in
  or out by chance. 1 is every hit, 0.25 about one in four. Krave does not know where the bars are, so
  "the first kick of each bar" is not possible.
- Without a link, Amount stays where it is set, so the text glitches by itself now and then. That way
  turning the switch on shows something at once (my call).
- **Colour split** is how far the colours come apart, as a fraction of the font size. 0 only tears.
- Every text tears by the same pattern, so artist and title jolt together (my call).
- It never blinks or flashes. The brightness of the text stays as it is (my call).

### Light sweep

A soft streak crosses from the first letter to the last, then waits for its next turn.

- **Every** is the time from one streak to the next, **Takes** how long one needs to cross. A Takes
  longer than Every counts as Every.
- **Width** is a fraction of the width of the written line, not of the node's box. The box in the
  kaylec examples is as wide as the canvas, and the streak would spend most of its time beside the text.
- **Colour** is pink at first. A pure white title cannot get any lighter, so white would not show.
- **Glow** is light around the letters the streak is passing. 0 is none.
- The text keeps its own colour everywhere else.

With both on, the light is part of the letters, so a glitch tears it too.

## What has to stay true

- **Both are worked out from the time in the track**, as a wiggle is. The preview, a seek and an
  export at any frame rate show the same picture. Paused, everything stands still.
  → [ADR-0030](../../decisions/0030-a-wiggle-is-a-function-of-the-track.md)
- Times are seconds of the video, as with Wiggle. A faster remix does not speed the sweep up.
- Sizes are fractions, so a small preview and a 4K export look alike.
- Amount, How often, Colour split, Width and Glow can be linked. Every and Takes cannot: a change
  would make the streak jump.
- With both off, a text is drawn exactly as it is today and costs nothing extra.
- With one on, the letters are as sharp and in the same place between hits as with it off.
- Nothing is cut off at the edge of the node's box.
- The file format stays at 4. Older projects open with both off.

## Not in this version

- Glitch and light sweep on Lyrics. The drawing is a piece of its own, so Lyrics can use it later.
- A Glitch node for the artwork or the whole picture.
- The other six ideas, and finding the beat or the bars of a song.

## Approaches

| Approach | Trade-off |
|---|---|
| **Settings on the Text node** | **Picked.** The smallest, and no graph has to change. Text only. |
| On Text and Lyrics together | Sung lines could glitch too, but it has to fit with how they come on, go off and glow. |
| Glitch as a node, like Blur | Could tear the artwork as well. Glitching only the text would mean rewiring it through a Merge. |

## How it is built

- **`TextNode`** gets the settings, and works out from the time alone where the streak is and which
  tear pattern is on. `SpectrumEngine::moveTo` tells it the time, as it does for Wiggle and Lyrics.
- **`gui/canvas/TextEffects.qml`** and **`shaders/text_effects.frag`** (new) draw both effects in one
  pass over the text. The text is made into a texture only while a switch is on.
- The glow is made from the soft copy that Lyrics already has, `LyricsBlur.qml`.
- **`TextInspector.qml`** gets the two sections.
- **`examples/kaylec-vis6.krv`** (new, my call): `kaylec-vis5` with both effects on for artist and
  title, and the glitch linked to its Kick. The other examples are left alone.

## Done when

- `kaylec-vis6` glitches on some of the kicks, artist and title together, and the streak crosses both
  in the quiet parts.
- The same moment looks the same when played, jumped to and exported.
- Every existing example draws exactly the pixels it does now.
- `kaylec-vis6` plays as smoothly as `kaylec-vis5`.

## Left to the builder

The exact defaults and slider ranges, the shape of the streak's edge, the wording of the hints.
