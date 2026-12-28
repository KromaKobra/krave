#include "NodeGraph.h"
#include "Snapshot.h"

#include <QHash>
#include <QQmlEngine>
#include <QScopedValueRollback>
#include <algorithm>
#include <utility>

namespace mv {
namespace {

// Graph-space layout grid.
constexpr qreal kMargin = 40.0;
constexpr qreal kColumnStep = 176.0 + 48.0; // Theme.nodeWidth + gap
constexpr qreal kRowStep = 62.0 + 88.0;     // Theme.nodeHeight + gap

/// Longest path to `node` from any node with no connected inputs.
///
/// Longest rather than shortest so a node always sits below everything feeding
/// it: with the shortest path, a spectrum fed by both a background (depth 0) and
/// a separator (depth 1) would land level with the separator.
int depthOf(const Node *node, QHash<const Node *, int> &memo, QSet<const Node *> &onPath)
{
    if (!node)
        return 0;
    const auto cached = memo.constFind(node);
    if (cached != memo.constEnd())
        return *cached;
    if (onPath.contains(node))
        return 0; // only reachable via a corrupt file; see RenderList::flatten

    onPath.insert(node);
    int deepest = -1;
    for (int i = 0; i < node->inputCount(); ++i) {
        if (const Node *source = node->input(i))
            deepest = std::max(deepest, depthOf(source, memo, onPath));
    }
    onPath.remove(node);

    const int d = deepest + 1;
    memo.insert(node, d);
    return d;
}

void setNumbers(Drive *drive, const DriveRecord &record)
{
    drive->setProperty("loudest", record.loudest.value_or(drive->loudest()));
    drive->setProperty("quietAt", record.quietAt);
    drive->setProperty("loudAt", record.loudAt);
    drive->setProperty("riseMs", record.riseMs);
    drive->setProperty("fallMs", record.fallMs);
}

} // namespace

NodeGraph::NodeGraph(QObject *parent)
    : QAbstractListModel(parent)
    , m_renderList(std::make_unique<RenderList>(this))
    , m_looseList(std::make_unique<RenderList>(this, RenderList::Scope::Loose))
{
    connect(this, &NodeGraph::topologyChanged, this, &NodeGraph::rebuildLists);
    connect(this, &NodeGraph::drivesChanged, m_renderList.get(), &RenderList::bumpRevision);
}

NodeGraph::~NodeGraph() = default;

void NodeGraph::rebuildLists()
{
    // The masks first: a canvas that takes in a new list asks them for theirs on the spot.
    for (Node *node : std::as_const(m_nodes)) {
        if (auto *mask = qobject_cast<MaskNode *>(node))
            mask->matte()->rebuild();
    }
    m_renderList->rebuild();
    m_looseList->rebuild();
}

// ------------------------------------------------------------------ the model

int NodeGraph::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_nodes.size();
}

QVariant NodeGraph::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_nodes.size())
        return {};

    Node *node = m_nodes.at(index.row());
    switch (role) {
    case NodeRole:
        return QVariant::fromValue(node);
    case NameRole:
        return node->name();
    case TypeRole:
        return node->typeId();
    case VisibleRole:
        // Only visual nodes have it; everything else reads as shown, which is
        // what an eye toggle on a separator should look like if one ever appears.
        if (auto *v = qobject_cast<VisualNode *>(node))
            return v->layerVisible();
        return true;
    default:
        return {};
    }
}

QHash<int, QByteArray> NodeGraph::roleNames() const
{
    return {
        {NodeRole, "nodeObject"},
        {NameRole, "name"},
        {TypeRole, "typeId"},
        {VisibleRole, "layerVisible"},
    };
}

// ------------------------------------------------------------------- creation

Node *NodeGraph::createNode(const QString &typeId, int nodeId, QObject *parent)
{
    Node *node = nullptr;
    if (typeId == QLatin1String("output"))
        node = new OutputNode(parent);
    else if (typeId == QLatin1String("audio"))
        node = new AudioNode(parent);
    else if (typeId == QLatin1String("separator"))
        node = new SeparatorNode(parent);
    else if (typeId == QLatin1String("spectrum"))
        node = new SpectrumNode(parent);
    else if (typeId == QLatin1String("background"))
        node = new BackgroundNode(parent);
    else if (typeId == QLatin1String("text"))
        node = new TextNode(parent);
    else if (typeId == QLatin1String("lyrics"))
        node = new LyricsNode(parent);
    else if (typeId == QLatin1String("particles"))
        node = new ParticlesNode(parent);
    else if (typeId == QLatin1String("image"))
        node = new ImageNode(parent);
    else if (typeId == QLatin1String("merge"))
        node = new MergeNode(parent);
    else if (typeId == QLatin1String("transform"))
        node = new TransformNode(parent);
    else if (typeId == QLatin1String("blur"))
        node = new BlurNode(parent);
    else if (typeId == QLatin1String("mask"))
        node = new MaskNode(parent);

    if (node && nodeId > 0)
        node->setNodeId(nodeId);
    return node;
}

void NodeGraph::adoptNode(Node *node)
{
    node->setParent(this);
    if (node->nodeId() <= 0)
        node->setNodeId(m_nextNodeId++);
    // Covers both paths: a new node takes the next id, a loaded node keeps the
    // one from the file and pushes the counter past it.
    m_nextNodeId = std::max(m_nextNodeId, node->nodeId() + 1);
    QQmlEngine::setObjectOwnership(node, QQmlEngine::CppOwnership);

    // Re-emit any property edit as a document-level change so the canvas repaints
    // and the title bar can show a dirty marker. NOT topologyChanged: this fires
    // at 60 Hz while a node is being dragged.
    connect(node, &Node::changed, this, [this, node] {
        const int row = m_nodes.indexOf(node);
        if (row >= 0) {
            const QModelIndex idx = index(row);
            Q_EMIT dataChanged(idx, idx, {NameRole, VisibleRole});
        }
        if (!m_restoring)
            Q_EMIT graphChanged();
    });
}

int NodeGraph::addNode(const QString &typeId, qreal x, qreal y)
{
    const NodeTypeSpec *spec = nodeTypeSpec(typeId);
    if (!spec)
        return 0;
    if (spec->essential) {
        qWarning("mv: %s is an essential node type and cannot be added",
                 qUtf8Printable(typeId));
        return 0;
    }

    Node *node = createNode(typeId, 0, this);
    if (!node)
        return 0;

    node->setProperty("graphX", x);
    node->setProperty("graphY", y);

    const int row = m_nodes.size();
    beginInsertRows({}, row, row);
    adoptNode(node);
    m_nodes.append(node);
    endInsertRows();

    Q_EMIT countChanged();
    Q_EMIT topologyChanged();
    Q_EMIT graphChanged();
    return node->nodeId();
}

QList<int> NodeGraph::addCopies(const Snapshot &what, const QHash<int, int> &outside, qreal dx,
                                qreal dy)
{
    QVector<Node *> copies;
    QHash<int, int> idHere = outside;
    for (QJsonObject object : what.nodes) {
        const int idThere = object.value(QStringLiteral("id")).toInt();
        // No id, so that adoptNode gives it one of its own.
        object.insert(QStringLiteral("id"), 0);
        Node *node = deserializeNode(object);
        if (!node)
            continue;
        if (node->spec().essential) {
            delete node;
            continue;
        }
        node->setProperty("graphX", node->property("graphX").toReal() + dx);
        node->setProperty("graphY", node->property("graphY").toReal() + dy);
        adoptNode(node);
        idHere.insert(idThere, node->nodeId());
        copies.append(node);
    }
    if (copies.isEmpty())
        return {};

    QList<int> ids;
    for (const Node *node : std::as_const(copies))
        ids.append(node->nodeId());

    bool hasDrives = false;
    {
        const QScopedValueRollback<bool> quiet(m_restoring, true);

        const int row = int(m_nodes.size());
        beginInsertRows({}, row, row + int(copies.size()) - 1);
        m_nodes += copies;
        endInsertRows();

        // Only into the copies: nothing that was here before changes.
        for (const NodeEdge &edge : what.edges) {
            const int from = idHere.value(edge.fromId);
            const int to = idHere.value(edge.toId);
            if (!ids.contains(to) || !canLink(from, to, edge.port))
                continue;
            Node *target = nodeById(to);
            target->setInput(target->portIndex(edge.port), nodeById(from));
        }
        for (const DriveRecord &record : what.drives) {
            const int from = idHere.value(record.fromId);
            const int to = idHere.value(record.toId);
            if (!ids.contains(to) || !canDrive(from, to, record.setting)
                || driveFor(to, record.setting))
                continue;
            Node *target = nodeById(to);
            setNumbers(makeDrive(from, target, record.setting, target->loudestOf(record.setting)),
                       record);
            hasDrives = true;
        }
    }

    Q_EMIT countChanged();
    Q_EMIT topologyChanged();
    if (hasDrives)
        Q_EMIT drivesChanged();
    Q_EMIT graphChanged();
    return ids;
}

bool NodeGraph::canRemove(int nodeId) const
{
    const Node *node = nodeById(nodeId);
    return node && !node->spec().essential;
}

bool NodeGraph::removeNode(int nodeId)
{
    return removeNodes({nodeId});
}

bool NodeGraph::removeNodes(const QList<int> &nodeIds)
{
    QSet<int> doomed;
    for (const int id : nodeIds) {
        if (canRemove(id))
            doomed.insert(id);
    }
    if (doomed.isEmpty())
        return false;

    // Their drives go while both ends are still here, so that a setting one was driving is
    // handed back.
    const bool droppedDrives = dropDrives([&doomed](const Drive *drive) {
        return doomed.contains(drive->sourceId()) || doomed.contains(drive->targetId());
    });
    if (droppedDrives)
        Q_EMIT drivesChanged();

    for (int row = int(m_nodes.size()) - 1; row >= 0; --row) {
        if (doomed.contains(m_nodes.at(row)->nodeId()))
            takeNode(row);
    }
    setSelectedIds(m_selectedIds);

    Q_EMIT countChanged();
    Q_EMIT topologyChanged();
    Q_EMIT graphChanged();
    return true;
}

void NodeGraph::takeNode(int row)
{
    Node *victim = m_nodes.at(row);

    // Break every edge into the victim first, so nothing downstream is left
    // holding a pointer to a deleted node.
    for (Node *node : std::as_const(m_nodes)) {
        for (int port = 0; port < node->inputCount(); ++port) {
            if (node->input(port) == victim)
                node->setInput(port, nullptr);
        }
    }

    beginRemoveRows({}, row, row);
    m_nodes.removeAt(row);
    endRemoveRows();

    // deleteLater, so a QML binding still evaluating this node survives the turn.
    // Disconnect first or its dying property writes would re-dirty the document.
    disconnect(victim, nullptr, this, nullptr);
    victim->deleteLater();
}

// -------------------------------------------------------------------- linking

bool NodeGraph::reachesUpstream(const Node *from, const Node *target,
                                QSet<const Node *> &seen)
{
    if (!from || seen.contains(from))
        return false;
    seen.insert(from);

    for (int port = 0; port < from->inputCount(); ++port) {
        const Node *source = from->input(port);
        if (!source)
            continue;
        if (source == target || reachesUpstream(source, target, seen))
            return true;
    }
    return false;
}

bool NodeGraph::canLink(int fromId, int toId, const QString &toPort) const
{
    if (fromId == toId)
        return false;

    Node *from = nodeById(fromId);
    Node *to = nodeById(toId);
    if (!from || !to)
        return false;

    const NodeTypeSpec &fromSpec = from->spec();
    if (!fromSpec.hasOutput)
        return false;

    const int port = to->portIndex(toPort);
    if (port < 0)
        return false;

    // `accepts` is what makes "a mask input takes a visual output" need no special
    // case here, in the hit test, or in the highlighting.
    if (!to->spec().inputs.at(port).accepts.contains(fromSpec.outputKind))
        return false;

    // A cycle would hang the flatten and audioRoot() alike, and nothing in a layer
    // stack could be cyclic -- this is a genuinely new failure mode. All input
    // ports are walked, audio included: separator -> separator -> separator loops
    // just as readily as a visual chain does.
    QSet<const Node *> seen;
    return !reachesUpstream(from, to, seen);
}

bool NodeGraph::link(int fromId, int toId, const QString &toPort)
{
    if (!canLink(fromId, toId, toPort))
        return false;

    Node *from = nodeById(fromId);
    Node *to = nodeById(toId);
    const int port = to->portIndex(toPort);

    if (to->input(port) == from)
        return true; // already so; do not churn the render list

    // Replace silently: dropping onto an occupied input overwrites it, which is
    // what every node editor does and what the gesture reads as.
    to->setInput(port, from);

    Q_EMIT topologyChanged();
    Q_EMIT graphChanged();
    return true;
}

void NodeGraph::unlink(int toId, const QString &toPort)
{
    Node *to = nodeById(toId);
    if (!to)
        return;

    const int port = to->portIndex(toPort);
    if (port < 0 || !to->input(port))
        return;

    to->setInput(port, nullptr);
    Q_EMIT topologyChanged();
    Q_EMIT graphChanged();
}

// ------------------------------------------------------------------- drives

bool NodeGraph::isDrivable(int nodeId, const QString &setting) const
{
    const Node *node = nodeById(nodeId);
    return node && node->drivableSettings().contains(setting);
}

bool NodeGraph::canDrive(int sourceId, int targetId, const QString &setting) const
{
    return qobject_cast<AudioSourceNode *>(nodeById(sourceId)) && isDrivable(targetId, setting);
}

bool NodeGraph::hasAudio(int sourceId) const
{
    const auto *source = qobject_cast<AudioSourceNode *>(nodeById(sourceId));
    return source && source->audioRoot();
}

Drive *NodeGraph::driveFor(int targetId, const QString &setting) const
{
    for (Drive *drive : m_drives) {
        if (drive->targetId() == targetId && drive->setting() == setting)
            return drive;
    }
    return nullptr;
}

Drive *NodeGraph::addDrive(int sourceId, int targetId, const QString &setting)
{
    if (!canDrive(sourceId, targetId, setting))
        return nullptr;

    Drive *drive = driveFor(targetId, setting);
    if (drive && drive->sourceId() == sourceId)
        return drive;

    if (drive) {
        drive->setSourceId(sourceId);
    } else {
        // Loudest starts where quiet is, so linking alone moves nothing. How far it goes
        // is the creator's to say, not ours to guess.
        Node *target = nodeById(targetId);
        const qreal value = target->loudestOf(setting);
        drive = makeDrive(sourceId, target, setting, value);
    }

    Q_EMIT drivesChanged();
    Q_EMIT graphChanged();
    return drive;
}

Drive *NodeGraph::makeDrive(int sourceId, Node *target, const QString &setting, qreal loudest)
{
    auto *drive = new Drive(sourceId, target->nodeId(), setting, loudest, this);
    QQmlEngine::setObjectOwnership(drive, QQmlEngine::CppOwnership);
    m_drives.append(drive);
    target->setDriven(setting, loudest);

    connect(drive, &Drive::changed, this, [this, drive] {
        if (Node *node = nodeById(drive->targetId()))
            node->setDriven(drive->setting(), drive->loudest());
        if (!m_restoring)
            Q_EMIT graphChanged();
    });
    return drive;
}

void NodeGraph::removeDrive(int targetId, const QString &setting)
{
    const Drive *victim = driveFor(targetId, setting);
    if (!dropDrives([victim](const Drive *drive) { return drive == victim; }))
        return;
    Q_EMIT drivesChanged();
    Q_EMIT graphChanged();
}

bool NodeGraph::dropDrives(const std::function<bool(const Drive *)> &doomed)
{
    // Out of the list before anything hears of it, as in clearNodes: handing a setting back
    // runs bindings, and those may go on to ask for the drives.
    QVector<Drive *> kept;
    QVector<Drive *> dropped;
    for (Drive *drive : std::as_const(m_drives))
        (doomed(drive) ? dropped : kept).append(drive);
    m_drives = kept;

    for (Drive *drive : std::as_const(dropped)) {
        if (Node *target = nodeById(drive->targetId()))
            target->clearDriven(drive->setting());
        // Like a node: later, because a binding may be in the middle of reading it.
        disconnect(drive, nullptr, this, nullptr);
        drive->deleteLater();
    }
    return !dropped.isEmpty();
}

QVariantList NodeGraph::driveLines() const
{
    // In the order the drives were made, so that adding one does not reshuffle the rest.
    QVector<std::pair<int, int>> pairs;
    QHash<std::pair<int, int>, QStringList> settings;
    for (const Drive *drive : m_drives) {
        const std::pair<int, int> pair(drive->sourceId(), drive->targetId());
        if (!settings.contains(pair))
            pairs.append(pair);
        settings[pair].append(drive->setting());
    }

    QVariantList result;
    for (const auto &pair : std::as_const(pairs)) {
        QVariantMap line;
        line.insert(QStringLiteral("fromId"), pair.first);
        line.insert(QStringLiteral("toId"), pair.second);
        // The objects as well, for the same reason `connections` carries them: the line's
        // geometry follows a drag through graphX and graphY.
        line.insert(QStringLiteral("fromNode"), QVariant::fromValue(nodeById(pair.first)));
        line.insert(QStringLiteral("toNode"), QVariant::fromValue(nodeById(pair.second)));
        line.insert(QStringLiteral("settings"), settings.value(pair));
        result.append(line);
    }
    return result;
}

// ------------------------------------------------------------------ querying

Node *NodeGraph::nodeById(int id) const
{
    if (id <= 0)
        return nullptr;
    for (Node *node : m_nodes) {
        if (node->nodeId() == id)
            return node;
    }
    return nullptr;
}

Node *NodeGraph::nodeAt(int row) const
{
    if (row < 0 || row >= m_nodes.size())
        return nullptr;
    return m_nodes.at(row);
}

void NodeGraph::setSelectedIds(const QList<int> &ids)
{
    QList<int> resolved;
    for (const int id : ids) {
        if (nodeById(id) && !resolved.contains(id))
            resolved.append(id);
    }
    // The order is no part of what is selected, so another order is no change. A box select
    // sets this on every move of the mouse.
    if (QSet<int>(resolved.cbegin(), resolved.cend())
        == QSet<int>(m_selectedIds.cbegin(), m_selectedIds.cend()))
        return;
    m_selectedIds = resolved;
    Q_EMIT selectionChanged();
}

void NodeGraph::toggleSelected(int nodeId)
{
    QList<int> ids = m_selectedIds;
    if (!ids.removeOne(nodeId))
        ids.append(nodeId);
    setSelectedIds(ids);
}

void NodeGraph::selectAll()
{
    QList<int> ids;
    for (const Node *node : m_nodes)
        ids.append(node->nodeId());
    setSelectedIds(ids);
}

OutputNode *NodeGraph::outputNode() const
{
    for (Node *node : m_nodes) {
        if (auto *o = qobject_cast<OutputNode *>(node))
            return o;
    }
    return nullptr;
}

AudioNode *NodeGraph::audioNode() const
{
    for (Node *node : m_nodes) {
        if (auto *a = qobject_cast<AudioNode *>(node))
            return a;
    }
    return nullptr;
}

QVector<AudioSourceNode *> NodeGraph::liveAudioSources() const
{
    QVector<AudioSourceNode *> result;
    for (Node *node : m_nodes) {
        auto *source = qobject_cast<AudioSourceNode *>(node);
        if (source && source->audioRoot())
            result.append(source);
    }
    return result;
}

QVector<SpectrumNode *> NodeGraph::spectrumNodes() const
{
    QVector<SpectrumNode *> result;
    for (Node *node : m_nodes) {
        if (auto *s = qobject_cast<SpectrumNode *>(node))
            result.append(s);
    }
    return result;
}

QVariantList NodeGraph::connections() const
{
    QVariantList result;
    for (Node *to : m_nodes) {
        const QVector<PortSpec> &ports = to->spec().inputs;
        for (int port = 0; port < ports.size(); ++port) {
            Node *from = to->input(port);
            if (!from)
                continue;

            QVariantMap edge;
            edge.insert(QStringLiteral("fromId"), from->nodeId());
            edge.insert(QStringLiteral("toId"), to->nodeId());
            edge.insert(QStringLiteral("port"), ports.at(port).name);
            edge.insert(QStringLiteral("kind"), portKindName(ports.at(port).kind));
            // Index and count so the editor can place the endpoint without a
            // second lookup; the node objects so its geometry bindings track a
            // drag through graphX/graphY.
            edge.insert(QStringLiteral("portIndex"), port);
            edge.insert(QStringLiteral("portCount"), int(ports.size()));
            edge.insert(QStringLiteral("fromNode"), QVariant::fromValue(from));
            edge.insert(QStringLiteral("toNode"), QVariant::fromValue(to));
            result.append(edge);
        }
    }
    return result;
}

QVariantList NodeGraph::portsFor(const QString &typeId) const
{
    QVariantList result;
    const NodeTypeSpec *spec = nodeTypeSpec(typeId);
    if (!spec)
        return result;

    for (int i = 0; i < spec->inputs.size(); ++i) {
        const PortSpec &port = spec->inputs.at(i);
        QStringList accepts;
        for (PortKind kind : port.accepts)
            accepts.append(portKindName(kind));

        QVariantMap entry;
        entry.insert(QStringLiteral("name"), port.name);
        entry.insert(QStringLiteral("kind"), portKindName(port.kind));
        entry.insert(QStringLiteral("accepts"), accepts);
        entry.insert(QStringLiteral("required"), port.required);
        entry.insert(QStringLiteral("stacked"), port.stacked);
        entry.insert(QStringLiteral("label"), port.label);
        entry.insert(QStringLiteral("index"), i);
        entry.insert(QStringLiteral("count"), int(spec->inputs.size()));
        result.append(entry);
    }
    return result;
}

QString NodeGraph::outputKindFor(const QString &typeId) const
{
    const NodeTypeSpec *spec = nodeTypeSpec(typeId);
    if (!spec || !spec->hasOutput)
        return {};
    return portKindName(spec->outputKind);
}

QVariantList NodeGraph::creatableTypes() const
{
    QVariantList result;
    for (const NodeTypeSpec &spec : allNodeTypes()) {
        if (!spec.essential)
            result.append(spec.typeId);
    }
    return result;
}

QVariant NodeGraph::defaultValue(const QString &typeId, const QString &property) const
{
    auto it = m_pristine.find(typeId);
    if (it == m_pristine.end())
        it = m_pristine.emplace(typeId, createNode(typeId)).first;
    // An unknown type leaves a null behind, which costs one map entry and saves
    // looking it up again.
    return it->second ? it->second->property(property.toLatin1().constData()) : QVariant();
}

// -------------------------------------------------------------- whole graph

void NodeGraph::clearNodes()
{
    dropDrives([](const Drive *) { return true; });

    // Out of the graph first, deleted second. A dying QObject has every QML binding that
    // read it run again there and then, and one that goes on to read `connections` would
    // otherwise walk a list of nodes that are half gone. Same reason for the inputs: the
    // binding may still hold a node whose source went a moment before it.
    const QVector<Node *> doomed = std::exchange(m_nodes, {});
    for (Node *node : doomed) {
        disconnect(node, nullptr, this, nullptr);
        for (int port = 0; port < node->inputCount(); ++port)
            node->setInput(port, nullptr);
    }
    qDeleteAll(doomed);
}

void NodeGraph::resetNodes(const QVector<Node *> &nodes, const QVector<NodeEdge> &edges,
                           const QVector<DriveRecord> &drives)
{
    beginResetModel();
    clearNodes();
    m_nextNodeId = 1;

    bool haveOutput = false;
    bool haveAudio = false;
    for (Node *node : nodes) {
        if (qobject_cast<OutputNode *>(node)) {
            if (haveOutput) {
                qWarning("mv: more than one output node in this project; dropping the extra");
                delete node;
                continue;
            }
            haveOutput = true;
        } else if (qobject_cast<AudioNode *>(node)) {
            if (haveAudio) {
                qWarning("mv: more than one audio node in this project; dropping the extra");
                delete node;
                continue;
            }
            haveAudio = true;
        }
        adoptNode(node);
        m_nodes.append(node);
    }

    // Synthesize rather than refuse: a project missing its root should open and
    // be fixable, not be unopenable.
    if (!haveOutput) {
        qWarning("mv: project has no output node; synthesizing one");
        Node *output = createNode(QStringLiteral("output"));
        adoptNode(output);
        m_nodes.append(output);
    }
    if (!haveAudio) {
        qWarning("mv: project has no audio node; synthesizing one");
        Node *audio = createNode(QStringLiteral("audio"));
        adoptNode(audio);
        m_nodes.append(audio);
    }

    endResetModel();

    // Resolve the edge list through canLink, dropping any that fail. Dropping
    // beats refusing the whole file -- a corrupt edge should not lose a project.
    for (const NodeEdge &edge : edges) {
        if (!link(edge.fromId, edge.toId, edge.port)) {
            qWarning("mv: dropping invalid connection %d -> %d.%s", edge.fromId, edge.toId,
                     qUtf8Printable(edge.port));
        }
    }

    // The drives likewise. addDrive would take a second one on the same setting for a
    // change of source, which is right for a click and wrong here: the file says two things
    // and there is no telling which was meant, so the first stands.
    for (const DriveRecord &record : drives) {
        Drive *drive = driveFor(record.toId, record.setting)
                           ? nullptr
                           : addDrive(record.fromId, record.toId, record.setting);
        if (!drive) {
            qWarning("mv: dropping invalid drive %d -> %d.%s", record.fromId, record.toId,
                     qUtf8Printable(record.setting));
            continue;
        }
        setNumbers(drive, record);
    }

    m_selectedIds.clear();
    // Rebuilt BEFORE the signals below, so anything reacting to topologyChanged or
    // selectionChanged already sees the right draw list. topologyChanged rebuilds
    // it again, which the equality check makes a no-op.
    rebuildLists();

    Q_EMIT countChanged();
    Q_EMIT selectionChanged();
    Q_EMIT topologyChanged();
    Q_EMIT drivesChanged();
    Q_EMIT graphChanged();
}

QSet<int> NodeGraph::restore(const Snapshot &to)
{
    const Snapshot from = Snapshot::of(*this);
    if (from == to)
        return {};

    const auto idOf = [](const QJsonObject &node) {
        return node.value(QStringLiteral("id")).toInt();
    };
    QHash<int, QJsonObject> before;
    for (const QJsonObject &node : from.nodes)
        before.insert(idOf(node), node);
    const QSet<int> wanted = to.nodeIds();

    // What changed is read off the two states and not noted down along the way, where a pipe
    // that went because its source did would never be seen going.
    QSet<int> changed;
    for (const QJsonObject &node : to.nodes) {
        if (before.value(idOf(node)) != node)
            changed.insert(idOf(node));
    }
    const auto noteDifferences = [&changed, &wanted](const auto &some, const auto &others) {
        for (const auto &one : some) {
            if (!others.contains(one) && wanted.contains(one.toId))
                changed.insert(one.toId);
        }
    };
    noteDifferences(from.edges, to.edges);
    noteDifferences(to.edges, from.edges);
    noteDifferences(from.drives, to.drives);
    noteDifferences(to.drives, from.drives);

    const auto sameLinks = [&from, &to] {
        return std::equal(from.drives.begin(), from.drives.end(), to.drives.begin(),
                          to.drives.end(), [](const DriveRecord &a, const DriveRecord &b) {
                              return a.fromId == b.fromId && a.toId == b.toId
                                     && a.setting == b.setting;
                          });
    }();
    bool nodesCameOrWent = false;

    {
        const QScopedValueRollback<bool> quiet(m_restoring, true);

        // Drives first and nodes after, in the order removeNodes does it and for its reason.
        dropDrives([&to](const Drive *drive) {
            return std::none_of(to.drives.begin(), to.drives.end(), [drive](const DriveRecord &r) {
                return r.toId == drive->targetId() && r.setting == drive->setting();
            });
        });
        for (int row = int(m_nodes.size()) - 1; row >= 0; --row) {
            if (!wanted.contains(m_nodes.at(row)->nodeId())) {
                takeNode(row);
                nodesCameOrWent = true;
            }
        }

        // Going down `to` in order puts each missing node back in its old row. Nothing moves
        // a node to another row, so those that stayed are in the right order already.
        for (int row = 0; row < to.nodes.size(); ++row) {
            const QJsonObject &saved = to.nodes.at(row);
            if (Node *node = nodeById(idOf(saved))) {
                const QJsonObject now
                    = before.value(idOf(saved)).value(QStringLiteral("props")).toObject();
                const QJsonObject then = saved.value(QStringLiteral("props")).toObject();
                for (auto it = then.constBegin(); it != then.constEnd(); ++it) {
                    if (now.value(it.key()) != it.value())
                        node->setProperty(it.key().toUtf8().constData(), it.value().toVariant());
                }
            } else if (Node *back = deserializeNode(saved)) {
                beginInsertRows({}, row, row);
                adoptNode(back);
                m_nodes.insert(row, back);
                endInsertRows();
                nodesCameOrWent = true;
            }
        }

        // Straight into the slots. link() would check each pipe against a graph that is half
        // way between two states, and refuse one for closing a loop with a pipe that is about
        // to go. The state as a whole was legal when it was taken.
        for (Node *node : std::as_const(m_nodes)) {
            const QVector<PortSpec> &ports = node->spec().inputs;
            for (int port = 0; port < ports.size(); ++port) {
                const auto edge = std::find_if(to.edges.begin(), to.edges.end(),
                                               [&](const NodeEdge &e) {
                                                   return e.toId == node->nodeId()
                                                          && e.port == ports.at(port).name;
                                               });
                node->setInput(port, edge != to.edges.end() ? nodeById(edge->fromId) : nullptr);
            }
        }

        QVector<Drive *> inOrder;
        for (const DriveRecord &record : to.drives) {
            Drive *drive = driveFor(record.toId, record.setting);
            if (!drive) {
                Node *target = nodeById(record.toId);
                drive = makeDrive(record.fromId, target, record.setting,
                                  record.loudest.value_or(target->loudestOf(record.setting)));
            }
            drive->setSourceId(record.fromId);
            setNumbers(drive, record);
            inOrder.append(drive);
        }
        m_drives = inOrder;
    }

    if (nodesCameOrWent) {
        setSelectedIds(m_selectedIds);
        Q_EMIT countChanged();
    }
    if (nodesCameOrWent || from.edges != to.edges)
        Q_EMIT topologyChanged();
    if (!sameLinks)
        Q_EMIT drivesChanged();
    Q_EMIT graphChanged();
    return changed;
}

void NodeGraph::loadDefaults()
{
    QVector<Node *> defaults;
    const auto make = [&defaults](const QString &typeId, int id) {
        Node *node = createNode(typeId, id);
        defaults.append(node);
        return node;
    };

    // Audio -> Separator -> (audio) Spectrum, and
    // Background -> (visual) Spectrum -> (visual) Output.
    make(QStringLiteral("output"), 1);
    make(QStringLiteral("audio"), 2);
    make(QStringLiteral("separator"), 3);
    make(QStringLiteral("background"), 4);
    make(QStringLiteral("spectrum"), 5);

    resetNodes(defaults, {
                             {2, 3, QStringLiteral("audio")},
                             {3, 5, QStringLiteral("audio")},
                             {4, 5, QStringLiteral("visual")},
                             {5, 1, QStringLiteral("visual")},
                         });
    autoLayout();
}

void NodeGraph::autoLayout()
{
    QHash<const Node *, int> depth;
    for (Node *node : m_nodes) {
        QSet<const Node *> onPath;
        depthOf(node, depth, onPath);
    }

    // Rows by depth, columns by node id within a row -- stable, so pressing
    // Arrange twice does not shuffle anything.
    QVector<Node *> ordered = m_nodes;
    std::sort(ordered.begin(), ordered.end(),
              [](const Node *a, const Node *b) { return a->nodeId() < b->nodeId(); });

    QHash<int, int> columnInRow;
    for (Node *node : ordered) {
        const int row = depth.value(node, 0);
        const int column = columnInRow[row]++;
        node->setProperty("graphX", kMargin + column * kColumnStep);
        node->setProperty("graphY", kMargin + row * kRowStep);
    }
}

} // namespace mv
