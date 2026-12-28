#include "History.h"
#include "NodeClipboard.h"
#include "NodeGraph.h"
#include "Project.h"
#include "Snapshot.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QMimeData>
#include <QSignalSpy>
#include <QTest>

using namespace mv;

namespace {

/// The starting project, as the editor has it: output 1, audio 2, separator 3, background 4 and
/// spectrum 5, joined up.
struct Editing
{
    NodeGraph graph;
    Project project;
    History history{graph, project};
    NodeClipboard clipboard{graph, project};

    Editing()
    {
        project.setGraph(&graph);
        project.newProject();
    }

    int sourceOf(int id, const char *port) const
    {
        const Node *node = graph.nodeById(id);
        const Node *source = node->input(node->portIndex(QString::fromLatin1(port)));
        return source ? source->nodeId() : 0;
    }
    /// The only one of these that is of `type`, or 0.
    int typed(const QList<int> &ids, const char *type) const
    {
        for (const int id : ids) {
            if (graph.nodeById(id)->typeId() == QLatin1String(type))
                return id;
        }
        return 0;
    }
};

constexpr int kOutput = 1;
constexpr int kAudio = 2;
constexpr int kSeparator = 3;
constexpr int kBackground = 4;
constexpr int kSpectrum = 5;

} // namespace

/// Copying nodes: what comes along, what the copy stays joined to, and in which project.
class TestClipboard : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init() { QGuiApplication::clipboard()->clear(); }

    void aCopyHasEverySetting_data();
    void aCopyHasEverySetting();
    void whatIsBetweenTheCopiesIsCopied();
    void aCopyHearsWhatTheOriginalHears();
    void aCopyIsNotPutOnTopOfAnything();
    void aCopiedMaskKeepsItsMask();
    void aSourceDeletedSinceIsLeftOut();
    void anotherProjectSharesOnlyItsTrack();
    void theOutputAndTheAudioNodeAreNotCopied();
    void whatIsCopiedIsWhatWasThereThen();
    void aPasteIsOneChangeAndOneUndo();
    void otherThingsOnTheClipboardAreNoNodes();
};

void TestClipboard::aCopyHasEverySetting_data()
{
    QTest::addColumn<QString>("type");
    for (const NodeTypeSpec &spec : allNodeTypes()) {
        if (!spec.essential)
            QTest::newRow(qPrintable(spec.typeId)) << spec.typeId;
    }
}

void TestClipboard::aCopyHasEverySetting()
{
    QFETCH(QString, type);
    Editing e;
    const int id = e.graph.addNode(type, 100, 200);
    Node *node = e.graph.nodeById(id);
    // Something other than the default, for every setting there is.
    const QMetaObject *meta = node->metaObject();
    for (int i = Node::staticMetaObject.propertyOffset(); i < meta->propertyCount(); ++i) {
        const QMetaProperty property = meta->property(i);
        if (!property.isWritable() || !property.isStored())
            continue;
        const QVariant value = property.read(node);
        if (value.typeId() == QMetaType::QString)
            property.write(node, QStringLiteral("other"));
        else if (value.typeId() == QMetaType::Bool)
            property.write(node, !value.toBool());
        else if (value.typeId() == QMetaType::QColor)
            property.write(node, QColor(1, 2, 3, 4));
        else if (value.canConvert<double>())
            property.write(node, value.toDouble() + 1);
    }

    QVERIFY(e.clipboard.copy({id}));
    const QList<int> pasted = e.clipboard.paste(30, 40);
    QCOMPARE(pasted.size(), 1);
    QVERIFY(pasted.constFirst() != id);

    QJsonObject before = serializeNode(node).value(QStringLiteral("props")).toObject();
    before[QStringLiteral("graphX")] = before[QStringLiteral("graphX")].toDouble() + 30;
    before[QStringLiteral("graphY")] = before[QStringLiteral("graphY")].toDouble() + 40;
    QCOMPARE(serializeNode(e.graph.nodeById(pasted.constFirst()))
                 .value(QStringLiteral("props")).toObject(),
             before);
}

void TestClipboard::whatIsBetweenTheCopiesIsCopied()
{
    Editing e;
    const int transform = e.graph.addNode(QStringLiteral("transform"), 0, 0);
    QVERIFY(e.graph.link(kSpectrum, transform, QStringLiteral("visual")));
    Drive *drive = e.graph.addDrive(kSeparator, transform, QStringLiteral("scale"));
    drive->setProperty("loudest", 1.5);
    drive->setProperty("quietAt", 0.2);
    drive->setProperty("riseMs", 40.0);

    const Snapshot before = Snapshot::of(e.graph);
    QVERIFY(e.clipboard.copy({transform, kSpectrum, kSeparator, kBackground}));
    const QList<int> pasted = e.clipboard.paste(0, 0);
    QCOMPARE(pasted.size(), 4);
    QCOMPARE(e.graph.selectedIds(), pasted);

    const int newTransform = e.typed(pasted, "transform");
    const int newSpectrum = e.typed(pasted, "spectrum");
    const int newSeparator = e.typed(pasted, "separator");
    QCOMPARE(e.sourceOf(newTransform, "visual"), newSpectrum);
    QCOMPARE(e.sourceOf(newSpectrum, "visual"), e.typed(pasted, "background"));
    QCOMPARE(e.sourceOf(newSpectrum, "audio"), newSeparator);

    const Drive *copy = e.graph.driveFor(newTransform, QStringLiteral("scale"));
    QVERIFY(copy);
    QCOMPARE(copy->sourceId(), newSeparator);
    QCOMPARE(copy->loudest(), 1.5);
    QCOMPARE(copy->quietAt(), 0.2);
    QCOMPARE(copy->riseMs(), 40.0);

    // The originals are as they were.
    QVERIFY(e.graph.removeNodes(pasted));
    QVERIFY(Snapshot::of(e.graph) == before);
}

void TestClipboard::aCopyHearsWhatTheOriginalHears()
{
    Editing e;
    QVERIFY(e.graph.addDrive(kSeparator, kSpectrum, QStringLiteral("posX")));
    QVERIFY(e.clipboard.copy({kSpectrum}));
    const int copy = e.clipboard.paste(0, 0).value(0);
    QCOMPARE(e.sourceOf(copy, "audio"), kSeparator);
    const Drive *drive = e.graph.driveFor(copy, QStringLiteral("posX"));
    QVERIFY(drive);
    QCOMPARE(drive->sourceId(), kSeparator);
}

void TestClipboard::aCopyIsNotPutOnTopOfAnything()
{
    Editing e;
    QCOMPARE(e.sourceOf(kSpectrum, "visual"), kBackground);
    QVERIFY(e.clipboard.copy({kSpectrum}));
    const int copy = e.clipboard.paste(0, 0).value(0);
    QCOMPARE(e.sourceOf(copy, "visual"), 0);
    // Nor is what was under or over the original moved.
    QCOMPARE(e.sourceOf(kSpectrum, "visual"), kBackground);
    QCOMPARE(e.sourceOf(kOutput, "visual"), kSpectrum);
}

void TestClipboard::aCopiedMaskKeepsItsMask()
{
    Editing e;
    const int text = e.graph.addNode(QStringLiteral("text"), 0, 0);
    const int mask = e.graph.addNode(QStringLiteral("mask"), 0, 0);
    QVERIFY(e.graph.link(kSpectrum, mask, QStringLiteral("visual")));
    QVERIFY(e.graph.link(text, mask, QStringLiteral("mask")));
    QVERIFY(e.clipboard.copy({mask}));
    const int copy = e.clipboard.paste(0, 0).value(0);
    QCOMPARE(e.sourceOf(copy, "mask"), text);
    QCOMPARE(e.sourceOf(copy, "visual"), 0);
}

void TestClipboard::aSourceDeletedSinceIsLeftOut()
{
    Editing e;
    QVERIFY(e.graph.addDrive(kSeparator, kSpectrum, QStringLiteral("posX")));
    QVERIFY(e.clipboard.copy({kSpectrum}));
    QVERIFY(e.graph.removeNode(kSeparator));
    // Not to be taken for the one that is gone.
    e.graph.addNode(QStringLiteral("separator"), 0, 0);
    const int copy = e.clipboard.paste(0, 0).value(0);
    QVERIFY(copy);
    QCOMPARE(e.sourceOf(copy, "audio"), 0);
    QVERIFY(!e.graph.driveFor(copy, QStringLiteral("posX")));
}

void TestClipboard::anotherProjectSharesOnlyItsTrack()
{
    Editing e;
    QVERIFY(e.graph.link(kAudio, kSpectrum, QStringLiteral("audio")));
    QVERIFY(e.graph.addDrive(kSeparator, kSpectrum, QStringLiteral("posX")));
    QVERIFY(e.graph.addDrive(kAudio, kSpectrum, QStringLiteral("posY")));
    QVERIFY(e.clipboard.copy({kSpectrum}));

    // In another Krave, where the track is 4 and there is a separator that is 3 as well. The
    // copied spectrum was 5, which here is something else again.
    Editing other;
    QVector<Node *> nodes;
    for (const auto &[type, id] : {std::pair("output", 1), std::pair("text", 2),
                                   std::pair("separator", 3), std::pair("audio", 4),
                                   std::pair("text", 5)})
        nodes << NodeGraph::createNode(QString::fromLatin1(type), id);
    other.graph.resetNodes(nodes, {});
    QVERIFY(other.clipboard.hasNodes());
    const int copy = other.clipboard.paste(0, 0).value(0);
    QVERIFY(copy > 5);
    QCOMPARE(other.sourceOf(copy, "audio"), 4);
    QCOMPARE(other.graph.driveFor(copy, QStringLiteral("posY"))->sourceId(), 4);
    QVERIFY(!other.graph.driveFor(copy, QStringLiteral("posX")));

    // The same goes for another project in this one.
    e.project.newProject();
    const int here = e.clipboard.paste(0, 0).value(0);
    QCOMPARE(e.sourceOf(here, "audio"), kAudio);
    QVERIFY(!e.graph.driveFor(here, QStringLiteral("posX")));
}

void TestClipboard::theOutputAndTheAudioNodeAreNotCopied()
{
    Editing e;
    QVERIFY(e.clipboard.copy({kBackground}));
    // Nothing to copy, so what was copied before is still there.
    QVERIFY(!e.clipboard.copy({kOutput, kAudio}));
    QVERIFY(!e.clipboard.copy({}));
    QCOMPARE(e.clipboard.places().size(), 1);

    e.graph.selectAll();
    QVERIFY(e.clipboard.copy(e.graph.selectedIds()));
    const QList<int> pasted = e.clipboard.paste(0, 0);
    QCOMPARE(pasted.size(), 3);
    QCOMPARE(e.sourceOf(e.typed(pasted, "separator"), "audio"), kAudio);
}

void TestClipboard::whatIsCopiedIsWhatWasThereThen()
{
    Editing e;
    Node *background = e.graph.nodeById(kBackground);
    background->setProperty("name", QStringLiteral("then"));
    QVERIFY(e.clipboard.copy({kBackground}));
    background->setProperty("name", QStringLiteral("now"));
    QVERIFY(e.graph.removeNode(kBackground));

    // And as many times as somebody likes.
    for (int i = 0; i < 2; ++i) {
        const int copy = e.clipboard.paste(0, 0).value(0);
        QCOMPARE(e.graph.nodeById(copy)->name(), QStringLiteral("then"));
    }
    QCOMPARE(e.graph.count(), 6);
}

void TestClipboard::aPasteIsOneChangeAndOneUndo()
{
    Editing e;
    QVERIFY(e.graph.addDrive(kSeparator, kSpectrum, QStringLiteral("posX")));
    QCoreApplication::processEvents();
    const Snapshot before = Snapshot::of(e.graph);
    QSignalSpy topology(&e.graph, &NodeGraph::topologyChanged);
    QSignalSpy drives(&e.graph, &NodeGraph::drivesChanged);
    QSignalSpy edits(&e.graph, &NodeGraph::graphChanged);

    // Looking is no edit, and neither is copying.
    QVERIFY(e.clipboard.copy({kSeparator, kBackground, kSpectrum}));
    e.clipboard.places();
    QCOMPARE(edits.count(), 0);

    e.clipboard.paste(10, 10);
    QCOMPARE(topology.count(), 1);
    QCOMPARE(drives.count(), 1);
    QCOMPARE(edits.count(), 1);
    QCoreApplication::processEvents();
    const Snapshot after = Snapshot::of(e.graph);

    e.history.undo();
    QVERIFY(Snapshot::of(e.graph) == before);
    e.history.redo();
    QVERIFY(Snapshot::of(e.graph) == after);
}

void TestClipboard::otherThingsOnTheClipboardAreNoNodes()
{
    Editing e;
    QSignalSpy changed(&e.clipboard, &NodeClipboard::hasNodesChanged);
    QVERIFY(!e.clipboard.hasNodes());
    QVERIFY(e.clipboard.copy({kBackground}));
    QVERIFY(e.clipboard.hasNodes());
    // A text field is not to be offered them.
    QVERIFY(!QGuiApplication::clipboard()->mimeData()->hasText());

    QGuiApplication::clipboard()->setText(QStringLiteral("a line of lyrics"));
    QVERIFY(!e.clipboard.hasNodes());
    QCOMPARE(changed.count(), 2);
    QVERIFY(e.clipboard.places().isEmpty());
    QVERIFY(e.clipboard.paste(0, 0).isEmpty());

    // From a Krave that is newer than this one, or broken.
    for (const char *contents : {"{\"version\":99,\"nodes\":[{\"id\":1,\"type\":\"text\"}]}",
                                 "{\"version\":4,\"nodes\":[{\"id\":1,\"type\":\"output\"}, 7]}",
                                 "not even that"}) {
        auto *data = new QMimeData;
        data->setData(QStringLiteral("application/x-krave-nodes+json"), contents);
        QGuiApplication::clipboard()->setMimeData(data);
        QVERIFY2(e.clipboard.paste(0, 0).isEmpty(), contents);
    }
    QCOMPARE(e.graph.count(), 5);
}

QTEST_MAIN(TestClipboard)

#include "tst_clipboard.moc"
