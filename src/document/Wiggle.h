#pragma once

#include <QVector3D>

namespace mv {

/// Where random motion has got to at one moment: three independent values, each within
/// -1..1, for across, down and round.
///
/// A PURE FUNCTION OF THE TIME IN THE TRACK. Nothing is remembered from the frame before,
/// which is what makes an export wiggle exactly as the preview did, at any frame rate, and
/// what lets somebody drag back along the timeline and find the same frame again.
///
/// `speed` is in new directions a second. The same `seed` always gives the same motion, so
/// two layers that share one move together.
QVector3D wiggleAt(double seconds, double speed, int seed);

} // namespace mv
