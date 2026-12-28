#pragma once

#include "NodeGraph.h"

#include <QJsonObject>
#include <QSet>
#include <QVector>

namespace mv {

/// Write every writable, stored property a Node subclass declares, with its id and type.
QJsonObject serializeNode(const Node *node);
/// Null when this build has no such type.
Node *deserializeNode(const QJsonObject &object);

/// The graph as plain data: everything a project file keeps of it, and nothing else.
///
/// A saved project and an undo step are made from the same one on purpose. A setting that is
/// saved can be undone and the other way round, with no second list of what counts as an
/// edit for a new node type to be left off.
struct Snapshot
{
    /// In model order, which is the order the cards are stacked in.
    QVector<QJsonObject> nodes;
    QVector<NodeEdge> edges;
    QVector<DriveRecord> drives;

    bool operator==(const Snapshot &other) const
    {
        return nodes == other.nodes && edges == other.edges && drives == other.drives;
    }
    bool operator!=(const Snapshot &other) const { return !(*this == other); }

    QSet<int> nodeIds() const;

    /// Into `root` as "nodes", "connections" and "drives", and out of it again. A project file
    /// and copied nodes are both written this way.
    void writeTo(QJsonObject &root) const;
    static Snapshot readFrom(const QJsonObject &root);

    /// A node that is as it was in `previous` shares its memory with it. That is what makes
    /// two hundred steps affordable: each costs the nodes it changed and not the project.
    static Snapshot of(const NodeGraph &graph, const Snapshot &previous = {});
};

} // namespace mv
