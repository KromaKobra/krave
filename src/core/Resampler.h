#pragma once

#include "AudioBuffer.h"

#include <QVector>

namespace mv {

/// Reads a track at another speed, the pitch going along with it.
///
/// Every output frame is worked out from the source around it and from nothing else, so any
/// stretch of the output can be asked for by itself. That is what lets the cores share a
/// track with nothing to hear where their parts meet.
class Resampler
{
public:
    /// `step` is how many source frames go by for each frame that comes out: 1.25 is a
    /// quarter faster.
    explicit Resampler(double step);

    /// Writes `frames` frames to `out`, one array per channel, the first of them being what is
    /// at `firstFrame` of the source. That may lie between two frames, and outside the track,
    /// where there is silence.
    void read(const AudioBuffer &from, double firstFrame, int frames, float *const *out) const;

private:
    double m_step;
    int m_halfWidth = 0; ///< how many source frames count, to either side
    /// The filter at each of kPhases places between two source frames, one after another.
    QVector<float> m_filter;
};

} // namespace mv
