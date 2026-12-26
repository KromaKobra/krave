#include "Snapshot.h"

#include <QColor>
#include <QHash>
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
