#include "TimeStretch.h"

#include <signalsmith-stretch.h>

#include <algorithm>

namespace mv {

bool timeStretch(const float *const *in, int inFrames, float *const *out, int outFrames,
                 int channels, int sampleRate)
{
    // It draws random phases for the longest stretches, and without a seed of ours they would be
    // others every time. Two renders of one remix have to be the same.
    constexpr long kSeed = 1;
    signalsmith::stretch::SignalsmithStretch<float> stretcher(kSeed);
    stretcher.presetDefault(channels, float(sampleRate));
    // Writes the silence itself when it has to say no.
    return stretcher.exact(in, inFrames, out, outFrames);
}

} // namespace mv
