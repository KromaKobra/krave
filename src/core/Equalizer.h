#pragma once

#include "RemixSettings.h"

#include <QVarLengthArray>

namespace mv {

/// The five bands of a remix: a shelf at either end and three bells between them.
///
/// It remembers the sound just before, so a piece from the middle of a track needs a run-up:
/// kSettleSeconds of what comes before it, thrown away afterwards.
class Equalizer
{
public:
    /// The slowest band has forgotten how it started to a hundred millionth by then.
    static constexpr double kSettleSeconds = 0.1;

    Equalizer(const std::array<double, RemixSettings::kBands> &gains, int sampleRate);

    /// In place, one array per channel. Starts from rest every time.
    void process(float *const *samples, int frames, int channels) const;

private:
    /// A biquad, normalized so that a0 is 1.
    struct Filter
    {
        double b0, b1, b2, a1, a2;
    };
    QVarLengthArray<Filter, RemixSettings::kBands> m_filters; ///< the bands that do something
};

} // namespace mv
