# ADR-0028 — An element's picture is a copy of the preview's own

**Status:** Accepted · **Source:** `gui/stage/*.qml`, `src/engine/ElementPictures.h`, `VisualizerCanvas.layerItem`, `RenderList::rowsOf` · **Pinned by:** `cardsGetPictures`, `aCopyHasTheWholePlacement`, `pointingFadesTheRest`, `selectingOutlinesTheElement`, `aClickReachesEachElementInTurn`, `anExportedFrameHasNoMarks`

## Context

In a large project nobody could tell which node was which part of the picture. Four things in the
editor answer that, and all four need one element of the picture **alone**: the pictures on the
cards, the fade when the pointer rests on a node, the line round what is selected, and finding
out what was clicked on the canvas.

Nor do boxes tell them apart. In `SyrexAttemptv5` three spectrums draw the same hill in the same
place, one under the other.

## Decision

**Take a texture of the item the preview has already drawn it in.** Every row of the render list
is one item of `VisualizerCanvas`, with its placement, its blurs and its blend.
`layerItem(row)` hands it out, and `gui/stage/` does the rest:

| File | What it takes | How often |
|---|---|---|
| `PictureTaker` | Every element a card in view needs, small, in one sheet, read back to memory | After an edit; twice a second while playing |
| `CanvasMarks`, `ElementCopy` | The rows pointed at, live, over a dark veil | While pointing |
| `ElementOutline` | The rows selected, live and small, for a shader to find the edge of | While selected |
| `ElementPicker` | 9 × 9 px of every element about the pointer, read back | One click |

**What a node stands for is C++'s to say**: `RenderList::rowsOf` → [render-list](../4-code/render-list.md#what-a-node-stands-for).

The cards' pictures go through memory, because a panel can be in a window of its own and two
windows cannot share a texture. The rest lie over the canvas, in its window, and stay textures.

### What was turned down

**A second canvas**, drawing one element. It is less to explain, but every bar of every spectrum is
moved by a binding on the main thread, and in a large project that thread already has no time left
while a track plays.

**Darkening the others inside the canvas.** Then `gui/canvas/` would know about the editor, and an
export is one forgotten flag away from having it in the video.

**Working out what is under the pointer** from positions and sizes. A rotated, blurred, arced
spectrum has a box that is mostly empty, and "what can be seen" is what the user clicked on.

## Consequences

Whatever a node type comes to look like, it has a picture, a fade, an outline and can be clicked,
with no code of its own.

**An export cannot have any of it.** It draws a canvas of its own, and nothing in `gui/canvas/`
knows of this. `anExportedFrameHasNoMarks` compares the frames.

Two rules for whoever touches the canvas, both about what a texture of an item leaves out: the
item's **own** transform, opacity and visibility.

- Copy what `layerItem` returns, never something inside it, or the copy is without its placement.
- Hide a layer on that same item. Then a hidden element can still be shown on its card.

**It was measured**: `SyrexAttemptv5` playing, 26 cards with pictures, on an RX 7700 XT and a debug
build. 60 fps with nothing selected, one, all, or one pointed at, as without any of it. What did
cost was not the graphics card but the main thread: looking through the pixels of each copy again
for every card took 68 ms. They are looked through once
(`manyCardsOfOneElementAreAsQuickAsOne`).

With the canvas at its full 1920×1080 that is still so. On the processor's own graphics (Radeon 610M,
two compute units) it is 55 to 60 fps, but 31 with the canvas at full size and all nine elements
outlined at once.

The copies on a sheet do not touch. It arrives in pixels of the screen, and at 125% the edge of one
copy lies in the middle of a pixel (`aSheetIsCutCleanlyOnAnyScreen`).

## Revisiting it

A card's picture is at most half a second behind the music. Live ones would need the graph and the
canvas in one window, or a way to share textures between two.

A project of hundreds of elements would make the sheet's squares small: together they never exceed
two million pixels (`ElementPictures::cellSize`).
