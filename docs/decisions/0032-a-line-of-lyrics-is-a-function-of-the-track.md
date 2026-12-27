# ADR-0032 — A line of lyrics is a function of the time in the track

**Status:** Accepted · **Source:** `src/document/Lyrics.*`, `src/document/Node.h` (`LyricsNode`), `src/engine/SpectrumEngine.cpp`, `gui/canvas/LyricsLayerView.qml`, `gui/canvas/shaders/lyrics.frag` · **Pinned by:** `anyOrderOfFramesGivesTheSame`, `theSpeedMovesTheTimesAndNotTheFade`, `theLineIsTheOneBeingHeard`, `anExportShowsTheSameLines`, `piecesLandWhereTheLineWould`

## Context

Nightcore videos show the words of the song, a line at a time, each coming on and going off by
itself. Every creator wants that movement different: a fade, a word at a time, letters falling in.

Movement of this kind is what QML has animations for. Here a frame is reached in three ways: played
live, exported at the frame rate the creator picked, and jumped to on the timeline. And the track
they are timed to may be played faster than it was sung, which is the whole point of nightcore.

## Decision

**What is on screen is worked out from the time in the track and the speed it is heard at, and
nothing is kept from the frame before.** `LyricsNode::showAt(seconds, speed)` is called once a frame,
beside `wiggleTo` ([ADR-0030](0030-a-wiggle-is-a-function-of-the-track.md)), in the preview and in an
export alike. It publishes the line, the pieces it is made of, and how far on each of them is, 0 to
1. The canvas draws that and has no time of its own: no animation, and no `Qt.callLater`, which runs
after an export has drawn its frame.

**There are two kinds of seconds.** The times of the words are the *song's*, and are divided by the
speed. A line sung at 60 s is on at 48 s in a remix that is 1.25× as fast. How long it takes to come
on is the *video's*: a fade of 0.2 s is one at any speed. The speed is that of the sound the frame was
heard in, not the one just set and still being made.

**The words are in the project**, as the text of the `.lrc` file with its times, not as a path to it.
That is the one thing about a song a project holds. It is somebody's work, corrected by hand, and
has to be in undo. The rule about audio stands as it is: there is still no path in a `.krv`.
→ [ADR-0017](0017-no-audio-path-in-project.md)

**A line is made of pieces, and one movement works on any of them**: the line itself, its words or
its letters. A hidden `TextEdit` lays out the whole line and says where each piece begins, so a word
on its own is exactly where it is in the line.

### Letters are not drawn in their colour

They are drawn into a texture as `(f, 0, 1)` times how much of the pixel they cover, where `f` is how
far on the letter is. Blurred copies of that texture become the glow and the shadow. So for every
pixel the shader knows how much letter is near *and* how far on that letter is, and the glow of a
word that is half on is half there, beside the full glow of the word before it.
→ [shaders § A line of lyrics](../4-code/shaders.md#a-line-of-lyrics)

### What was turned down

**QML animations, started when the line changes.** They would run on through a pause, start from the
beginning on a seek into the middle of a fade, and be another picture at another frame rate.

**Linking the times or the movements to the music.** A line that is on for as long as the bass is
loud depends on how the playhead got there. `LyricsNode::canBeDriven` leaves them out. Size,
spacing, glow and shadow say how a moment looks, and can be linked.

**A shadow and a glow as items of their own.** They are *behind* the letters, and a letter that is
half on would show them through itself.

**A mask swept over the finished line.** It wipes well, but words could not move by themselves.

## Consequences

The preview, a seek and an export at any frame rate show the same line in the same place at the same
moment. Measured with a beep at the start of every line, each is there on the frame its beep starts,
at 1× and at 1.25×.

Random orders are part of the look of finished projects. They come from a hash of our own, seeded
with the line's place in the song. Changing it changes their pictures.

Joined letters, such as "ffi", come apart when a line is split into letters. In a script that joins
all of them, a word stays whole.

A node shows one line at a time. A scrolling list, or one line fading into the next, takes a `showAt`
that publishes more than one.

## Revisiting it

Words that light up as they are sung need the times inside a line, which `readLyrics` takes out
today. They fit the same scheme: another amount for each piece, worked out from the same time.
