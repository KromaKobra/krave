#include "RenderList.h"
#include "Drive.h"
#include "NodeGraph.h"

#include <QSet>

#include <algorithm>
#include <functional>

namespace mv {

RenderList::RenderList(NodeGraph *graph, Scope scope)
    : QAbstractListModel(graph)
    , m_graph(graph)
    , m_scope(scope)
{
}

RenderList::RenderList(MaskNode *mask)
    : QAbstractListModel(mask)
    , m_mask(mask)
    , m_scope(Scope::Matte)
{
}

int RenderList::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_entries.size();
}

QVariant RenderList::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_entries.size())
        return {};

    const Entry &entry = m_entries.at(index.row());
    switch (role) {
    case LayerRole:
        return QVariant::fromValue(static_cast<Node *>(entry.node));
    case TransformsRole: {
        QVariantList result;
        result.reserve(entry.transforms.size());
        for (Node *t : entry.transforms)
            result.append(QVariant::fromValue(t));
        return result;
    }
    case EffectsRole: {
        QVariantList result;
        result.reserve(entry.effects.size());
        for (Node *e : entry.effects)
            result.append(QVariant::fromValue(e));
        return result;
    }
    case EffectDepthsRole:
        return QVariant::fromValue(entry.effectDepths);
    default:
        return {};
    }
}

QHash<int, QByteArray> RenderList::roleNames() const
{
    // Deliberately not "layer": a delegate exposing that role as a required
    // property would collide with QQuickItem's FINAL `layer` property.
    return {
        {LayerRole, "layerObject"},
        {TransformsRole, "layerTransforms"},
        {EffectsRole, "layerEffects"},
        {EffectDepthsRole, "layerEffectDepths"},
    };
}

void RenderList::flatten(Node *n, QVector<Entry> &out, QVector<const Node *> &onPath,
                         QVector<Node *> &stack, QVector<Node *> &effects)
{
    if (!n)
        return;
    if (onPath.contains(n)) {
        qWarning("mv: cycle in the visual chain at node %d", n->nodeId());
        return;
    }
    if (out.size() >= kMaxDrawCalls)
        return;

    onPath.append(n);

    // Pushed BEFORE descending, so everything upstream inherits it. A transform
    // nested inside another therefore reports both, outer one first.
    const bool isTransform = qobject_cast<TransformNode *>(n) != nullptr;
    if (isTransform)
        stack.append(n);

    // Same push-before-descending shape, on its own stack: a blur nested inside
    // another reports both, outer one first, which is the order the shader
    // passes nest in.
    const bool isEffect = qobject_cast<BlurNode *>(n)
        || (qobject_cast<MaskNode *>(n) && n->input(QStringLiteral("mask")));
    if (isEffect)
        effects.append(n);

    const QVector<PortSpec> &ports = n->spec().inputs;
    for (int port = 0; port < ports.size(); ++port) {
        if (ports.at(port).stacked)
            flatten(n->input(port), out, onPath, stack, effects);
    }

    if (isTransform)
        stack.removeLast();
    if (isEffect)
        effects.removeLast();

    if (auto *v = qobject_cast<VisualNode *>(n)) {
        // Off the way down here, which has the transforms and the effects in the order they
        // enclose each other.
        QVector<int> effectDepths;
        int transforms = 0;
        for (const Node *enclosing : std::as_const(onPath)) {
            if (stack.contains(enclosing))
                ++transforms;
            else if (effects.contains(enclosing))
                effectDepths.append(transforms);
        }
        out.append(Entry{v, stack, effects, effectDepths, onPath});
    }

    onPath.removeLast();
}

QVector<VisualNode *> RenderList::nodes() const
{
    QVector<VisualNode *> result;
    result.reserve(m_entries.size());
    for (const Entry &entry : m_entries)
        result.append(entry.node);
    return result;
}

Node *RenderList::nodeAt(int row) const
{
    return row >= 0 && row < m_entries.size() ? m_entries.at(row).node : nullptr;
}

QList<int> RenderList::rowsOf(int nodeId) const
{
    const Node *node = m_graph ? m_graph->nodeById(nodeId) : nullptr;
    if (!node)
        return {};

    // What draws, draws over what comes into it, and that is no part of it.
    const auto isOf = [](const Entry &entry, const Node *owner) {
        return owner->isVisual() ? entry.node == owner : entry.path.contains(owner);
    };

    std::function<bool(const Entry &)> belongs;
    if (qobject_cast<const OutputNode *>(node) || qobject_cast<const AudioNode *>(node)) {
        belongs = [](const Entry &) { return true; };
    } else if (qobject_cast<const AudioSourceNode *>(node)) {
        // Whether `source` is this separator, or hears through it.
        const auto hears = [node](const Node *source) {
            // Counted, because a hand-edited file can have a circle in it.
            for (int steps = 0; source && steps < kMaxDrawCalls; ++steps) {
                if (source == node)
                    return true;
                source = source->inputCount() > 0 ? source->input(0) : nullptr;
            }
            return false;
        };
        QSet<const Node *> linked;
        for (const Drive *drive : m_graph->drives()) {
            if (hears(m_graph->nodeById(drive->sourceId())))
                linked.insert(m_graph->nodeById(drive->targetId()));
        }
        belongs = [hears, linked, isOf](const Entry &entry) {
            return hears(entry.node->input(QStringLiteral("audio")))
                || std::any_of(linked.cbegin(), linked.cend(),
                               [&](const Node *moved) { return isOf(entry, moved); });
        };
    } else {
        belongs = [node, isOf](const Entry &entry) { return isOf(entry, node); };
    }

    QList<int> rows;
    for (int row = 0; row < m_entries.size(); ++row) {
        if (belongs(m_entries.at(row)))
            rows.append(row);
    }
    return rows;
}

bool RenderList::cutsWith(const Node *node) const
{
    return std::any_of(m_entries.cbegin(), m_entries.cend(), [node](const Entry &entry) {
        return std::any_of(entry.effects.cbegin(), entry.effects.cend(), [node](Node *effect) {
            const auto *mask = qobject_cast<const MaskNode *>(effect);
            if (!mask)
                return false;
            const QVector<Entry> &cut = mask->matte()->entries();
            return std::any_of(cut.cbegin(), cut.cend(), [node](const Entry &e) {
                return e.path.contains(node);
            }) || mask->matte()->cutsWith(node); // a mask can be cut out by a mask
        });
    });
}

void RenderList::rebuild()
{
    QVector<Entry> next;
    if (m_mask) {
        QVector<const Node *> onPath;
        QVector<Node *> stack;
        QVector<Node *> effects;
        flatten(m_mask->input(QStringLiteral("mask")), next, onPath, stack, effects);
    } else if (m_graph) {
        QVector<const Node *> onPath;
        QVector<Node *> stack;
        QVector<Node *> effects;
        if (m_scope == Scope::Finished) {
            // Seeded from the Output's input rather than the Output itself: it is
            // not a VisualNode, so it would not be appended anyway, but starting
            // inside the chain makes that independent of the class hierarchy.
            if (OutputNode *output = m_graph->outputNode())
                flatten(output->input(0), next, onPath, stack, effects);
        } else {
            QSet<const Node *> used;
            for (const Node *node : m_graph->nodes()) {
                const QVector<PortSpec> &ports = node->spec().inputs;
                for (int port = 0; port < ports.size(); ++port) {
                    if (ports.at(port).stacked)
                        used.insert(node->input(port));
                }
            }
            for (Node *node : m_graph->nodes()) {
                if (!used.contains(node) && !qobject_cast<OutputNode *>(node))
                    flatten(node, next, onPath, stack, effects);
            }
        }
    }

    const auto samePaths = [](const Entry &a, const Entry &b) { return a.path == b.path; };
    const bool pathsChanged = !std::equal(next.cbegin(), next.cend(), m_entries.cbegin(),
                                          m_entries.cend(), samePaths);

    // Compare before touching the model: adding an unrelated node off to the side
    // changes the topology but not the draw order, and must not churn the canvas.
    // Entry::operator== covers the transform lists too, so re-plugging a
    // transform does rebuild even though the same nodes are drawn.
    if (next == m_entries) {
        if (pathsChanged) {
            m_entries = next;
            bumpRevision();
        }
        return;
    }

    // A chain reorder is not expressible as a row move, and topology changes are
    // user-paced, so a full reset is both correct and cheap enough.
    beginResetModel();
    m_entries = next;
    endResetModel();
    bumpRevision();
}

void RenderList::bumpRevision()
{
    ++m_revision;
    Q_EMIT revisionChanged();
}

} // namespace mv
