# ADR-0031 — A remix is a new track, made whole and swapped in

**Status:** Accepted · **Source:** `src/core/Remixer.*`, `src/engine/RemixRenderer.*`, `src/engine/AudioEngine.*`, `src/document/Node.h` (`AudioNode`) · **Pinned by:** `aRemixKeepsThePlaceInTheSong`, `theSameOnOneCoreAndOnMany`, `anExportCarriesTheRemix`, `theRemixIsSavedWithTheProject`

## Context

Nightcore and slowed, bass-boosted versions are a common kind of music video, and they had to be
made in another program first. Krave was to change the speed, the pitch and the equalizer itself,
while the music plays.

An audio editor does this with effects on the way to the speakers. Krave has two more readers of
the sound. The bars are drawn from `(buffer, time)`, and an export reads the track faster than it
plays. → [1 · Context](../1-context/README.md#the-founding-idea)

## Decision

**After each change the whole track is made again, in the background, and playback fades over to
it.** The result is an `AudioBuffer` like the one that was decoded. The speakers, the analysis, the
waveform and the export read that one buffer, and none of them knows that there is such a thing as
a remix.

- `Remixer` makes it, on all but two of the cores. A four-minute track takes well under half a
  second even in the slowest case. → [4 · remix-pipeline](../4-code/remix-pipeline.md#how-long-it-takes)
- `RemixRenderer` makes one at a time. The newest request waits, the ones before it are forgotten.
- `AudioEngine` keeps the original beside it, for the next change.
- **Every time in the editor is a time in the remix.** The timeline gets shorter when the track
  gets faster, and the playhead stays at the same moment of the song.
- **With nothing changed, nothing is done**: the original buffer is used as it is, and an export
  takes its sound from the imported file, as it always has.

### The settings are the Audio node's

There is exactly one of those in every project, and it had no settings. Saving, undo, reset and the
rows of the inspector came with putting them there.
→ [ADR-0020](0020-member-properties-and-meta-walk.md)

So a remix is part of the *project*, not of the track. A project saved as nightcore makes nightcore
of whatever is imported into it, which is what a template is for.
→ [ADR-0017](0017-no-audio-path-in-project.md)

They cannot be linked to the music, like no setting of an audio node can.

### What was turned down

**Effects in the audio callback.** Changes would be heard at once. But the bars and the export would
each need the same effects again, in step with the first, and a pitch shifter is late by a tenth of
a second that every one of them would have to make up for.

**ffmpeg's filters.** No code to write. Good pitch correction (`rubberband`) took 3.5 to 5 seconds
per change, and not every ffmpeg is built with it.

## Consequences

A change is heard a moment later, not on the spot, and on an old computer with two cores that moment
is over a second when the pitch is kept.

A remixed track is in memory twice, and three times when its pitch is kept: 90 MB more for each
four minutes, or 180.

The sound is the same on every machine only because the pieces it is made in have a fixed length.
**Never derive that length from the number of cores.**

## Revisiting it

A setting that changes over the track, such as a filter that opens before the drop, still fits: it
is a function of the time in the track. A live input would not, and nor does anything else here.

A reverb goes before the limiter. It remembers more than a second of sound, so the lead-in of a
piece has to grow with it.
