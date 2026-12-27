#include "Limiter.h"

#include <QVector>

#include <algorithm>
#include <cmath>

namespace mv {

void Limiter::process(float *const *samples, int frames, int channels, int sampleRate)
{
    float loudest = 0.0f;
    for (int c = 0; c < channels; ++c) {
        for (int i = 0; i < frames; ++i)
            loudest = std::max(loudest, std::abs(samples[c][i]));
    }
    if (loudest <= kCeiling)
        return;

    // A hair under it, for the rounding.
    constexpr float target = kCeiling * 0.9999f;
    const int window = std::max(1, lookAhead(sampleRate));
    const double release = 1.0 - std::exp(-1.0 / (kReleaseSeconds * sampleRate));

    // How far each frame would have to be turned down by itself.
    QVector<float> needed(frames);
    for (int i = 0; i < frames; ++i) {
        float peak = 0.0f;
        for (int c = 0; c < channels; ++c)
            peak = std::max(peak, std::abs(samples[c][i]));
        needed[i] = peak > target ? target / peak : 1.0f;
    }

    // The gain is the average, over the last `window` frames, of a level that falls at once when
    // a peak comes into view and rises again slowly. All of those frames already saw a peak that
    // is at the present one, so the average is as low as it needs, and gets there in a straight
    // line instead of a jump.
    //
    // `ahead` holds, in a ring, the frames in view that nothing after them undercuts. The first
    // is the lowest.
    QVector<int> ahead(window + 1);
    int head = 0, count = 0;
    const auto slot = [&](int i) { return (head + i) % (window + 1); };
    const auto see = [&](int frame) {
        while (count > 0 && needed.at(ahead.at(slot(count - 1))) >= needed.at(frame))
            --count;
        ahead[slot(count++)] = frame;
    };
    for (int i = 0; i < std::min(window - 1, frames); ++i)
        see(i);

    QVector<double> last(window);
    double level = 1.0, sum = 0.0;
    for (int i = 0; i < frames; ++i) {
        if (i + window - 1 < frames)
            see(i + window - 1);
        while (count > 0 && ahead.at(head) < i) {
            head = slot(1);
            --count;
        }
        const double lowest = count > 0 ? double(needed.at(ahead.at(head))) : 1.0;
        level += (1.0 - level) * release;
        if (level > 0.999999)
            level = 1.0;
        level = std::min(level, lowest);

        if (i == 0) {
            // As if it had been here all along, so that a track may begin with a bang.
            last.fill(level);
            sum = level * window;
        } else {
            double &oldest = last[i % window];
            sum += level - oldest;
            oldest = level;
        }
        const float gain = float(std::min(1.0, sum / window));
        for (int c = 0; c < channels; ++c)
            samples[c][i] *= gain;
    }
}

} // namespace mv
