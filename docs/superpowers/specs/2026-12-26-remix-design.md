# Remixing — design

**Status:** built · **Date:** 2026-12-26

Change the sound of the imported track inside Krave: faster, slower, higher, lower, equalized.
What is heard, what the visuals react to and what is exported are the same sound.

"My call" marks a decision nobody asked for. Those are the ones to check while reading.

## Why

Krave is for stylized music videos, and nightcore and slowed, bass-boosted versions are a common
kind. Today the remix has to be made in another program and imported. Doing it here means one app
covers the whole production, which is worth something to a creator and to whoever markets Krave.

## Goals

- Nightcore or slowed in one click, from a track that is already open.
- Speed; a box that keeps the pitch while the speed changes; pitch by hand; an equalizer.
- A change is heard while the music plays, without a gap and without losing the place in the song.
- The bars react to the remix, and the exported video carries it.
- It is saved with the project and can be undone, like every other setting.

## Not in this version

- Reverb. "Slowed + reverb" is the obvious next style, and there is a place for it (§ The sound).
- Settings that change over the track, cutting, looping, several tracks.
- Saving the remixed sound by itself, as a WAV or MP3.
- Styles of one's own. A saved project already does that job.

## What would make it a failure

- The exported sound differs from the preview, or the bars drift from the music.
- Playback stutters while a slider is dragged.
- A bass boost crackles.
- A project that remixes nothing sounds or exports any different from before.

## What somebody sees

A **Remix** button beside the volume. It opens the Audio node's settings, in the Properties panel
like every other node's. Once something is changed the button says what: `Remix  1.25×`.

```
 Properties
 ≋ Audio                                    [Audio]
 ▾ Node      Name            [ Audio           ]
 ▾ Remix
   ( Original ) (•Nightcore•) ( Slowed )
   ( Slowed + bass ) ( Bass boosted )
   Speed                     [▓▓▓▓▓▓▓░░ 1.25 × ]
   Keep the pitch            [ ]
   Pitch                     [    ▓    0 st    ]
   Sounds 3.9 semitones higher. Plays in 3:12 instead of 4:00.
 ▾ Equalizer
   Bass                      [    ▓    0 dB    ]
   Low mids   Mids   High mids   Treble        (the same)
```

- **Speed** 0.5–2 on a drag, 0.25–4 typed. By itself it moves the pitch too, as a record does.
- **Keep the pitch** takes that part out again.
- **Pitch**, in semitones, comes on top of whatever the speed does: ±12 on a drag, ±24 typed.
- **Equalizer**: five bands, ±12 dB on a drag, ±24 typed.
- **Styles** are buttons that fill in all of these. The one that matches is lit, and none is once
  something is changed. A click is one undo.

| Style | Speed | Bass | Treble |
|---|---|---|---|
| Original | 1 | 0 | 0 |
| Nightcore | 1.25 | 0 | 0 |
| Slowed | 0.85 | 0 | 0 |
| Slowed + bass | 0.85 | +8 | 0 |
| Bass boosted | 1 | +8 | 0 |

The numbers are my call. Every time in the editor is a time in the remix: the timeline gets
shorter when the track gets faster, and the playhead stays at the same moment of the song.

## Approaches

| Approach | Trade-off |
|---|---|
| **Make the whole remixed track again after each change, in the background and on every core, then fade playback over to it** | **Picked.** Everything after it reads one finished buffer, as it does today, so the preview, the bars, a seek and an export cannot disagree. Costs a moment of work per change and memory for a second copy of the track. |
| Effects in the audio output, live | No wait. But the bars and the export would each need the effects again, kept in step with the first, against the founding idea of Krave. |
| ffmpeg's filters | No code to write. But 3.5 to 5 s per change for good pitch correction, and not every ffmpeg has that filter. |

Measured on a Ryzen 5 7600X with a four-minute track: the slowest case, a changed speed with the
pitch kept, takes about 2 s on one core and 0.4 s on ten.

## Decisions

- **The settings live on the Audio node** (my call). Every project has exactly one and it had none.
  Saving, undo, reset and the rows of the inspector then come from what is already there.
- **So a remix is part of the project** (my call): open a nightcore template, drop in any track,
  and it is nightcore. The file format stays at 4; new settings of a node never changed it.
- **Signalsmith Stretch** does the part that needs it, changing length without changing pitch.
  MIT-licensed, three header files, copied into `third_party/`. A plain change of speed does not
  go through it and stays clean.
- **A limiter comes last**, so that a boost gets louder and not distorted.
- **Nothing changed means nothing done.** The original buffer is used as it is, and an export
  still takes its sound from the file that was imported.

## The sound

`original → speed and pitch → equalizer → limiter → what is heard`. A reverb would go before the
limiter.

The track is made in pieces of a fixed length, one per core at a time. The length does not depend
on the machine, so the same settings give the same samples everywhere. Where two stretched pieces
meet they overlap by a second, and in that second the waves of the one are turned into those of the
other. (The first idea, a plain fade put where they agree best, still made a held bass note dip by
11.5 dB.)

## Left to the builder

Filter orders and windows, the fade's length, the wording of the hints.
