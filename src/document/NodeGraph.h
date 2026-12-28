#pragma once

#include "Drive.h"
#include "Node.h"
#include "RenderList.h"

#include <QAbstractListModel>
#include <QHash>
#include <QQmlEngine>
#include <QSet>
#include <QVariantList>
#include <QVector>
#include <functional>
#include <map>
#include <memory>
#include <optional>

namespace mv {

/// One connection, as it appears on disk and when loading: ids and a port NAME.
struct NodeEdge
{
    int fromId = 0;
    int toId = 0;
    QString port;

    bool operator==(const NodeEdge &o) const
    {
        return fromId == o.fromId && toId == o.toId && port == o.port;
    }
};

/// One drive, as it appears on disk and when loading.
struct DriveRecord
{
    int fromId = 0;
    int toId = 0;
    QString setting;
    /// Absent means wherever the setting itself is, as on a new drive. Not 0, which for a
    /// scale is a picture that vanishes on every beat.
    std::optional<qreal> loudest;
    qreal quietAt = 0.0;
    qreal loudAt = 1.0;
    qreal riseMs = 0.0;
    qreal fallMs = 0.0;

    bool operator==(const DriveRecord &o) const
    {
        return fromId == o.fromId && toId == o.toId && setting == o.setting
               && loudest == o.loudest && quietAt == o.quietAt && loudAt == o.loudAt
               && riseMs == o.riseMs && fallMs == o.fallMs;
    }
};

struct Snapshot;

/// The node graph: the document.
///
/// Still a QAbstractListModel, because the editor's Repeater wants stable
/// delegates across add and remove. The list is the set of nodes; it carries no
/// ordering meaning at all -- layering is a consequence of topology now, and
/// RenderList is what derives it.
class NodeGraph : public QAbstractListModel
{
    Q_OBJECT

    Q_PROPERTY(int count READ count NOTIFY countChanged)
    /// The nodes that are selected, in the order they were picked.
    Q_PROPERTY(QList<int> selectedIds READ selectedIds WRITE setSelectedIds NOTIFY selectionChanged)
    /// The node that is selected when exactly one is, and 0 or null with none OR SEVERAL.
    /// Everything that shows or edits "the" selected node reads these, and with several there
    /// is no such node: picking one of them would edit it without saying which. Writing the id
    /// selects that node and nothing else.
    Q_PROPERTY(int selectedNodeId READ selectedNodeId WRITE setSelectedNodeId NOTIFY selectionChanged)
    Q_PROPERTY(mv::Node *selectedNode READ selectedNode NOTIFY selectionChanged)
    /// The one Audio node, which is where the settings of the remix are.
    Q_PROPERTY(mv::Node *audioNode READ audioNode NOTIFY topologyChanged)
    Q_PROPERTY(mv::RenderList *renderList READ renderList CONSTANT)
    /// What is not connected to the Output, flattened the same way. Not part of any picture
    /// but the ones on the cards.
    Q_PROPERTY(mv::RenderList *looseList READ looseList CONSTANT)
    /// Every edge, for the editor's edge Repeater. Re-emits on topologyChanged
    /// only, so edges rebuild on a rewire and never on a drag.
    Q_PROPERTY(QVariantList connections READ connections NOTIFY topologyChanged)
    /// The dashed lines: one per pair of nodes joined by any number of drives, as
    /// [{ fromId, toId, fromNode, toNode, settings }]. Not on a drive's own numbers
    /// changing, or the lines would be rebuilt sixty times a second under a drag.
    Q_PROPERTY(QVariantList driveLines READ driveLines NOTIFY drivesChanged)

public:
    enum Roles
    {
        NodeRole = Qt::UserRole + 1,
        NameRole,
        TypeRole,
        VisibleRole,
    };

    explicit NodeGraph(QObject *parent = nullptr);
    ~NodeGraph() override;

    int rowCount(const QModelIndex &parent = {}) const override;
    int count() const { return int(m_nodes.size()); }
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    // ---------------------------------------------------------------- editing

    /// Create a node of `typeId` at graph position (x, y) and return its nodeId,
    /// or 0. Refuses essential types: the graph has exactly one Output and one
    /// Audio, and they are synthesized rather than added.
    Q_INVOKABLE int addNode(const QString &typeId, qreal x, qreal y);
    Q_INVOKABLE bool removeNode(int nodeId);
    /// Remove these, but for any that canRemove refuses, as one change. False if none went.
    Q_INVOKABLE bool removeNodes(const QList<int> &nodeIds);
    Q_INVOKABLE bool canRemove(int nodeId) const;
    /// Add what is in `what` as new nodes, moved by (dx, dy), as one change, and return their
    /// ids. The pipes and links between them come along.
    ///
    /// `outside` is for the ones that start at a node not in `what`: the id it has there, and
    /// the id of the node here to start from instead. One that is not listed is left out, and
    /// so is anything this graph would not allow.
    QList<int> addCopies(const Snapshot &what, const QHash<int, int> &outside, qreal dx, qreal dy);

    /// Would this edge be legal? Checks kind compatibility, that the port exists,
    /// and that it would not close a cycle.
    Q_INVOKABLE bool canLink(int fromId, int toId, const QString &toPort) const;
    /// Connect, replacing whatever was on `toPort` already. False if illegal.
    ///
    /// NOT called `connect`: a member of that name shadows QObject::connect inside
    /// every other member function of this class, which is a remarkably annoying
    /// way to lose an afternoon.
    Q_INVOKABLE bool link(int fromId, int toId, const QString &toPort);
    Q_INVOKABLE void unlink(int toId, const QString &toPort);

    // ----------------------------------------------------------------- drives
    //
    // A drive makes one setting follow the volume of one audio source. It is not an
    // edge: it takes up no port, and it says nothing about what is drawn over what.
    //
    // It always runs from an audio node to one that is not, so no chain of them can
    // come back round and there is no cycle check to get wrong.

    /// Is this a setting a drive could move at all? See Node::drivableSettings.
    Q_INVOKABLE bool isDrivable(int nodeId, const QString &setting) const;
    Q_INVOKABLE bool canDrive(int sourceId, int targetId, const QString &setting) const;
    /// Is there a track at the far end of this source's wires? Without one it is silent.
    Q_INVOKABLE bool hasAudio(int sourceId) const;
    /// Make `setting` follow `sourceId`, or null if it cannot. A setting has one drive at
    /// most, so on one that is driven already this changes the source and keeps the
    /// numbers.
    Q_INVOKABLE mv::Drive *addDrive(int sourceId, int targetId, const QString &setting);
    Q_INVOKABLE void removeDrive(int targetId, const QString &setting);
    Q_INVOKABLE mv::Drive *driveFor(int targetId, const QString &setting) const;

    const QVector<Drive *> &drives() const { return m_drives; }
    QVariantList driveLines() const;

    Q_INVOKABLE mv::Node *nodeById(int id) const;
    /// The node at model row `row`, or nullptr. For QML code that has to sweep
    /// every node -- GraphLayout's port hit test -- without reaching into data()
    /// with a hard-coded role number.
    Q_INVOKABLE mv::Node *nodeAt(int row) const;

    /// This type's input ports, as [{ name, kind, accepts, stacked, label, index,
    /// count }] for the editor.
    Q_INVOKABLE QVariantList portsFor(const QString &typeId) const;
    /// "visual" | "audio" | "mask", or "" when the type has no output.
    Q_INVOKABLE QString outputKindFor(const QString &typeId) const;
    /// The typeIds the add menu may offer: everything that is not essential.
    Q_INVOKABLE QVariantList creatableTypes() const;
    /// What `property` is on a node of this type that nobody has touched, or an
    /// invalid variant when there is no such property.
    ///
    /// Read from a real, freshly constructed node, so the member initializers in
    /// Node.h stay the only place a default is written down. The inspector marks a
    /// setting as modified, and resets it, against this.
    Q_INVOKABLE QVariant defaultValue(const QString &typeId, const QString &property) const;

    /// Lay the graph out in rows by depth, flowing top to bottom.
    Q_INVOKABLE void autoLayout();

    QVariantList connections() const;

    // --------------------------------------------------------------- querying

    RenderList *renderList() const { return m_renderList.get(); }
    RenderList *looseList() const { return m_looseList.get(); }

    QList<int> selectedIds() const { return m_selectedIds; }
    /// Ids of nodes that are not here are left out.
    void setSelectedIds(const QList<int> &ids);
    Q_INVOKABLE void toggleSelected(int nodeId);
    Q_INVOKABLE void selectAll();

    int selectedNodeId() const { return m_selectedIds.size() == 1 ? m_selectedIds.first() : 0; }
    void setSelectedNodeId(int id) { setSelectedIds({id}); }
    Node *selectedNode() const { return nodeById(selectedNodeId()); }

    const QVector<Node *> &nodes() const { return m_nodes; }

    OutputNode *outputNode() const;
    AudioNode *audioNode() const;

    /// Audio sources worth analysing this frame: every AudioSourceNode whose
    /// audioRoot() resolves. A separator plugged into nothing has no samples.
    QVector<AudioSourceNode *> liveAudioSources() const;
    QVector<SpectrumNode *> spectrumNodes() const;

    // ------------------------------------------------------------ whole graph

    /// Build a node of the given type without inserting it. Used by project load,
    /// which passes the id read from the file.
    static Node *createNode(const QString &typeId, int nodeId = 0, QObject *parent = nullptr);

    /// Replace the whole graph, taking ownership of `nodes` and resolving `edges` and
    /// then `drives`.
    ///
    /// Defensive on purpose: a missing Output or Audio is synthesized and a
    /// duplicate Output is dropped, because a project file that is slightly wrong
    /// should open and be fixable rather than refuse.
    void resetNodes(const QVector<Node *> &nodes, const QVector<NodeEdge> &edges,
                    const QVector<DriveRecord> &drives = {});

    /// Go to the state in `to`, changing only what differs, and return the nodes that are
    /// there afterwards and were changed: in their settings, position, inputs or links.
    ///
    /// Not resetNodes(), which is for another document. Here a node in both states stays
    /// the same object, so its card, its image and the selection all survive; and an id
    /// that has been handed out stays handed out, because the state being left is one that
    /// redo can go back to.
    QSet<int> restore(const Snapshot &to);

    /// Set up a reasonable starting project so a new user sees something.
    void loadDefaults();

Q_SIGNALS:
    void countChanged();
    void selectionChanged();

    /// Nodes or edges added or removed. The RenderLists are rebuilt on THIS one.
    ///
    /// Kept separate from graphChanged because dragging a node writes graphX at
    /// 60 Hz, and a render list that re-flattened on that would reset the canvas
    /// model every frame of every drag. This one line of signal design decides
    /// whether the editor feels good or broken.
    void topologyChanged();

    /// A drive was added, removed or given another source. Not topologyChanged: what is
    /// drawn, and in what order, is the same with it as without.
    void drivesChanged();

    /// Anything at all, including a property edit. The document is dirty; Project
    /// listens to this. Moving a node IS an edit, so a drag belongs here.
    void graphChanged();

private:
    void adoptNode(Node *node);
    void clearNodes();
    /// What is drawn, what would be, and what every mask is made of. On topologyChanged and
    /// nothing else: see that signal.
    void rebuildLists();
    /// Takes the node at `row` out of the graph and out of everything that points to it. Its
    /// drives must have gone before it. No signals but the model's own, and the selection
    /// still has it: setSelectedIds(m_selectedIds) once they are all out settles that.
    void takeNode(int row);
    /// A new drive on a setting that has none, without a signal.
    Drive *makeDrive(int sourceId, Node *target, const QString &setting, qreal loudest);
    /// Removes the drives `doomed` picks out, without a signal, and says whether there
    /// were any. Their settings go back to following themselves.
    bool dropDrives(const std::function<bool(const Drive *)> &doomed);
    /// True if `target` can be reached by walking inputs upstream from `from`.
    static bool reachesUpstream(const Node *from, const Node *target,
                                QSet<const Node *> &seen);

    QVector<Node *> m_nodes;
    QVector<Drive *> m_drives;
    std::unique_ptr<RenderList> m_renderList;
    std::unique_ptr<RenderList> m_looseList;
    QList<int> m_selectedIds;
    /// restore() and addCopies() write many properties and are one edit, so they say so once,
    /// at the end.
    bool m_restoring = false;

    /// Never reset and never reused within a session. Reuse would let a deleted
    /// node's SpectrumAnalyzer in SpectrumWorker::m_analyzers be inherited by a
    /// new node, cross-wiring two smoothing envelopes into what looks like random
    /// flicker. A document load restarts it from the loaded maximum.
    int m_nextNodeId = 1;
    /// One untouched node per type, built the first time defaultValue() is asked
    /// about it. Never in m_nodes, never drawn, never saved.
    mutable std::map<QString, std::unique_ptr<Node>> m_pristine;
};

} // namespace mv
