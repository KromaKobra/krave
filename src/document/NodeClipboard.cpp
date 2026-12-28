#include "NodeClipboard.h"
#include "NodeGraph.h"
#include "Project.h"
#include "Snapshot.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMimeData>
#include <QUuid>

#include <algorithm>

namespace mv {
namespace {

const QString kMimeType = QStringLiteral("application/x-krave-nodes+json");

/// What is on the clipboard, or an empty object. The version is a project file's, because the
/// nodes are written the same way, and is refused for the same reasons.
QJsonObject clipboardContents()
{
    const QMimeData *data = QGuiApplication::clipboard()->mimeData();
    if (!data)
        return {};
    const QJsonObject root = QJsonDocument::fromJson(data->data(kMimeType)).object();
    const int version = root.value(QStringLiteral("version")).toInt();
    return version >= Project::kOldestReadableVersion && version <= Project::kFormatVersion
        ? root
        : QJsonObject();
}

} // namespace

NodeClipboard::NodeClipboard(NodeGraph &graph, Project &project, QObject *parent)
    : QObject(parent)
    , m_graph(graph)
{
    const auto newDocument = [this] { m_document = QUuid::createUuid().toString(); };
    newDocument();
    connect(&project, &Project::loaded, this, newDocument);
    connect(QGuiApplication::clipboard(), &QClipboard::dataChanged, this, &NodeClipboard::look);
    look();
}

void NodeClipboard::look()
{
    const QMimeData *data = QGuiApplication::clipboard()->mimeData();
    const bool hasNodes = data && data->hasFormat(kMimeType);
    if (m_hasNodes == hasNodes)
        return;
    m_hasNodes = hasNodes;
    Q_EMIT hasNodesChanged();
}

bool NodeClipboard::copy(const QList<int> &nodeIds)
{
    const Snapshot all = Snapshot::of(m_graph);
    Snapshot copied;
    for (const QJsonObject &node : all.nodes) {
        const int id = node.value(QStringLiteral("id")).toInt();
        // What can be removed is what there can be any number of.
        if (nodeIds.contains(id) && m_graph.canRemove(id))
            copied.nodes.append(node);
    }
    if (copied.nodes.isEmpty())
        return false;

    const QSet<int> ids = copied.nodeIds();
    for (const NodeEdge &edge : all.edges) {
        if (!ids.contains(edge.toId))
            continue;
        const Node *to = m_graph.nodeById(edge.toId);
        if (ids.contains(edge.fromId) || !to->spec().inputs.at(to->portIndex(edge.port)).stacked)
            copied.edges.append(edge);
    }
    std::copy_if(all.drives.begin(), all.drives.end(), std::back_inserter(copied.drives),
                 [&ids](const DriveRecord &drive) { return ids.contains(drive.toId); });

    QJsonObject root;
    root.insert(QStringLiteral("version"), Project::kFormatVersion);
    root.insert(QStringLiteral("document"), m_document);
    if (const AudioNode *track = m_graph.audioNode())
        root.insert(QStringLiteral("track"), track->nodeId());
    copied.writeTo(root);

    auto *data = new QMimeData;
    data->setData(kMimeType, QJsonDocument(root).toJson(QJsonDocument::Compact));
    QGuiApplication::clipboard()->setMimeData(data);
    return true;
}

QVariantList NodeClipboard::places() const
{
    QVariantList result;
    for (const QJsonObject &node : Snapshot::readFrom(clipboardContents()).nodes) {
        const QJsonObject props = node.value(QStringLiteral("props")).toObject();
        result.append(QVariantMap{
            {QStringLiteral("graphX"), props.value(QStringLiteral("graphX")).toDouble()},
            {QStringLiteral("graphY"), props.value(QStringLiteral("graphY")).toDouble()},
        });
    }
    return result;
}

QList<int> NodeClipboard::paste(qreal dx, qreal dy)
{
    const QJsonObject root = clipboardContents();
    const Snapshot copied = Snapshot::readFrom(root);

    QHash<int, int> outside;
    if (root.value(QStringLiteral("document")).toString() == m_document) {
        // Ids are never used twice, so this is the same node or, if it was deleted, none.
        for (const Node *node : m_graph.nodes())
            outside.insert(node->nodeId(), node->nodeId());
    } else if (const AudioNode *track = m_graph.audioNode()) {
        outside.insert(root.value(QStringLiteral("track")).toInt(), track->nodeId());
    }

    const QList<int> ids = m_graph.addCopies(copied, outside, dx, dy);
    if (!ids.isEmpty())
        m_graph.setSelectedIds(ids);
    return ids;
}

} // namespace mv
