#include "TextEffects.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace mv {
namespace {

constexpr int kSlices = 9;
/// New tears a second. Fewer looks like a line that moves, more like one that is blurred.
constexpr double kTearsPerSecond = 20.0;
/// Long enough for the whole of a hit, and short enough that the next one has a chance of its own.
constexpr double kMomentsPerSecond = 2.0;
/// Of the slices, how many jump.
constexpr double kTorn = 0.36;

/// 0 up to 1, always the same for the same two numbers. Written out for the reason Wiggle.cpp
/// gives: a finished video's picture is made of these.
double randomAt(std::int64_t point, int which)
{
    std::uint64_t h = std::uint64_t(point) * 0x9e3779b97f4a7c15ull
                    + std::uint64_t(which + 1) * 0x94d049bb133111ebull;
    h = (h ^ (h >> 30)) * 0xbf58476d1ce4e5b9ull;
    h = (h ^ (h >> 27)) * 0x94d049bb133111ebull;
    h ^= h >> 31;
    return double(h >> 12) / double(1ull << 52);
}

/// Half way to all the way, to either side. A slice that moves by a hair looks like a mistake.
double jumpAt(std::int64_t point, int slice)
{
    const double r = randomAt(point, kSlices + slice);
    return r < 0.5 ? -1.0 + r : r;
}

} // namespace

Tear tearAt(double seconds)
{
    Tear tear;
    tear.chance = randomAt(std::int64_t(std::floor(seconds * kMomentsPerSecond)), -1);

    const auto point = std::int64_t(std::floor(seconds * kTearsPerSecond));
    tear.slices.fill(0.0, kSlices);
    bool torn = false;
    for (int i = 0; i < kSlices; ++i) {
        if (randomAt(point, i) >= kTorn)
            continue;
        tear.slices[i] = jumpAt(point, i);
        torn = true;
    }
    // A line that is whole for a twentieth of a second looks like the end of the glitch.
    if (!torn)
        tear.slices[kSlices / 2] = jumpAt(point, kSlices / 2);
    return tear;
}

double sweepAt(double seconds, double every, double takes)
{
    every = std::max(every, 0.1);
    takes = std::min(takes, every);
    if (takes <= 0.0)
        return -1.0;
    const double since = seconds - every * std::floor(seconds / every);
    return since < takes ? std::max(0.0, since / takes) : -1.0;
}

} // namespace mv
