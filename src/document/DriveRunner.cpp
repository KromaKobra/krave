#include "DriveRunner.h"

#include "NodeGraph.h"

#include <SpectrumAnalyzer.h>

namespace mv {

void DriveRunner::advance(const NodeGraph &graph, double dt)
{
    // Into a new table rather than over the old one, so that a drive that has been removed
    // takes its amount with it.
    QHash<std::pair<int, QString>, double> amounts;

    for (const Drive *drive : graph.drives()) {
        const auto *source = qobject_cast<AudioSourceNode *>(graph.nodeById(drive->sourceId()));
        Node *target = graph.nodeById(drive->targetId());
        if (!source || !target)
            continue;

        // A source that is not plugged in keeps the last frame it was given and is never
        // given another. Its volume is nothing, not whatever that was.
        const double volume = source->audioRoot() ? source->level() : 0.0;
        const double goal = drive->amountFor(volume);

        const std::pair<int, QString> key(drive->targetId(), drive->setting());
        double amount = m_amounts.value(key, 0.0);
        const double tau = (goal > amount ? drive->riseMs() : drive->fallMs()) / 1000.0;
        amount += (goal - amount) * blendFactor(tau, dt);
        amounts.insert(key, amount);

        const double quiet = target->property(drive->setting().toLatin1().constData()).toDouble();
        target->setLive(drive->setting(), quiet + (drive->loudest() - quiet) * amount);
    }

    m_amounts = std::move(amounts);
}

} // namespace mv
