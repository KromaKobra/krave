# 4 · The remix pipeline

**Sources:** `src/core/RemixSettings.h`, `src/core/Remixer.*`, `src/core/Resampler.*`, `src/core/TimeStretch.*`, `src/core/PhaseMorph.*`, `src/core/Equalizer.*`, `src/core/Limiter.*`, `src/engine/RemixRenderer.*`, `src/engine/AudioEngine.*`

From the settings of the Audio node to another `AudioBuffer` under the playhead. Why it is done
this way: [ADR-0031](../decisions/0031-a-remix-is-a-new-track.md).

---

## From a click to the speakers

```
AudioNode property written                                              [GUI]
  → NodeGraph::graphChanged                    any edit at all, so most of these stop here:
  → AudioEngine::setRemix(node->remix())       nothing to do if the settings are the same
  → RemixRenderer::render                      waits for the end of the turn, and for the one before
      Remixer::render + AudioBuffer::computePeaks           [pool thread, and Remixer's own pool]
  → RemixRenderer::rendered                                               [GUI]
  → AudioEngine::takeOver
      PcmCursorDevice::replaceBuffer           the same moment of the song, 20 ms of fade
  → AudioEngine::soundChanged
      SpectrumEngine::replaceBuffer            the bars keep their state; the words get its speed
      the timeline: duration, waveform, ruler
```

Three signals that are easy to mix up:

| Signal | Means | The bars |
|---|---|---|
| `trackChanged` | another file | start from rest |
| `soundChanged` | another file, or the same one remixed | carry on |
| `seeked` | a jump | start from rest |

**A track that has just been imported is still `loading` until its remix is there.** The one before
it stays until then. Otherwise the first second of a nightcore project would be heard at the
original speed.

**It starts at the end of the turn of the event loop**, because a style writes eight properties one
after the other. **What is being made is finished, not given up**, when a newer request comes. A
drag then plays every version there is time for; giving up would be silence until the drag ends.

`finishRemix()` waits for all of it on the spot. `ExportController::start` calls it before asking
how long the track is.

---

## The stages

`original → speed and pitch → equalizer → limiter → heard`

| Stage | How | Worth knowing |
|---|---|---|
| `Resampler` | Windowed sinc at any step, read from any position | Reading faster is higher *and* shorter. When that is what is asked for, this is the whole job. It also filters out what would fold back |
| `TimeStretch` | Signalsmith Stretch, in `third_party/` | Only when pitch and length part ways (`RemixSettings::stretches`). The resampler has put the pitch right by then, so this one changes the length alone |
| `Equalizer` | Five biquads: a shelf, three bells, a shelf | A band at 0 dB is left out |
| `Limiter` | Looks 5 ms ahead, never above 0.97 | Always last. Below the ceiling it changes no sample |

---

## Pieces

Every stage but the resampler remembers what it has heard, so a track cannot simply be cut up and
handed to the cores. Each piece starts early enough to have forgotten the difference.

| | Length | Starts early by | Joined by |
|---|---|---|---|
| resampler, equalizer, limiter | 10 s | the time the last two take to settle, 1.1 s | nothing: the samples are the same as in one go |
| stretch | about 20 s, all equal | 0.75 s, and ends as much late | `PhaseMorph`, over 1 s |

**A stretch cannot be cut without a trace.** Which phase it settles on depends on where it began, so
two pieces hold the same note with its wave in different places. Fading from one to the other
cancels it: a held bass note dipped by 11.5 dB, even with the join put where the two agreed best.
`PhaseMorph` turns the waves of the one into those of the other instead, each note by itself. What
is left is 0.2 dB.

**The lengths are constants.** The same settings give the same samples on every computer.

---

## The playhead across a swap

A faster track is a shorter one, so the same moment is somewhere else in it. The sink is left
running, and 100 ms of the old version are already in it:

```
cursor' = cursor × old speed / new speed          where the device reads on
heard'  = cursor' - (cursor - heard)              as far behind it as before
```

`PcmCursorDevice` holds a mutex for this. `readData()` runs on whatever thread the platform likes,
and buffer, cursor and fade have to change together. The version faded out is let go of on the GUI
thread (`dropFaded`): giving back a hundred megabytes inside `readData()` would be heard.

---

## How long it takes

A four-minute track, in the debug build, on a Ryzen 5 7600X:

| | 10 threads | 4 threads | 2 threads |
|---|---|---|---|
| Nightcore: the speed alone | 60 ms | 90 ms | 180 ms |
| The same with bass | 70 ms | 110 ms | 200 ms |
| Pitch kept, with bass | 380 ms | 650 ms | 1070 ms |
| Then one band of the equalizer | 30 ms | 40 ms | 80 ms |

The last row is why `Remixer` keeps the stretched version: with it, a band can be dragged as smoothly
on a track whose pitch is kept.

The DSP files are compiled with `-O3` in **every** configuration (`src/core/CMakeLists.txt`), since
`scripts/build.sh` makes a debug build and without it all of this takes ten to twenty times as long.

---

## Where the traps are

- **Compare, never assume.** `graphChanged` fires sixty times a second under a drag of any card.
  `setRemix` has to stay cheap when nothing in the remix is different.
- **A new stage goes before the limiter**, and what it remembers goes into the lead-in in
  `Remixer::render`. Forget that, and there is a click every ten seconds:
  `cuttingTheTrackUpChangesNothing`.
- **`AudioEngine::buffer()` is the remix.** The original is there for the next remix only. Nothing
  that shows or plays anything may read it.

---

## See also

- [3 · audio-and-analysis](../3-components/audio-and-analysis.md) — what is before and after this
- [node-reference § AudioNode](node-reference.md#audionode--audio) — the settings and their ranges
- [export-pipeline](export-pipeline.md#ffmpeg-arguments) — how a remix gets into the video
