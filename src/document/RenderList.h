#pragma once

#include "Node.h"

#include <QAbstractListModel>
#include <QQmlEngine>
#include <QVector>

namespace mv {

class NodeGraph;

/// The flattened draw order: the visual subgraph reaching the Output, bottom
/// first.
///
/// Walking the Output's visual input backwards depth-first produces exactly the
/// ordered array VisualizerCanvas's Repeater consumes, and its `z: index` then
/// means "downstream nodes draw on top" -- which is the semantics the graph
/// wants. A Merge does not break that: its two subtrees simply land one after the
/// other, background arm first, because port order is compositing order.
///
/// A Transform does not break it either, and that is the less obvious half. A
/// transform encloses a whole subgraph, but because it is affine and pivoted in
/// canvas coordinates, transforming each member of a group individually is the
/// same picture as transforming the group -- so the list stays FLAT and each
/// entry just records which transforms enclose it. See TransformNode's header for
/// why this holds for transform and would not for a group opacity or blend.
///
/// A Blur rides the SAME mechanism -- a second stack, copied into each entry --
/// but WITHOUT that equivalence. Convolution does not distribute over a group, so
/// blurring each member separately is an approximation of blurring the composite,
/// not a restatement of it: two overlapping layers give `blur(A) over blur(B)`.
/// The flat list is kept anyway because the alternative is a real render target
/// per group, and the difference only shows where upstream layers overlap. That
/// asymmetry is deliberate and is documented on BlurNode; it is the one place
/// where reading "enclosing stack" as "identical to enclosing the group" is
/// wrong.
///
/// A QAbstractListModel rather than a QVariantList property: a list property
/// would make the Repeater destroy and recreate every delegate on any topology
/// change, and would force the delegate off the `layerObject` role onto
/// `modelData`. The role name is kept as "layerObject" so VisualizerCanvas.qml
/// needs no structural change at all -- and because those delegates genuinely do
/// render a layer of the composite.
class RenderList : public QAbstractListModel
{
    Q_OBJECT

    /// Up by one whenever rowsOf() may answer differently, for QML to depend on: a method
    /// call alone is not something a binding can follow.
    Q_PROPERTY(int revision READ revision NOTIFY revisionChanged)

public:
    /// What a list is flattened from.
    enum class Scope
    {
        /// The Output: the finished picture. What the canvas and the exporter draw.
        Finished,
        /// Every visual node whose output goes nowhere: what would be drawn if it did. The
        /// editor makes the pictures on the cards of unconnected nodes from it.
        Loose,
    };

    /// One draw call: a visual node, the transform nodes enclosing it and the
    /// effect nodes enclosing it, both OUTERMOST FIRST -- which is the order the
    /// matrices compose in and the order the effect passes nest in.
    struct Entry
    {
        VisualNode *node = nullptr;
        QVector<Node *> transforms;
        /// Blur nodes enclosing this layer. Outermost first, so the QML chain
        /// can recurse straight down the list.
        QVector<Node *> effects;
        /// Every node on the way here, from the one after the Output to `node` itself. How
        /// the editor knows that a Merge, which draws nothing, stands for this.
        QVector<const Node *> path;

        /// All that is drawn with, so re-plugging a transform or a blur rebuilds the
        /// list even though the set of nodes drawn has not changed. Not `path`: a Merge put
        /// in between draws the same picture. See rebuild().
        bool operator==(const Entry &other) const
        {
            return node == other.node && transforms == other.transforms
                && effects == other.effects;
        }
        bool operator!=(const Entry &other) const { return !(*this == other); }
    };

    enum Roles
    {
        LayerRole = Qt::UserRole + 1,
        TransformsRole,
        EffectsRole,
    };

    /// Pathological-graph guard. A corrupt file with a deeply reused subgraph can
    /// expand combinatorially; 256 draw calls is already far past anything usable.
    static constexpr int kMaxDrawCalls = 256;

    explicit RenderList(NodeGraph *graph, Scope scope = Scope::Finished);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    const QVector<Entry> &entries() const { return m_entries; }

    /// Just the nodes drawn, in draw order. A projection rather than the storage:
    /// most callers (and every ordering test) care about what is drawn and not
    /// about what encloses it.
    QVector<VisualNode *> nodes() const;

    int revision() const { return m_revision; }

    /// The node drawn by this row, or null.
    Q_INVOKABLE mv::Node *nodeAt(int row) const;

    /// The rows a node stands for, back to front: what somebody pointing at its card means.
    ///
    /// A drawing node is its own row, or several when it is used twice. A Merge, a Transform
    /// or a Blur is everything that feeds into it. A separator is everything it moves: the
    /// spectrums that hear through it, and what has a setting linked to it. The Output and
    /// the Audio are the whole picture.
    Q_INVOKABLE QList<int> rowsOf(int nodeId) const;

    /// Re-flatten from the graph's Output. Connected to NodeGraph::topologyChanged
    /// and NOTHING else -- see the comment on that signal.
    void rebuild();
    /// The nodes and edges are the same, but what a node stands for may not be.
    void bumpRevision();

    /// Walk `n`'s stacked inputs depth-first and append the visual nodes found,
    /// bottom of the stack first.
    ///
    /// `stack` is the transform nodes currently enclosing the recursion, pushed
    /// on the way down and popped on the way out; each appended entry takes a
    /// copy. The recursion descends FROM the Output, so the push order is
    /// outermost-first, which is the order the matrices compose in. `effects` is
    /// the same thing for blur nodes -- a separate stack rather than one mixed
    /// list, because the two are consumed by different parts of LayerFrame and
    /// nothing about their relative order is meaningful.
    ///
    /// Four properties worth knowing:
    ///
    ///   - Only `stacked` inputs are followed. This is the line that stops a
    ///     future mask from being drawn as a layer as well as sampled as a matte.
    ///   - Port order is compositing order: input 0 ends up furthest back. This
    ///     is what makes a Merge's `background` port land behind `foreground`.
    ///   - A shared upstream subgraph is drawn TWICE, on purpose. `onPath` is the
    ///     way down to here, not everything visited, so it breaks cycles without
    ///     deduplicating legitimate reuse -- and the two paths can legitimately
    ///     carry different transforms.
    ///   - Only VisualNodes are appended, so Merge, Transform, Blur and the
    ///     Output itself organise the list without ever appearing in it.
    ///
    /// The cycle guard is needed IN ADDITION TO NodeGraph::canLink's, because a
    /// hand-edited or corrupt file never goes through canLink, and unguarded
    /// recursion on A->B->A is a hard crash rather than a bad picture.
    static void flatten(Node *n, QVector<Entry> &out, QVector<const Node *> &onPath,
                        QVector<Node *> &stack, QVector<Node *> &effects);

Q_SIGNALS:
    void revisionChanged();

private:
    NodeGraph *m_graph = nullptr;
    Scope m_scope;
    QVector<Entry> m_entries;
    int m_revision = 0;
};

} // namespace mv
