#pragma once

#include "Snapshot.h"

#include <QObject>
#include <QSet>
#include <QTimer>
#include <QVector>

namespace mv {

class NodeGraph;
class Project;

/// Undo and redo.
///
/// It keeps whole states of the graph and not a list of actions with their opposites. Then
/// there is nothing for a new feature to register and nothing for it to forget: whatever is
/// saved in a project can be undone.
///
/// Nobody tells it that something was edited; it hears that from the graph. What it cannot
/// hear is where one thing somebody did ends and the next begins. With nothing said, that is
/// the turn of the event loop, which is right for a click, a menu and a delete. A drag takes
/// many turns, so whatever is being dragged says begin() and end().
class History : public QObject
{
    Q_OBJECT

    Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY changed)

public:
    static constexpr int kMaxSteps = 200;

    History(NodeGraph &graph, Project &project, QObject *parent = nullptr);

    bool canUndo() const { return m_dirty || !m_undo.isEmpty(); }
    bool canRedo() const { return !m_dirty && !m_redo.isEmpty(); }

    /// Everything from here to end() is one step. `gesture` is whoever is making it, and if
    /// that is destroyed first, that ends it: a slider goes with the inspector when its node
    /// is deleted, and never gets to say so.
    ///
    /// Several can be open, as when a card is dragged with a name still half typed. Either
    /// one starting or ending is the end of a step for both.
    Q_INVOKABLE void begin(QObject *gesture);
    Q_INVOKABLE void end(QObject *gesture);

    /// Inside a gesture this takes back what the gesture has done so far, and leaves it open.
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();

Q_SIGNALS:
    void changed();

private:
    void noteEdit();
    /// Whatever has been edited since the last step becomes one.
    void settle();
    void go(const Snapshot &to);
    /// Another document, or the same one from its file: nothing before this can be undone.
    void startOver();

    NodeGraph &m_graph;
    Project &m_project;

    QVector<Snapshot> m_undo; ///< oldest first
    QVector<Snapshot> m_redo; ///< the next one last
    /// The graph as of the last step, which an edit is compared with.
    Snapshot m_current;
    /// The graph as it is in the file.
    Snapshot m_saved;

    QSet<QObject *> m_gestures;
    QTimer m_endOfTurn;
    bool m_dirty = false;
    bool m_going = false;
};

} // namespace mv
