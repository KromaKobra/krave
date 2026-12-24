#pragma once

#include <QSize>
#include <QStringList>

namespace mv::ffmpeg {

/// The ffmpeg arguments that encode H.264 at `quality` (0 to 51, lower is better), or an
/// empty list if the ffmpeg on this machine cannot do it at this size.
///
/// Not a constant, because which encoder there is depends on who built that ffmpeg.
/// libx264 is the good one and is tried first, but Fedora may not ship it, and has
/// libopenh264 instead.
///
/// Runs ffmpeg and waits for it: about a tenth of a second at 1080p.
QStringList h264Arguments(int quality, const QSize &size);

} // namespace mv::ffmpeg
