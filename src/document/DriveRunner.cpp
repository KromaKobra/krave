#include "DriveRunner.h"

#include "NodeGraph.h"

#include <SpectrumAnalyzer.h>

namespace mv {

void DriveRunner::run(const NodeGraph &graph, std::optional<double> dt)
{
    // Into a new table rather than over the old one, so that a drive that has been removed
    // takes its state with it.
    QHash<std::pair<int, QString>, State> states;

    for (const Drive *drive : graph.drives()) {
        const auto *source = qobject_cast<AudioSourceNode *>(graph.nodeById(drive->sourceId()));
        Node *target = graph.nodeById(drive->targetId());
        if (!source || !target)
            continue;

        const std::pair<int, QString> key(drive->targetId(), drive->setting());
        State state = m_states.value(key);
        const bool held = !dt && state.sourceId == drive->sourceId();
        state.sourceId = drive->sourceId();
        if (!held)
            state.volume = source->level();

        // A source that is not plugged in keeps the last frame it was given and is never
        // given another. Its volume is nothing, not whatever that was.
        const double goal = drive->amountFor(source->audioRoot() ? state.volume : 0.0);
        if (dt) {
            const double tau = (goal > state.amount ? drive->riseMs() : drive->fallMs()) / 1000.0;
            state.amount += (goal - state.amount) * blendFactor(tau, *dt);
        } else if (held) {
            // The volume is the same one, so only an edit to the range moves the goal, and
            // the setting goes along by as much: at the goal it stays there, and on its way
            // it does not jump.
            state.amount = qBound(0.0, state.amount + goal - state.goal, 1.0);
        } else {
            state.amount = goal;
        }
        state.goal = goal;
        states.insert(key, state);

        const double quiet = target->property(drive->setting().toLatin1().constData()).toDouble();
        target->setLive(drive->setting(), quiet + (drive->loudest() - quiet) * state.amount);
    }

    m_states = std::move(states);
}

} // namespace mv
