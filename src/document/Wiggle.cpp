#include "Wiggle.h"

#include <cmath>
#include <cstdint>

namespace mv {
namespace {

/// A random value for one point in time, always the same one. Written out rather than taken
/// from the standard library or Qt, whose hashes may differ between versions and would then
/// move a finished project's picture.
double randomAt(int seed, int axis, std::int64_t point)
{
    std::uint64_t h = std::uint64_t(point) * 0x9e3779b97f4a7c15ull
                    + std::uint64_t(std::uint32_t(seed)) * 0xbf58476d1ce4e5b9ull
                    + std::uint64_t(axis + 1) * 0x94d049bb133111ebull;
    h = (h ^ (h >> 30)) * 0xbf58476d1ce4e5b9ull;
    h = (h ^ (h >> 27)) * 0x94d049bb133111ebull;
    h ^= h >> 31;

    // Between half way out and all the way, on either side. Values near the middle would
    // leave stretches in which nothing seems to move.
    const double away = 0.5 + 0.5 * double(h >> 12) / double(1ull << 52);
    return (h & 1) ? away : -away;
}

/// A cubic B-spline over those values. It has no corners and no moment of standing still,
/// which easing from each point to the next would have at every one of them. It is also an
/// average of the four around it, so it can never pass 1.
double smoothAt(int seed, int axis, double phase)
{
    const double whole = std::floor(phase);
    const double f = phase - whole;
    const auto point = std::int64_t(whole);

    const double f2 = f * f;
    const double f3 = f2 * f;
    return (randomAt(seed, axis, point - 1) * (1.0 - 3.0 * f + 3.0 * f2 - f3)
            + randomAt(seed, axis, point) * (4.0 - 6.0 * f2 + 3.0 * f3)
            + randomAt(seed, axis, point + 1) * (1.0 + 3.0 * f + 3.0 * f2 - 3.0 * f3)
            + randomAt(seed, axis, point + 2) * f3)
        / 6.0;
}

} // namespace

QVector3D wiggleAt(double seconds, double speed, int seed)
{
    const double phase = seconds * speed;
    return QVector3D(float(smoothAt(seed, 0, phase)), float(smoothAt(seed, 1, phase)),
                     float(smoothAt(seed, 2, phase)));
}

} // namespace mv
