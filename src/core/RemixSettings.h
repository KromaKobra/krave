#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace mv {

/// What is done to the track, as plain numbers. The Audio node holds them as properties;
/// this is the form the sound is made from.
struct RemixSettings
{
    enum Band { Bass, LowMids, Mids, HighMids, Treble };
    static constexpr int kBands = 5;

    static constexpr double kSlowest = 0.25;
    static constexpr double kFastest = 4.0;
    static constexpr double kMostSemitones = 24.0;
    static constexpr double kMostDecibels = 24.0;

    double speed = 1.0;
    /// Without this, a faster track is a higher one, the way it is with a record.
    bool keepPitch = false;
    /// In semitones, on top of whatever the speed does.
    double pitch = 0.0;
    /// In decibels, by Band.
    std::array<double, kBands> gains{};

    /// The same held to the limits. A project file can say anything, and a speed of zero is a
    /// track that never ends.
    RemixSettings limited() const
    {
        const auto held = [](double value, double least, double most, double otherwise) {
            return std::isfinite(value) ? std::clamp(value, least, most) : otherwise;
        };
        RemixSettings s = *this;
        s.speed = held(speed, kSlowest, kFastest, 1.0);
        s.pitch = held(pitch, -kMostSemitones, kMostSemitones, 0.0);
        for (double &gain : s.gains)
            gain = held(gain, -kMostDecibels, kMostDecibels, 0.0);
        return s;
    }

    /// How much higher the music sounds than the original, in semitones.
    double semitones() const { return (keepPitch ? 0.0 : 12.0 * std::log2(speed)) + pitch; }
    /// The same as a factor on every frequency.
    double pitchFactor() const { return std::exp2(semitones() / 12.0); }

    /// Whether pitch and length go separate ways. When they go together, playing the samples
    /// faster does both, and that is both quicker and cleaner.
    bool stretches() const { return std::abs(pitchFactor() / speed - 1.0) > 1e-9; }

    bool isFlat() const
    {
        return std::all_of(gains.begin(), gains.end(), [](double gain) { return gain == 0.0; });
    }
    bool isNeutral() const { return speed == 1.0 && semitones() == 0.0 && isFlat(); }

    /// Whether the two differ in the equalizer at most.
    bool sameSpeedAndPitch(const RemixSettings &other) const
    {
        return speed == other.speed && pitchFactor() == other.pitchFactor();
    }

    bool operator==(const RemixSettings &other) const
    {
        return speed == other.speed && keepPitch == other.keepPitch && pitch == other.pitch
            && gains == other.gains;
    }
    bool operator!=(const RemixSettings &other) const { return !(*this == other); }
};

} // namespace mv
