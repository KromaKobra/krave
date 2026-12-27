#include "Resampler.h"

#include <algorithm>
#include <cmath>

namespace mv {
namespace {

constexpr double kPi = 3.14159265358979323846;

/// Places between two source frames that the filter is worked out for. The ones between those
/// are interpolated, which at this many leaves an error under -100 dB.
constexpr int kPhases = 512;

/// Zero crossings to either side. With kBeta and kCutoff: flat to 20 kHz, and nothing worth
/// hearing folded back from above 24.
constexpr int kCrossings = 32;
constexpr double kBeta = 9.0;
constexpr double kCutoff = 0.93;

/// Frames made at a time, so that what is being worked on stays in the cache.
constexpr int kChunk = 4096;

/// The modified Bessel function a Kaiser window is made of.
double bessel(double x)
{
    double sum = 1.0, term = 1.0;
    for (int k = 1; term > sum * 1e-12; ++k) {
        term *= (x / (2.0 * k)) * (x / (2.0 * k));
        sum += term;
    }
    return sum;
}

/// Eight sums side by side, because a compiler may not reorder one long one into them.
float dot(const float *a, const float *b, int count)
{
    float lanes[8] = {};
    for (int k = 0; k < count; k += 8) {
        for (int lane = 0; lane < 8; ++lane)
            lanes[lane] += a[k + lane] * b[k + lane];
    }
    return ((lanes[0] + lanes[4]) + (lanes[1] + lanes[5]))
         + ((lanes[2] + lanes[6]) + (lanes[3] + lanes[7]));
}

/// `count` frames of the track from `first` on, one array per channel, with silence where
/// there is no track.
void take(const AudioBuffer &from, qint64 first, int count, float *const *out)
{
    const int channels = from.channels();
    const qint64 begin = std::clamp<qint64>(-first, 0, count);
    const qint64 end = std::clamp<qint64>(from.frameCount() - first, begin, count);
    const float *samples = from.samples().constData();
    for (int c = 0; c < channels; ++c) {
        std::fill(out[c], out[c] + begin, 0.0f);
        const float *source = samples + (first + begin) * channels + c;
        for (qint64 i = begin; i < end; ++i, source += channels)
            out[c][i] = *source;
        std::fill(out[c] + end, out[c] + count, 0.0f);
    }
}

} // namespace

Resampler::Resampler(double step)
    : m_step(step)
{
    // Faster means that the top of the spectrum has nowhere to go, so the filter closes, and a
    // filter that closes further has to be that much longer.
    const double wider = std::max(1.0, step);
    const double cutoff = kCutoff / wider;
    m_halfWidth = int(std::ceil(kCrossings * wider / 4.0)) * 4; // dot() takes eights
    const int taps = 2 * m_halfWidth;

    m_filter.resize(qsizetype(kPhases + 1) * taps);
    const double top = bessel(kBeta);
    for (int phase = 0; phase <= kPhases; ++phase) {
        float *filter = m_filter.data() + qsizetype(phase) * taps;
        double sum = 0.0;
        for (int k = 0; k < taps; ++k) {
            const double away = double(phase) / kPhases + m_halfWidth - 1 - k;
            const double x = kPi * cutoff * away;
            const double sinc = std::abs(x) < 1e-9 ? 1.0 : std::sin(x) / x;
            const double edge = away / m_halfWidth;
            const double window = bessel(kBeta * std::sqrt(std::max(0.0, 1.0 - edge * edge))) / top;
            filter[k] = float(cutoff * sinc * window);
            sum += filter[k];
        }
        for (int k = 0; k < taps; ++k)
            filter[k] = float(filter[k] / sum);
    }
}

void Resampler::read(const AudioBuffer &from, double firstFrame, int frames, float *const *out) const
{
    const int channels = from.channels();

    // The same speed, from a whole frame: that is the track itself, and no filter improves it.
    if (m_step == 1.0 && firstFrame == std::floor(firstFrame)) {
        take(from, qint64(firstFrame), frames, out);
        return;
    }

    const int taps = 2 * m_halfWidth;
    const int most = int(std::ceil(kChunk * m_step)) + taps + 2;
    QVector<float> scratch(qsizetype(most) * channels);
    QVector<float *> source(channels);
    for (int c = 0; c < channels; ++c)
        source[c] = scratch.data() + qsizetype(c) * most;
    QVector<float> filter(taps);

    for (int done = 0; done < frames; done += kChunk) {
        const int count = std::min(kChunk, frames - done);
        const qint64 first = qint64(std::floor(firstFrame + done * m_step)) - m_halfWidth + 1;
        take(from, first, most, source.data());

        for (int i = 0; i < count; ++i) {
            const double at = firstFrame + (done + i) * m_step;
            const double whole = std::floor(at);
            const double place = (at - whole) * kPhases;
            const int phase = std::min(int(place), kPhases - 1);
            const float between = float(place - phase);

            const float *here = m_filter.constData() + qsizetype(phase) * taps;
            const float *next = here + taps;
            float *mixed = filter.data();
            for (int k = 0; k < taps; ++k)
                mixed[k] = here[k] + between * (next[k] - here[k]);

            const qint64 offset = qint64(whole) - m_halfWidth + 1 - first;
            for (int c = 0; c < channels; ++c)
                out[c][done + i] = dot(source.at(c) + offset, mixed, taps);
        }
    }
}

} // namespace mv
