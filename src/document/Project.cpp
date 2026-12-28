#include "Project.h"
#include "NodeGraph.h"
#include "Snapshot.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

namespace mv {

Project::Project(QObject *parent)
    : QObject(parent)
{
}

void Project::setGraph(NodeGraph *graph)
{
    m_graph = graph;
    if (m_graph) {
        // graphChanged, not topologyChanged: a property edit and a moved node are
        // both edits, and both should mark the document dirty.
        connect(m_graph, &NodeGraph::graphChanged, this, [this] { setModified(true); });
    }
}

QString Project::displayName() const
{
    if (m_filePath.isEmpty())
        return tr("Untitled");
    return QFileInfo(m_filePath).completeBaseName();
}

void Project::setFilePath(const QString &path)
{
    if (m_filePath == path)
        return;
    m_filePath = path;
    Q_EMIT filePathChanged();
}

void Project::setModified(bool modified)
{
    if (m_modified == modified)
        return;
    m_modified = modified;
    Q_EMIT modifiedChanged();
}

void Project::setError(const QString &message)
{
    m_lastError = message;
    Q_EMIT lastErrorChanged();
}

bool Project::save(const QUrl &url)
{
    if (!m_graph) {
        setError(tr("No node graph is attached."));
        return false;
    }

    const QString path = url.isLocalFile() ? url.toLocalFile() : url.toString();
    if (path.isEmpty()) {
        setError(tr("No file name given."));
        return false;
    }

    QJsonObject canvas;
    canvas.insert(QStringLiteral("width"), m_canvasWidth);
    canvas.insert(QStringLiteral("height"), m_canvasHeight);
    canvas.insert(QStringLiteral("color"), m_canvasColor.name(QColor::HexArgb));

    QJsonObject root;
    root.insert(QStringLiteral("format"), QStringLiteral("music-visualizer-project"));
    root.insert(QStringLiteral("version"), kFormatVersion);
    root.insert(QStringLiteral("canvas"), canvas);
    Snapshot::of(*m_graph).writeTo(root);

    // QSaveFile so a failed write cannot destroy the previous project file.
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        setError(tr("Could not open %1 for writing.").arg(path));
        return false;
    }
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        setError(tr("Could not write %1.").arg(path));
        return false;
    }

    setError({});
    setFilePath(path);
    setModified(false);
    Q_EMIT saved();
    return true;
}

bool Project::saveCurrent()
{
    if (m_filePath.isEmpty())
        return false;
    return save(QUrl::fromLocalFile(m_filePath));
}

bool Project::load(const QUrl &url)
{
    if (!m_graph) {
        setError(tr("No node graph is attached."));
        return false;
    }

    const QString path = url.isLocalFile() ? url.toLocalFile() : url.toString();
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        setError(tr("Could not open %1.").arg(path));
        return false;
    }

    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        setError(tr("%1 is not a valid project file: %2")
                     .arg(QFileInfo(path).fileName(), parseError.errorString()));
        return false;
    }

    const QJsonObject root = doc.object();
    const int version = root.value(QStringLiteral("version")).toInt();
    if (version > kFormatVersion) {
        setError(tr("This project was made with a newer version of the app "
                    "(format %1, this build understands %2).")
                     .arg(version)
                     .arg(kFormatVersion));
        return false;
    }
    if (version < kOldestReadableVersion) {
        setError(tr("%1 is an older project format (%2); this build reads formats %3 to "
                    "%4. An older copy of Krave's source has a converter for it, "
                    "tools/migrate_v2_to_v3.py.")
                     .arg(QFileInfo(path).fileName())
                     .arg(version)
                     .arg(kOldestReadableVersion)
                     .arg(kFormatVersion));
        return false;
    }

    const QJsonObject canvas = root.value(QStringLiteral("canvas")).toObject();
    m_canvasWidth = canvas.value(QStringLiteral("width")).toInt(1920);
    m_canvasHeight = canvas.value(QStringLiteral("height")).toInt(1080);
    m_canvasColor = QColor(canvas.value(QStringLiteral("color")).toString(QStringLiteral("#0b0b12")));

    // Two passes: create every node with the id from the file, then resolve the
    // edge list against those ids. resetNodes validates each edge and drops the
    // ones that fail, so one bad connection does not lose the project.
    const Snapshot graph = Snapshot::readFrom(root);
    QVector<Node *> nodes;
    for (const QJsonObject &object : graph.nodes) {
        if (Node *node = deserializeNode(object))
            nodes.append(node);
    }

    m_graph->resetNodes(nodes, graph.edges, graph.drives);

    setError({});
    setFilePath(path);
    Q_EMIT canvasChanged();
    Q_EMIT loaded();
    // resetNodes marked the document dirty; a freshly loaded file is not.
    setModified(false);
    return true;
}

void Project::newProject()
{
    if (!m_graph)
        return;

    m_canvasWidth = 1920;
    m_canvasHeight = 1080;
    m_canvasColor = QColor(QStringLiteral("#0b0b12"));
    m_graph->loadDefaults();

    setFilePath({});
    setError({});
    Q_EMIT canvasChanged();
    Q_EMIT loaded();
    setModified(false);
}

} // namespace mv
