#include "PhaseMorph.h"

#include "Fft.h"

#include <QVector>

#include <algorithm>
#include <cmath>
#include <complex>

namespace mv {
namespace {

constexpr double kPi = 3.14159265358979323846;
using Bin = std::complex<float>;

/// Long enough to tell the notes of a bass line apart.
constexpr int kSize = PhaseMorph::kReach;
constexpr int kHop = kSize / 4;
constexpr int kBins = kSize / 2 + 1;

} // namespace

void PhaseMorph::run(const float *const *from, const float *const *to, float *const *out,
                     int frames, int channels)
{
    const Fft fft(kSize);
    QVector<float> window(kSize);
    for (int i = 0; i < kSize; ++i)
        window[i] = float(0.5 - 0.5 * std::cos(2.0 * kPi * i / kSize));
    // Squared and four times over, the window adds up to this. An FFT there and back multiplies
    // by its size.
    const float scale = 1.0f / (1.5f * kSize);

    QVector<float> re(kSize), im(kSize);
    QVector<Bin> a(kBins * channels), b(kBins * channels);
    QVector<Bin> across(kBins);    // from a to b, with both channels having their say
    QVector<float> energy(kBins);
    QVector<double> turn(kBins, 0.0); // how far b is ahead of a, as of the last window
    QVector<int> peaks;

    for (int c = 0; c < channels; ++c)
        std::fill(out[c], out[c] + frames, 0.0f);

    for (int middle = -kSize / 2 + kHop; middle < frames + kSize / 2; middle += kHop) {
        const int start = middle - kSize / 2;
        // Nothing yet in any window that reaches over the beginning, and all of it in any that
        // reaches over the end. That is what makes both ends exact.
        const double way = std::clamp(double(middle - kSize / 2) / (frames - kSize), 0.0, 1.0);
        const float done = float(0.5 - 0.5 * std::cos(kPi * way));

        std::fill(across.begin(), across.end(), Bin());
        std::fill(energy.begin(), energy.end(), 0.0f);
        for (int c = 0; c < channels; ++c) {
            // Two real sounds go through one transform, as its real and imaginary part.
            for (int i = 0; i < kSize; ++i) {
                re[i] = from[c][start + i] * window.at(i);
                im[i] = to[c][start + i] * window.at(i);
            }
            fft.forward(re.data(), im.data());
            for (int k = 0; k < kBins; ++k) {
                const int mirror = (kSize - k) % kSize;
                const Bin here(re.at(k), im.at(k)), there(re.at(mirror), -im.at(mirror));
                const Bin one = 0.5f * (here + there);
                const Bin other = Bin(0.0f, -0.5f) * (here - there);
                a[c * kBins + k] = one;
                b[c * kBins + k] = other;
                across[k] += std::conj(one) * other;
                energy[k] += std::norm(one) + std::norm(other);
            }
        }

        // A note is a peak and the bins around it, and those have to turn together or it falls
        // apart. So the angle is taken at the peaks. Of all the angles that come to the same,
        // it is the one nearest to that of the window before: a note half a turn away must not
        // go one way in this window and the other way in the next.
        peaks.clear();
        for (int k = 0; k < kBins; ++k) {
            const float e = energy.at(k);
            if ((k < 1 || e > energy.at(k - 1)) && (k < 2 || e > energy.at(k - 2))
                && (k + 1 >= kBins || e >= energy.at(k + 1)) && (k + 2 >= kBins || e >= energy.at(k + 2)))
                peaks << k;
        }
        if (peaks.isEmpty())
            peaks << 0;
        int next = 0;
        for (int p = 0; p < peaks.size(); ++p) {
            const int peak = peaks.at(p);
            Bin sum = across.at(peak);
            if (peak > 0)
                sum += across.at(peak - 1);
            if (peak + 1 < kBins)
                sum += across.at(peak + 1);
            const double before = turn.at(peak);
            const double angle = before + std::remainder(double(std::arg(sum)) - before, 2.0 * kPi);

            const int end = p + 1 < peaks.size() ? (peak + peaks.at(p + 1) + 1) / 2 : kBins;
            // Each comes to meet the other, the further the less of it there is.
            const Bin forward = std::polar(1.0f, float(angle * done));
            const Bin back = std::polar(1.0f, float(-angle * (1.0 - done)));
            for (; next < end; ++next) {
                turn[next] = angle;
                for (int c = 0; c < channels; ++c) {
                    Bin &one = a[c * kBins + next];
                    one = (1.0f - done) * one * forward + done * b.at(c * kBins + next) * back;
                }
            }
        }

        for (int c = 0; c < channels; ++c) {
            // Back again: the forward transform with its parts swapped, on the way in and out.
            for (int k = 0; k < kBins; ++k) {
                const Bin bin = a.at(c * kBins + k);
                re[k] = bin.imag();
                im[k] = bin.real();
                if (k > 0 && k < kSize / 2) {
                    re[kSize - k] = -bin.imag();
                    im[kSize - k] = bin.real();
                }
            }
            re[0] = re[kSize / 2] = 0.0f;
            fft.forward(re.data(), im.data());
            const int first = std::max(0, -start);
            const int last = std::min(kSize, frames - start);
            for (int i = first; i < last; ++i)
                out[c][start + i] += im.at(i) * window.at(i) * scale;
        }
    }
}

} // namespace mv
