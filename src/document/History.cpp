#include "History.h"
#include "Project.h"

#include <QScopedValueRollback>

#include <utility>

namespace mv {

History::History(NodeGraph &graph, Project &project, QObject *parent)
    : QObject(parent)
    , m_graph(graph)
    , m_project(project)
{
    m_endOfTurn.setSingleShot(true);
    m_endOfTurn.setInterval(0);
    connect(&m_endOfTurn, &QTimer::timeout, this, &History::settle);

    connect(&m_graph, &NodeGraph::graphChanged, this, &History::noteEdit);
    connect(&m_project, &Project::loaded, this, &History::startOver);
    connect(&m_project, &Project::saved, this, [this] {
        settle();
        m_saved = m_current;
    });
    startOver();
}

void History::noteEdit()
{
    if (m_going)
        return;
    if (m_gestures.isEmpty())
        m_endOfTurn.start();
    if (!std::exchange(m_dirty, true))
        Q_EMIT changed();
}

void History::begin(QObject *gesture)
{
    if (!gesture)
        return;
    settle();
    m_gestures.insert(gesture);
    connect(gesture, &QObject::destroyed, this, &History::end, Qt::UniqueConnection);
}

void History::end(QObject *gesture)
{
    if (!m_gestures.remove(gesture))
        return;
    disconnect(gesture, &QObject::destroyed, this, &History::end);
    // At the end of the turn and not now, because a control may say it has finished before it
    // has written its last value.
    m_endOfTurn.start();
}

void History::settle()
{
    m_endOfTurn.stop();
    if (!m_dirty)
        return;
    m_dirty = false;

    // An edit is not always a change. A pipe that was picked up and put back is two of the
    // first and none of the second, and an undo that does nothing looks broken.
    const Snapshot now = Snapshot::of(m_graph, m_current);
    if (now != m_current) {
        m_undo.append(std::exchange(m_current, now));
        if (m_undo.size() > kMaxSteps)
            m_undo.removeFirst();
        m_redo.clear();
    }
    Q_EMIT changed();
}

void History::undo()
{
    settle();
    if (m_undo.isEmpty())
        return;
    m_redo.append(m_current);
    go(m_undo.takeLast());
}

void History::redo()
{
    settle();
    if (m_redo.isEmpty())
        return;
    m_undo.append(m_current);
    go(m_redo.takeLast());
}

void History::go(const Snapshot &to)
{
    QSet<int> changedIds;
    {
        const QScopedValueRollback<bool> going(m_going, true);
        changedIds = m_graph.restore(to);
    }

    // Read back rather than taken from `to`. They are the same, unless something in the
    // editor answered the restore with an edit of its own, and then this is what is there.
    const Snapshot left = std::exchange(m_current, Snapshot::of(m_graph, to));

    // What came back out of nowhere is what to look at, and with nodes gone it is that they
    // are gone. What they were joined to changed along with them either way, and is not it.
    const QSet<int> before = left.nodeIds();
    const QSet<int> now = m_current.nodeIds();
    const QSet<int> cameBack = now - before;
    if (!cameBack.isEmpty())
        m_graph.setSelectedIds(cameBack.values());
    else if (now == before && !changedIds.isEmpty())
        m_graph.setSelectedIds(changedIds.values());

    m_project.setModified(m_current != m_saved);
    Q_EMIT changed();
}

void History::startOver()
{
    m_endOfTurn.stop();
    m_dirty = false;
    m_undo.clear();
    m_redo.clear();
    m_current = Snapshot::of(m_graph);
    m_saved = m_current;
    Q_EMIT changed();
}

} // namespace mv
