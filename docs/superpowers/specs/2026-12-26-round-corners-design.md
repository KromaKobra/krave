# Round corners on an arc — design

**Status:** approved in chat, with the checkbox added on request · **Date:** 2026-12-26

Bars that taper to match the arc can have round corners. Where bars touch, the inside corner
between a tall bar and a shorter one is rounded the other way.

"My call" marks a decision nobody asked for. Those are the ones to check while reading.

## How it works for the creator

- A checkbox, **Round corners**, under **Bars match arc**. It shows only while Bars match arc is on
  and does something. **Off by default**, so nothing changes until somebody ticks it.
- Ticked, **Corner radius** sets how round. Unticked, Corner radius has no effect on bars that match
  the arc, as today, so its row is hidden then (my call).
- **Bar width below 1:** separate bars with round tops.
- **Bar width 1 and up:** one joined shape. Outer corners round outward, inside corners inward. Above
  1 a bar reaches past its slot over a shorter neighbour, as it does today, so outline layers at 1.12
  and 1.2 still stick out past the main one.
- A corner is never rounder than fits. Inside corners have less room the wider the bars: at width
  1.2, two fifths of a slot.
- Two bars of nearly the same height meet in a soft S, not in a small stair.
- The bottoms stay square on the arc.
- Joined bars blend their colour and reactive brightness from one to the next. Separate bars keep one
  colour each.

## Corner radius is measured on the finished picture

It is in pixels of whatever is being drawn, so a small preview shows rounder corners than the video.
It becomes **pixels of the project's canvas**, and is scaled with the picture.

- An export at the project's own size (1920 × 1080) does not change.
- An export at another size does: 4K corners become twice as many pixels, which is what makes them
  look like the preview. Today they come out half as round.
- This is for all bars with a corner radius, not only the new ones. The number in the file stays.

## Not in this version

- Straight and radial spectrums. Nothing about them changes but the scaling above.
- A gradual change from separate to joined. A Bar width linked to the music that crosses 1 jumps
  between the two.

## Approaches

| Approach | Trade-off |
|---|---|
| **In the shader behind Curve and Fluid** | **Picked.** It has the arc, the taper and two neighbours at a time. Clean at any size, and one shape has no seams. |
| Round each bar's own `Shape` | Hairline seams between touching bars, and every path is rebuilt each frame. |
| One large filled `Shape` | Tried for Curve: pinholes that sparkle as the bars move. |

## Done when

- With the box unticked, every project draws as it does now, but for the scaling above.
- With it ticked and a corner radius of 0, the bars stand exactly where the square ones do.
- Preview and export agree at any size.
