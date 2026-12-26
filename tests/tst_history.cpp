#include "NodeGraph.h"
#include "Snapshot.h"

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

QTEST_GUILESS_MAIN(TestHistory)

#include "tst_history.moc"
