#include "Snapshot.h"

#include <QColor>
#include <QHash>
#include <QJsonArray>
#include <QMetaProperty>

namespace mv {

/// Starting at Node's property offset skips QObject's own `objectName`; the loop
/// runs to the concrete class's property count so subclass properties come along
/// for free. Read-only properties (typeId, nodeId, bands) are skipped because they
/// are either derived or live data.
QJsonObject serializeNode(const Node *node)
{
    QJsonObject props;
    const QMetaObject *meta = node->metaObject();

    for (int i = Node::staticMetaObject.propertyOffset(); i < meta->propertyCount(); ++i) {
        const QMetaProperty prop = meta->property(i);
        if (!prop.isWritable() || !prop.isStored())
            continue;

        const QVariant value = prop.read(node);
        if (value.typeId() == QMetaType::QColor)
            props.insert(QString::fromUtf8(prop.name()),
                         value.value<QColor>().name(QColor::HexArgb));
        else
            props.insert(QString::fromUtf8(prop.name()), QJsonValue::fromVariant(value));
    }

    QJsonObject obj;
    obj.insert(QStringLiteral("id"), node->nodeId());
    obj.insert(QStringLiteral("type"), node->typeId());
    obj.insert(QStringLiteral("props"), props);
    return obj;
}

Node *deserializeNode(const QJsonObject &object)
{
    const QString type = object.value(QStringLiteral("type")).toString();
    const int id = object.value(QStringLiteral("id")).toInt();
    Node *node = NodeGraph::createNode(type, id);
    if (!node)
        return nullptr;

    const QJsonObject props = object.value(QStringLiteral("props")).toObject();
    for (auto it = props.constBegin(); it != props.constEnd(); ++it) {
        // setProperty converts through the property system, so a "#ff4488"
        // string lands correctly in a QColor property.
        node->setProperty(it.key().toUtf8().constData(), it.value().toVariant());
    }
    return node;
}

QSet<int> Snapshot::nodeIds() const
{
    QSet<int> ids;
    for (const QJsonObject &node : nodes)
        ids.insert(node.value(QStringLiteral("id")).toInt());
    return ids;
}

void Snapshot::writeTo(QJsonObject &root) const
{
    QJsonArray nodeArray;
    for (const QJsonObject &node : nodes)
        nodeArray.append(node);

    QJsonArray connections;
    for (const NodeEdge &edge : edges) {
        QJsonObject entry;
        entry.insert(QStringLiteral("from"), edge.fromId);
        entry.insert(QStringLiteral("to"), edge.toId);
        entry.insert(QStringLiteral("port"), edge.port);
        connections.append(entry);
    }

    QJsonArray driveArray;
    for (const DriveRecord &drive : drives) {
        QJsonObject entry;
        entry.insert(QStringLiteral("from"), drive.fromId);
        entry.insert(QStringLiteral("to"), drive.toId);
        entry.insert(QStringLiteral("property"), drive.setting);
        entry.insert(QStringLiteral("loudest"), drive.loudest.value_or(0.0));
        entry.insert(QStringLiteral("quietAt"), drive.quietAt);
        entry.insert(QStringLiteral("loudAt"), drive.loudAt);
        entry.insert(QStringLiteral("riseMs"), drive.riseMs);
        entry.insert(QStringLiteral("fallMs"), drive.fallMs);
        driveArray.append(entry);
    }

    root.insert(QStringLiteral("nodes"), nodeArray);
    root.insert(QStringLiteral("connections"), connections);
    root.insert(QStringLiteral("drives"), driveArray);
}

Snapshot Snapshot::readFrom(const QJsonObject &root)
{
    Snapshot graph;
    for (const QJsonValue &value : root.value(QStringLiteral("nodes")).toArray())
        graph.nodes.append(value.toObject());

    for (const QJsonValue &value : root.value(QStringLiteral("connections")).toArray()) {
        const QJsonObject obj = value.toObject();
        NodeEdge edge;
        edge.fromId = obj.value(QStringLiteral("from")).toInt();
        edge.toId = obj.value(QStringLiteral("to")).toInt();
        edge.port = obj.value(QStringLiteral("port")).toString();
        graph.edges.append(edge);
    }

    for (const QJsonValue &value : root.value(QStringLiteral("drives")).toArray()) {
        const QJsonObject obj = value.toObject();
        DriveRecord drive;
        drive.fromId = obj.value(QStringLiteral("from")).toInt();
        drive.toId = obj.value(QStringLiteral("to")).toInt();
        drive.setting = obj.value(QStringLiteral("property")).toString();
        if (const QJsonValue loudest = obj.value(QStringLiteral("loudest")); loudest.isDouble())
            drive.loudest = loudest.toDouble();
        drive.quietAt = obj.value(QStringLiteral("quietAt")).toDouble(drive.quietAt);
        drive.loudAt = obj.value(QStringLiteral("loudAt")).toDouble(drive.loudAt);
        drive.riseMs = obj.value(QStringLiteral("riseMs")).toDouble(drive.riseMs);
        drive.fallMs = obj.value(QStringLiteral("fallMs")).toDouble(drive.fallMs);
        graph.drives.append(drive);
    }
    return graph;
}

Snapshot Snapshot::of(const NodeGraph &graph, const Snapshot &previous)
{
    QHash<int, int> before;
    for (int i = 0; i < previous.nodes.size(); ++i)
        before.insert(previous.nodes.at(i).value(QStringLiteral("id")).toInt(), i);

    Snapshot now;
    for (const Node *node : graph.nodes()) {
        QJsonObject object = serializeNode(node);
        const auto known = before.constFind(node->nodeId());
        if (known != before.constEnd() && previous.nodes.at(*known) == object)
            object = previous.nodes.at(*known);
        now.nodes.append(object);

        // By port NAME rather than as a nested "inputs" object per node: it is readable,
        // diffable, and survives the port table being reordered.
        const QVector<PortSpec> &ports = node->spec().inputs;
        for (int port = 0; port < ports.size(); ++port) {
            if (const Node *source = node->input(port))
                now.edges.append({source->nodeId(), node->nodeId(), ports.at(port).name});
        }
    }

    for (const Drive *drive : graph.drives()) {
        DriveRecord record;
        record.fromId = drive->sourceId();
        record.toId = drive->targetId();
        record.setting = drive->setting();
        record.loudest = drive->loudest();
        record.quietAt = drive->quietAt();
        record.loudAt = drive->loudAt();
        record.riseMs = drive->riseMs();
        record.fallMs = drive->fallMs();
        now.drives.append(record);
    }
    return now;
}

} // namespace mv
