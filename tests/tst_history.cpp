#include "NodeGraph.h"
#include "Snapshot.h"

#include <QMetaProperty>
#include <QSet>
#include <QSignalSpy>
#include <QTest>

using namespace mv;

namespace {

/// The starting project, with its separator linked to a transform that is on the way to the
/// output. Enough for every kind of thing an undo has to put back: settings, positions,
/// pipes, and a link with numbers of its own.
struct Fixture
{
    NodeGraph graph;
    int output = 1;
    int separator = 3;
    int spectrum = 5;
    int transform = 0;

    Fixture()
    {
        graph.loadDefaults();
        transform = graph.addNode(QStringLiteral("transform"), 400, 400);
        graph.link(spectrum, transform, QStringLiteral("visual"));
        graph.link(transform, output, QStringLiteral("visual"));
        link("scale")->setProperty("loudest", 1.5);
    }

    Node *node(int id) const { return graph.nodeById(id); }
    Drive *link(const char *setting)
    {
        return graph.addDrive(separator, transform, QString::fromLatin1(setting));
    }
};

} // namespace

/// Undo: the graph as data, going back to it in place, and what counts as one step.
class TestHistory : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    // ---- the graph as data
    void aSnapshotChangesOnlyWithTheGraph();

    // ---- going back to it
    void restoringASettingTouchesNothingElse();
    void restoringADeletedNodeBringsBackItsPipesAndLinks();
    void restoringANodeAwayRemovesIt();
    void aRestoredGraphNeverReusesAnId();
    void restoringALinkPutsBackItsSourceAndItsPlace();
    void restoringEveryPropertyOfEveryType_data();
    void restoringEveryPropertyOfEveryType();
};

void TestHistory::aSnapshotChangesOnlyWithTheGraph()
{
    Fixture f;
    Snapshot last = Snapshot::of(f.graph);
    QCOMPARE(last.nodes.size(), 6);
    QCOMPARE(last.edges.size(), 5);
    QCOMPARE(last.drives.size(), 1);
    QVERIFY(Snapshot::of(f.graph) == last);
    // Sharing memory with the last one is not allowed to change the answer.
    QVERIFY(Snapshot::of(f.graph, last) == last);

    const auto differs = [&](const char *after) {
        const Snapshot now = Snapshot::of(f.graph, last);
        const bool different = !(now == last);
        if (!different)
            qWarning("the snapshot did not notice %s", after);
        last = now;
        return different;
    };

    f.node(f.spectrum)->setProperty("graphX", 8.0);
    QVERIFY(differs("a move"));
    f.node(f.spectrum)->setProperty("colorA", QColor(1, 2, 3));
    QVERIFY(differs("a colour"));
    f.graph.unlink(f.output, QStringLiteral("visual"));
    QVERIFY(differs("a pipe taken out"));
    f.graph.link(f.transform, f.output, QStringLiteral("visual"));
    QVERIFY(differs("a pipe put in"));
    f.link("rotation");
    QVERIFY(differs("a new link"));
    f.graph.driveFor(f.transform, QStringLiteral("rotation"))->setProperty("riseMs", 40.0);
    QVERIFY(differs("a link's number"));

    // The music moves a linked setting sixty times a second. None of that is an edit.
    f.node(f.transform)->setLive(QStringLiteral("scale"), 1.3);
    QCOMPARE(f.node(f.transform)->live()->value(QStringLiteral("scale")).toDouble(), 1.3);
    QVERIFY(Snapshot::of(f.graph, last) == last);
}

void TestHistory::restoringASettingTouchesNothingElse()
{
    Fixture f;
    const Snapshot before = Snapshot::of(f.graph);
    const QVector<Node *> nodes = f.graph.nodes();
    Drive *drive = f.graph.driveFor(f.transform, QStringLiteral("scale"));
    f.graph.setSelectedNodeId(f.separator);

    f.node(f.spectrum)->setProperty("graphX", 999.0);
    f.node(f.spectrum)->setProperty("cornerRadius", 0.9);

    QSignalSpy topology(&f.graph, &NodeGraph::topologyChanged);
    QSignalSpy drives(&f.graph, &NodeGraph::drivesChanged);
    QSignalSpy count(&f.graph, &NodeGraph::countChanged);
    QSignalSpy edits(&f.graph, &NodeGraph::graphChanged);
    QCOMPARE(f.graph.restore(before), QSet<int>{f.spectrum});
    QCOMPARE(edits.size(), 1);

    QVERIFY(Snapshot::of(f.graph) == before);
    // A topology change rebuilds every pipe and the draw list, which is a flash on the
    // canvas for a number that moved.
    QCOMPARE(topology.size(), 0);
    QCOMPARE(drives.size(), 0);
    QCOMPARE(count.size(), 0);
    // The same objects: a new one would reload its image and rebuild its card.
    QCOMPARE(f.graph.nodes(), nodes);
    QCOMPARE(f.graph.driveFor(f.transform, QStringLiteral("scale")), drive);
    QCOMPARE(f.graph.selectedNodeId(), f.separator);
}

void TestHistory::restoringADeletedNodeBringsBackItsPipesAndLinks()
{
    // The separator: it is in the middle of the list, a pipe runs into it and one out, and
    // it drives a setting of another node.
    Fixture f;
    const Snapshot before = Snapshot::of(f.graph);
    QVERIFY(f.graph.removeNode(f.separator));
    QVERIFY(!f.node(f.transform)->isDriven(QStringLiteral("scale")));

    QSignalSpy topology(&f.graph, &NodeGraph::topologyChanged);
    const QSet<int> changed = f.graph.restore(before);
    QVERIFY(changed.contains(f.separator));
    QVERIFY(Snapshot::of(f.graph) == before);
    QCOMPARE(topology.size(), 1);

    QCOMPARE(f.graph.nodeAt(2), f.node(f.separator));
    QCOMPARE(f.node(f.separator)->sourceId(QStringLiteral("audio")), 2);
    QCOMPARE(f.node(f.spectrum)->sourceId(QStringLiteral("audio")), f.separator);

    const Drive *drive = f.graph.driveFor(f.transform, QStringLiteral("scale"));
    QVERIFY(drive);
    QCOMPARE(drive->sourceId(), f.separator);
    QCOMPARE(drive->loudest(), 1.5);
    // And the music moves the picture again, which the numbers alone do not show.
    f.node(f.transform)->setLive(QStringLiteral("scale"), 1.3);
    QCOMPARE(f.node(f.transform)->live()->value(QStringLiteral("scale")).toDouble(), 1.3);

    // The one that is back counts as part of the document like any other.
    QSignalSpy edits(&f.graph, &NodeGraph::graphChanged);
    f.node(f.separator)->setProperty("graphX", 12.0);
    QCOMPARE(edits.size(), 1);
}

void TestHistory::restoringANodeAwayRemovesIt()
{
    Fixture f;
    const Snapshot before = Snapshot::of(f.graph);
    const int text = f.graph.addNode(QStringLiteral("text"), 0, 0);
    f.graph.link(text, f.transform, QStringLiteral("visual"));
    f.graph.addDrive(f.separator, text, QStringLiteral("posY"));
    f.graph.setSelectedNodeId(text);

    QSignalSpy count(&f.graph, &NodeGraph::countChanged);
    // The text is not named: there is nothing left of it to select.
    QCOMPARE(f.graph.restore(before), QSet<int>{f.transform});
    QVERIFY(Snapshot::of(f.graph) == before);
    QVERIFY(!f.node(text));
    QCOMPARE(count.size(), 1);
    QCOMPARE(f.graph.selectedNodeId(), 0);
}

void TestHistory::aRestoredGraphNeverReusesAnId()
{
    // Redo could still bring the first one back, and an analyzer is keyed by its id.
    Fixture f;
    const Snapshot before = Snapshot::of(f.graph);
    const int first = f.graph.addNode(QStringLiteral("separator"), 0, 0);
    f.graph.restore(before);
    QCOMPARE(f.graph.addNode(QStringLiteral("separator"), 0, 0), first + 1);
}

void TestHistory::restoringALinkPutsBackItsSourceAndItsPlace()
{
    Fixture f;
    f.link("rotation");
    const Snapshot before = Snapshot::of(f.graph);

    // Another source on one, and the other taken away and made again, which puts it last.
    f.graph.addDrive(2, f.transform, QStringLiteral("rotation"));
    f.graph.removeDrive(f.transform, QStringLiteral("scale"));
    f.link("scale");
    QVERIFY(Snapshot::of(f.graph) != before);

    QSignalSpy topology(&f.graph, &NodeGraph::topologyChanged);
    QSignalSpy drives(&f.graph, &NodeGraph::drivesChanged);
    QCOMPARE(f.graph.restore(before), QSet<int>{f.transform});
    QVERIFY(Snapshot::of(f.graph) == before);
    QCOMPARE(drives.size(), 1);
    QCOMPARE(topology.size(), 0);
    // The node is told how far its setting can go, not only the link.
    QCOMPARE(f.node(f.transform)->loudestOf(QStringLiteral("scale")), 1.5);
}

void TestHistory::restoringEveryPropertyOfEveryType_data()
{
    QTest::addColumn<QString>("typeId");
    for (const NodeTypeSpec &spec : allNodeTypes())
        QTest::newRow(qUtf8Printable(spec.typeId)) << spec.typeId;
}

void TestHistory::restoringEveryPropertyOfEveryType()
{
    QFETCH(QString, typeId);
    NodeGraph graph;
    graph.loadDefaults();
    int id = 0;
    for (const Node *node : graph.nodes()) {
        if (node->typeId() == typeId)
            id = node->nodeId();
    }
    if (!id)
        id = graph.addNode(typeId, 0, 0);
    Node *node = graph.nodeById(id);
    QVERIFY(node);

    const Snapshot before = Snapshot::of(graph);
    int walked = 0;
    const QMetaObject *meta = node->metaObject();
    for (int i = Node::staticMetaObject.propertyOffset(); i < meta->propertyCount(); ++i) {
        const QMetaProperty property = meta->property(i);
        if (!property.isWritable() || !property.isStored())
            continue;

        const QVariant old = property.read(node);
        QVariant other;
        switch (old.typeId()) {
        case QMetaType::Bool:
            other = !old.toBool();
            break;
        case QMetaType::Int:
            other = old.toInt() + 3;
            break;
        case QMetaType::Double:
            other = old.toDouble() + 0.125;
            break;
        case QMetaType::QString:
            other = QString(old.toString() + QStringLiteral(" changed"));
            break;
        case QMetaType::QColor:
            other = QColor(1, 2, 3, 4);
            break;
        default:
            QFAIL(qPrintable(QStringLiteral("no other value for a %1, the type of %2.%3")
                                 .arg(QString::fromLatin1(property.typeName()), typeId,
                                      QString::fromLatin1(property.name()))));
        }
        QVERIFY(property.write(node, other));
        QVERIFY2(Snapshot::of(graph) != before, property.name());
        QCOMPARE(graph.restore(before), QSet<int>{id});
        QVERIFY2(property.read(node) == old, property.name());
        ++walked;
    }
    QVERIFY(walked >= 3);
    QVERIFY(Snapshot::of(graph) == before);
}

QTEST_GUILESS_MAIN(TestHistory)

#include "tst_history.moc"
