#include "History.h"
#include "NodeGraph.h"
#include "Project.h"
#include "Snapshot.h"

#include <QMetaProperty>
#include <QSet>
#include <QSignalSpy>
#include <QTemporaryDir>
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

/// The same with a project and a history on it, as the editor has them.
struct Editing : Fixture
{
    Project project;
    History history{graph, project};
    QTemporaryDir dir;

    Editing()
    {
        project.setGraph(&graph);
        // Saved, so that the steps the fixture itself took are behind us.
        project.save(file());
        project.load(file());
    }
    QUrl file() const { return QUrl::fromLocalFile(dir.filePath(QStringLiteral("p.mvproj"))); }

    void moveTo(double x) { node(spectrum)->setProperty("graphX", x); }
    double x() const { return node(spectrum)->property("graphX").toDouble(); }
};

/// Back to the event loop, which is where one thing somebody did ends and the next begins.
void turn()
{
    QCoreApplication::processEvents();
}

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

    // ---- what is one step
    void oneTurnIsOneStep();
    void aGestureIsOneStep();
    void undoInsideAGestureLeavesItOpen();
    void aGestureWhoseOwnerDiesIsOver();
    void oneGestureDoesNotSwallowAnother();
    void aStepThatChangesNothingIsNoStep();
    void aLiveValueIsNotAStep();
    void theOldestStepsGoFirst();

    // ---- what an undo leaves behind
    void anEditAfterAnUndoDropsTheRedo();
    void undoingToTheSavedStateClearsTheDot();
    void newAndLoadClearTheHistory();
    void undoSelectsWhatItChanged();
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

void TestHistory::oneTurnIsOneStep()
{
    // Adding a node onto a pipe is a new node and two pipes, and one thing to somebody who
    // did it with one click.
    Editing e;
    const Snapshot before = Snapshot::of(e.graph);
    QVERIFY(!e.history.canUndo());

    QSignalSpy changed(&e.history, &History::changed);
    const int blur = e.graph.addNode(QStringLiteral("blur"), 0, 0);
    e.graph.link(e.transform, blur, QStringLiteral("visual"));
    e.graph.link(blur, e.output, QStringLiteral("visual"));
    // Straight away: the menu may be opened before the turn is over.
    QVERIFY(e.history.canUndo());
    QVERIFY(!changed.isEmpty());
    turn();
    e.moveTo(1.0);
    turn();

    e.history.undo();
    QVERIFY(e.node(blur));
    QVERIFY(e.history.canUndo());
    e.history.undo();
    QVERIFY(Snapshot::of(e.graph) == before);
    QVERIFY(!e.history.canUndo());

    e.history.redo();
    e.history.redo();
    QCOMPARE(e.node(e.output)->sourceId(QStringLiteral("visual")), blur);
    QCOMPARE(e.x(), 1.0);
    QVERIFY(!e.history.canRedo());

    // Nothing left either way is nothing to do, not a crash.
    e.history.redo();
    QCOMPARE(e.x(), 1.0);
}

void TestHistory::aGestureIsOneStep()
{
    Editing e;
    const double before = e.x();
    QObject slider;
    e.history.begin(&slider);
    for (int i = 1; i <= 50; ++i) {
        e.moveTo(before + i);
        turn();
    }
    e.history.end(&slider);
    turn();
    e.moveTo(7.0);
    turn();

    e.history.undo();
    QCOMPARE(e.x(), before + 50);
    e.history.undo();
    QCOMPARE(e.x(), before);
    QVERIFY(!e.history.canUndo());
}

void TestHistory::undoInsideAGestureLeavesItOpen()
{
    // Ctrl+Z with the mouse still down. The drag goes on afterwards, and must not turn into
    // a step for every move it still makes.
    Editing e;
    const double before = e.x();
    QObject slider;
    e.history.begin(&slider);
    e.moveTo(before + 1);
    turn();
    e.moveTo(before + 2);
    turn();
    e.history.undo();
    QCOMPARE(e.x(), before);

    e.moveTo(before + 3);
    turn();
    e.moveTo(before + 4);
    turn();
    e.history.end(&slider);
    turn();
    e.history.undo();
    QCOMPARE(e.x(), before);
    QVERIFY(!e.history.canUndo());
}

void TestHistory::aGestureWhoseOwnerDiesIsOver()
{
    // A slider goes with the inspector when its node is deleted under the mouse. Left open,
    // its gesture would swallow everything done from then on.
    Editing e;
    const double before = e.x();
    auto *slider = new QObject;
    e.history.begin(slider);
    e.moveTo(before + 1);
    delete slider;
    turn();

    e.moveTo(before + 2);
    turn();
    e.moveTo(before + 3);
    turn();
    e.history.undo();
    QCOMPARE(e.x(), before + 2);
    e.history.undo();
    QCOMPARE(e.x(), before + 1);
    e.history.undo();
    QCOMPARE(e.x(), before);
}

void TestHistory::oneGestureDoesNotSwallowAnother()
{
    // A name half typed keeps its field's edit open, and a card can be dragged meanwhile.
    Editing e;
    const double before = e.x();
    QObject field;
    QObject card;
    e.history.begin(&field);
    e.node(e.spectrum)->setProperty("name", QStringLiteral("Ba"));
    turn();
    e.history.begin(&card);
    e.moveTo(before + 1);
    turn();
    e.moveTo(before + 2);
    turn();
    e.history.end(&card);
    turn();
    e.node(e.spectrum)->setProperty("name", QStringLiteral("Bars"));
    turn();
    e.history.end(&field);
    turn();

    e.history.undo();
    QCOMPARE(e.node(e.spectrum)->name(), QStringLiteral("Ba"));
    QCOMPARE(e.x(), before + 2);
    e.history.undo();
    QCOMPARE(e.x(), before);
    QCOMPARE(e.node(e.spectrum)->name(), QStringLiteral("Ba"));
    e.history.undo();
    QVERIFY(e.node(e.spectrum)->name() != QStringLiteral("Ba"));
    QVERIFY(!e.history.canUndo());
}

void TestHistory::aStepThatChangesNothingIsNoStep()
{
    // A pipe picked up and put back where it was.
    Editing e;
    e.moveTo(1.0);
    turn();
    QObject dot;
    e.history.begin(&dot);
    e.graph.unlink(e.output, QStringLiteral("visual"));
    turn();
    e.graph.link(e.transform, e.output, QStringLiteral("visual"));
    e.history.end(&dot);
    turn();

    e.history.undo();
    QVERIFY(e.x() != 1.0);
    QVERIFY(!e.history.canUndo());
}

void TestHistory::aLiveValueIsNotAStep()
{
    Editing e;
    e.node(e.transform)->setLive(QStringLiteral("scale"), 1.4);
    turn();
    QVERIFY(!e.history.canUndo());

    // Nor does it get into a step made while the music plays.
    e.moveTo(1.0);
    turn();
    e.node(e.transform)->setLive(QStringLiteral("scale"), 1.2);
    e.history.undo();
    QCOMPARE(e.node(e.transform)->property("scale").toDouble(), 1.0);
    QCOMPARE(e.node(e.transform)->live()->value(QStringLiteral("scale")).toDouble(), 1.2);
}

void TestHistory::theOldestStepsGoFirst()
{
    Editing e;
    for (int i = 1; i <= History::kMaxSteps + 10; ++i) {
        e.moveTo(1000.0 + i);
        turn();
    }
    int undone = 0;
    while (e.history.canUndo()) {
        e.history.undo();
        ++undone;
    }
    QVERIFY(undone >= 100);
    QCOMPARE(undone, History::kMaxSteps);
    QCOMPARE(e.x(), 1010.0);
}

void TestHistory::anEditAfterAnUndoDropsTheRedo()
{
    Editing e;
    e.moveTo(1.0);
    turn();
    e.history.undo();
    QVERIFY(e.history.canRedo());

    e.moveTo(2.0);
    QVERIFY(!e.history.canRedo());
    e.history.redo();
    QCOMPARE(e.x(), 2.0);
    turn();
    QVERIFY(!e.history.canRedo());
}

void TestHistory::undoingToTheSavedStateClearsTheDot()
{
    Editing e;
    QVERIFY(!e.project.isModified());
    e.moveTo(1.0);
    turn();
    QVERIFY(e.project.isModified());
    e.history.undo();
    QVERIFY(!e.project.isModified());
    e.history.redo();
    QVERIFY(e.project.isModified());

    // Saving moves the mark and keeps the steps: from here undo leads away from the file.
    QVERIFY(e.project.save(e.file()));
    QVERIFY(!e.project.isModified());
    QVERIFY(e.history.canUndo());
    e.history.undo();
    QVERIFY(e.project.isModified());
    e.history.redo();
    QVERIFY(!e.project.isModified());
}

void TestHistory::newAndLoadClearTheHistory()
{
    Editing e;
    const auto editThenUndoOnce = [&e] {
        e.moveTo(1.0);
        turn();
        e.moveTo(2.0);
        turn();
        e.history.undo();
        return e.history.canUndo() && e.history.canRedo();
    };

    QVERIFY(editThenUndoOnce());
    QVERIFY(e.project.load(e.file()));
    turn();
    QVERIFY(!e.history.canUndo());
    QVERIFY(!e.history.canRedo());
    QVERIFY(!e.project.isModified());

    QVERIFY(editThenUndoOnce());
    e.project.newProject();
    turn();
    QVERIFY(!e.history.canUndo());
    QVERIFY(!e.history.canRedo());
    QVERIFY(!e.project.isModified());
}

void TestHistory::undoSelectsWhatItChanged()
{
    Editing e;
    e.moveTo(1.0);
    turn();
    e.graph.setSelectedNodeId(e.transform);
    e.history.undo();
    QCOMPARE(e.graph.selectedNodeId(), e.spectrum);

    // Deleting this one changed the two it was joined to as well. It is the one to look at.
    e.graph.setSelectedNodeId(e.separator);
    QVERIFY(e.graph.removeNode(e.separator));
    turn();
    QCOMPARE(e.graph.selectedNodeId(), 0);
    e.history.undo();
    QCOMPARE(e.graph.selectedNodeId(), e.separator);

    // All of them, when it was several. Doing it again changes only what they were joined to,
    // which is not something to go and look at.
    e.graph.setSelectedIds({e.separator, e.transform, 4});
    QVERIFY(e.graph.removeNodes(e.graph.selectedIds()));
    turn();
    e.history.undo();
    const QList<int> back = e.graph.selectedIds();
    QCOMPARE(QSet<int>(back.begin(), back.end()), QSet<int>({e.separator, e.transform, 4}));
    e.history.redo();
    QVERIFY(e.graph.selectedIds().isEmpty());
    e.history.undo();

    // The selection alone is not a step.
    e.graph.setSelectedNodeId(e.transform);
    turn();
    QVERIFY(!e.history.canUndo());
}

QTEST_GUILESS_MAIN(TestHistory)

#include "tst_history.moc"
