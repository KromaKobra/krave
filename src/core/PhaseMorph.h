#pragma once

namespace mv {

/// Turns one version of a sound into another.
///
/// For two stretches of the same music, which sound alike and whose waves are out of step: which
/// phase a stretch settles on depends on where it began. Fade between those, and a held note
/// that happens to be upside down in one of them disappears halfway. This turns the waves of the
/// one into those of the other instead, each note by itself, slowly enough that it cannot be
/// heard as pitch.
class PhaseMorph
{
public:
    /// How many frames it reads before and after the ones it writes.
    static constexpr int kReach = 4096;

    /// Writes `frames` frames, one array per channel: exactly `from` at the beginning, exactly
    /// `to` at the end. `frames` has to be more than twice kReach.
    static void run(const float *const *from, const float *const *to, float *const *out,
                    int frames, int channels);
};

} // namespace mv
