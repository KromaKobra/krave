#pragma once

namespace mv {

/// Turns the sound down for just as long as it is too loud.
///
/// A boost pushes a finished track past full scale, where it is cut off flat, and that
/// crackles. This sees a peak coming and is already down when it arrives, so nothing is cut.
class Limiter
{
public:
    /// A little under full scale, because AAC gives peaks back slightly higher than it got them.
    static constexpr float kCeiling = 0.97f;
    /// How far ahead it looks, and so how long it takes to turn down.
    static constexpr double kLookAheadSeconds = 0.005;
    /// The time constant of coming back up. Slower than the bass, or it would follow every wave
    /// of it, and that is distortion too.
    static constexpr double kReleaseSeconds = 0.08;
    /// The run-up a piece from the middle of a track needs, as with Equalizer.
    static constexpr double kSettleSeconds = 1.0;

    static int lookAhead(int sampleRate) { return int(kLookAheadSeconds * sampleRate); }

    /// In place, one array per channel. The last lookAhead() frames are only looked at, and may
    /// come out too loud. A sound that stays under the ceiling is not touched at all.
    static void process(float *const *samples, int frames, int channels, int sampleRate);
};

} // namespace mv
