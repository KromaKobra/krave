#include "Equalizer.h"

#include <cmath>

namespace mv {
namespace {

constexpr double kPi = 3.14159265358979323846;

enum class Shape { LowShelf, Bell, HighShelf };

struct Band
{
    Shape shape;
    double hz;
    double q;
};

/// By RemixSettings::Band. The bass sits where a kick and a bass line are and leaves the voice
/// alone: a boost that muddies the singing is not what anybody means by it.
constexpr Band kBands[RemixSettings::kBands] = {
    {Shape::LowShelf, 110.0, 0.707},
    {Shape::Bell, 300.0, 0.9},
    {Shape::Bell, 1000.0, 0.9},
    {Shape::Bell, 3500.0, 0.9},
    {Shape::HighShelf, 8000.0, 0.707},
};

} // namespace

Equalizer::Equalizer(const std::array<double, RemixSettings::kBands> &gains, int sampleRate)
{
    // The filters of Robert Bristow-Johnson's "Audio EQ Cookbook".
    for (int i = 0; i < RemixSettings::kBands; ++i) {
        const double gain = gains[size_t(i)];
        const Band &band = kBands[i];
        if (gain == 0.0 || band.hz >= sampleRate / 2.0)
            continue;

        const double a = std::pow(10.0, gain / 40.0);
        const double w = 2.0 * kPi * band.hz / sampleRate;
        const double cosine = std::cos(w);
        const double alpha = std::sin(w) / (2.0 * band.q);
        const double slope = 2.0 * std::sqrt(a) * alpha;

        double b0, b1, b2, a0, a1, a2;
        if (band.shape == Shape::Bell) {
            b0 = 1 + alpha * a;
            b1 = -2 * cosine;
            b2 = 1 - alpha * a;
            a0 = 1 + alpha / a;
            a1 = -2 * cosine;
            a2 = 1 - alpha / a;
        } else {
            // A high shelf is a low one with the frequency axis turned round.
            const double side = band.shape == Shape::LowShelf ? 1.0 : -1.0;
            const double c = side * cosine;
            b0 = a * ((a + 1) - (a - 1) * c + slope);
            b1 = side * 2 * a * ((a - 1) - (a + 1) * c);
            b2 = a * ((a + 1) - (a - 1) * c - slope);
            a0 = (a + 1) + (a - 1) * c + slope;
            a1 = side * -2 * ((a - 1) + (a + 1) * c);
            a2 = (a + 1) + (a - 1) * c - slope;
        }
        m_filters.append({b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0});
    }
}

void Equalizer::process(float *const *samples, int frames, int channels) const
{
    for (const Filter &filter : m_filters) {
        // Copies, so that the compiler can keep them in registers across the writes.
        const Filter f = filter;
        for (int c = 0; c < channels; ++c) {
            float *const channel = samples[c];
            double z1 = 0.0, z2 = 0.0;
            for (int i = 0; i < frames; ++i) {
                const double in = channel[i];
                const double out = f.b0 * in + z1;
                z1 = f.b1 * in - f.a1 * out + z2;
                z2 = f.b2 * in - f.a2 * out;
                channel[i] = float(out);
            }
        }
    }
}

} // namespace mv
