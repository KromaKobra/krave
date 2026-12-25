#pragma once

#include <QHash>
#include <QString>
#include <optional>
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
    void advance(const NodeGraph &graph, double dt) { run(graph, dt); }

    /// advance() for a frame in which the music did not move on. Everything stays where it
    /// is, though the sources themselves go on settling: their decay and auto-gain run on
    /// the clock. Edits to a drive still show, since pausing on a hit is how somebody sets
    /// one up, and a drive that is new here goes straight to where its source is now.
    void hold(const NodeGraph &graph) { run(graph, std::nullopt); }

    /// Back to rest, for a jump to somewhere else in the audio.
    void reset() { m_states.clear(); }

private:
    struct State
    {
        int sourceId = 0;
        double volume = 0.0;
        /// How far from quiet to loud that volume is, 0..1.
        double goal = 0.0;
        /// How far the setting has got on its way there.
        ///
        /// This is what gets smoothed and not the value, so that dragging either end of a
        /// link takes effect at once instead of easing in.
        double amount = 0.0;
    };

    void run(const NodeGraph &graph, std::optional<double> dt);

    /// By target and setting.
    QHash<std::pair<int, QString>, State> m_states;
};

} // namespace mv
