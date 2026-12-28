#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>

namespace mv {

class NodeGraph;
class Project;

/// Copying nodes and pasting them.
///
/// They go on the system's clipboard, so that they can be pasted into another project, or into
/// another Krave. In a format of their own and not as text, or a paste into a text field would
/// fill it with JSON.
///
/// The pipes and links between the copied nodes are copied with them. Of the ones that come in
/// from a node that was not, a copy keeps what it listens to and what it is cut out with, and is
/// not put on top of what the original is on top of. That is PortSpec::stacked: with a pipe like
/// that kept as well, joining a text and its copy would draw everything under them twice.
class NodeClipboard : public QObject
{
    Q_OBJECT

    /// Are there nodes to paste?
    Q_PROPERTY(bool hasNodes READ hasNodes NOTIFY hasNodesChanged)

public:
    NodeClipboard(NodeGraph &graph, Project &project, QObject *parent = nullptr);

    bool hasNodes() const { return m_hasNodes; }

    /// Copy these, but for the Output and the Audio node, which there is one of. With nothing
    /// left to copy, what was on the clipboard stays there, and this is false.
    Q_INVOKABLE bool copy(const QList<int> &nodeIds);

    /// Where the copied nodes were, as [{ graphX, graphY }]. Empty if there are none.
    Q_INVOKABLE QVariantList places() const;

    /// Add them to the graph, (dx, dy) from there, select them and return their ids.
    Q_INVOKABLE QList<int> paste(qreal dx, qreal dy);

Q_SIGNALS:
    void hasNodesChanged();

private:
    void look();

    NodeGraph &m_graph;
    /// Says which document the copied ids are from. Another one has the same ids for other
    /// nodes, so there only the track is known again: every project has one.
    QString m_document;
    bool m_hasNodes = false;
};

} // namespace mv
