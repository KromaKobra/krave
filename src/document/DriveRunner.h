#pragma once

#include <QHash>
#include <QString>
#include <utility>

namespace mv {

class NodeGraph;

/// Runs a graph's drives over one stretch of audio, and is where their smoothing lives.
///
/// The preview has one of these and the exporter another, for the same reason they have
/// an analyzer each: whatever the preview is in the middle of must not leak into frame 0
/// of a video.
class DriveRunner
{
public:
    /// Moves every drive on by one frame and publishes the result to its target's
    /// Node::live. Call it once the sources have this frame's analysis; `dt` is the time
    /// since the last frame, in seconds.
    void advance(const NodeGraph &graph, double dt);

    /// Back to rest, for a jump to somewhere else in the audio.
    void reset() { m_amounts.clear(); }

private:
    /// How far from quiet to loud each driven setting is, 0..1, by target and setting.
    ///
    /// The amount is what gets smoothed and not the value, so that dragging either end of
    /// a link takes effect at once instead of easing in.
    QHash<std::pair<int, QString>, double> m_amounts;
};

} // namespace mv
