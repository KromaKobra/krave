#pragma once

namespace mv {

/// Makes `inFrames` of sound last `outFrames`, at the pitch it has. One array per channel.
///
/// Always the same answer for the same input. False, and silence, for a sound too short to
/// tell its pitch: a fifth of a second, about.
bool timeStretch(const float *const *in, int inFrames, float *const *out, int outFrames,
                 int channels, int sampleRate);

} // namespace mv
