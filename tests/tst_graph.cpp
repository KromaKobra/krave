#include "DriveRunner.h"
#include "NodeGraph.h"
#include "NodePorts.h"
#include "TextEffects.h"
#include "Wiggle.h"

#include <QMetaProperty>
#include <QSet>
#include <QSignalSpy>
#include <QTest>

#include <memory>

using namespace mv;

namespace {

/// A valid but otherwise empty graph: just the two essential nodes.
///
/// A default-constructed NodeGraph has no Output at all, which is a state no
/// public path in the app produces -- newProject and load both make one. Tests
/// that want a bare canvas to build on start here rather than from nothing.
void minimalGraph(NodeGraph &graph)
{
    graph.resetNodes({NodeGraph::createNode(QStringLiteral("output"), 1),
                      NodeGraph::createNode(QStringLiteral("audio"), 2)},
                     {});
}

} // namespace

/// Topology: the port table, link validation, the flatten.
///
/// A separate binary from tst_project on purpose: a broken flatten and a broken
/// round-trip are different failures and should be reported as such.
class TestGraph : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    // ---- the port table
    void portTableCoversEveryNodeType();
    void portTableInvariantsHold();
    void maskInputsAcceptVisualOutputs();
    void onlyDataDependenciesAreRequired();
    void portKindNamesRoundTrip();

    // ---- the graph
    void defaultProjectHasExactlyOneOutputAndOneAudio();
    void essentialNodesCannotBeCreatedOrRemoved();
    void mismatchedTypesCannotConnect();
    void oneOutputFeedsManyInputs();
    void connectingAnOccupiedInputReplacesTheEdge();
    void cyclesAreRejected();
    void flattenSurvivesACycleBuiltByHand();
    void deletingANodeBreaksItsConnections();
    void deletingSeveralIsOneChange();
    void theSelectionIsASet();
    void renderListIgnoresPropertyChanges();
    void renderListSkipsUnreachableNodes();
    void renderListDrawsASharedSubgraphTwice();
    void mergeDrawsItsBackgroundArmFirst();
    void aNodeStandsForWhatFeedsIntoIt();
    void aDrawingNodeStandsForItselfAlone();
    void aNodeDrawnTwiceHasTwoRows();
    void aSeparatorStandsForWhatItMoves();
    void anInsertedMergeChangesPathsWithoutAReset();
    void whatIsNotConnectedIsInTheLooseList();
    void aCycleThroughAMergesSecondInputIsRefused();
    void transformsAccumulateOutermostFirst();
    void blursAccumulateOutermostFirst();
    void whatAMaskCutsWithIsNotDrawn();
    void aMaskKnowsWhichTransformsItIsUnder();
    void aMaskCanBeCutOutByAMask();
    void organizingNodesNeverAppearInTheRenderList();
    void nodeIdsAreNotReusedAfterDeletion();
    void unconnectedSeparatorsAreNotAnalyzed();
    void replacingTheNodesNeverExposesADeadOne();
    void defaultValuesComeFromAFreshNode();
    void chainedSeparatorsBothResolveToTheSameAudioRoot();

    // ---- live values
    void onlyThePictureCanBeDriven();
    void aLiveValueFollowsItsSettingUntilDriven();
    void aLiveValueIsNotAnEdit();
    void aWiggleDependsOnTheTimeAlone();
    void aWiggleIsSmoothAndStaysWithinItsAmount();
    void aWiggleIsNotAnEdit();
    void particlesGoByTheTimeAlone();
    void aTearDependsOnTheTimeAlone();
    void aShareOfTheMomentsGlitches();
    void aStreakCrossesAndWaits();
    void textEffectsAreNotAnEdit();

    // ---- drives
    void aNewDriveMovesNothing();
    void audioSettingsCannotBeDriven();
    void aSettingHasOneDrive();
    void deletingEitherEndRemovesTheDrive();
    void renamingASourceKeepsItsDrives();
    void drivesAreNotTopology();
    void driveLinesJoinPairsOfNodes();
    void aVolumeRangeMapsToAnAmount();
    void aRangeWithNoWidthIsASwitch();

    // ---- running them
    void levelIsTheAverageOfTheBandsThatMeanSomething();
    void aDriveMovesItsSettingBetweenItsEnds();
    void anUnwiredSourceIsSilent();
    void driveSmoothingIsFrameRateIndependent();
    void aNegativeTimeIsInstant();
    void resettingDropsWhatWasBuiltUp();
    void aHeldRunStaysWhereItWas();
    void editsToALinkShowWhileHeld();
};

// ------------------------------------------------------------- the port table

void TestGraph::portTableCoversEveryNodeType()
{
    const QVector<NodeTypeSpec> &all = allNodeTypes();
    QVERIFY(!all.isEmpty());

    // Every type the table lists is findable by id, and no id appears twice --
    // nodeTypeSpec() returns the first match, so a duplicate would shadow.
    QSet<QString> seen;
    for (const NodeTypeSpec &spec : all) {
        QVERIFY2(!seen.contains(spec.typeId), qPrintable(spec.typeId));
        seen.insert(spec.typeId);

        const NodeTypeSpec *found = nodeTypeSpec(spec.typeId);
        QVERIFY2(found, qPrintable(spec.typeId));
        QCOMPARE(found->typeId, spec.typeId);

        // And the factory knows how to build it. Without this, a type could sit in
        // the add menu and silently fail to appear when clicked.
        Node *node = NodeGraph::createNode(spec.typeId);
        QVERIFY2(node, qPrintable(spec.typeId));
        QCOMPARE(node->typeId(), spec.typeId);
        QCOMPARE(node->inputCount(), spec.inputs.size());
        delete node;
    }

    // The set the graph is built around. Spelt out rather than derived, so
    // adding or dropping a type is a deliberate edit to this list.
    const QSet<QString> expected = {
        QStringLiteral("output"),    QStringLiteral("audio"),
        QStringLiteral("separator"), QStringLiteral("background"),
        QStringLiteral("spectrum"),  QStringLiteral("text"),
        QStringLiteral("image"),     QStringLiteral("merge"),
        QStringLiteral("transform"), QStringLiteral("blur"),
        QStringLiteral("lyrics"),    QStringLiteral("particles"),
        QStringLiteral("mask"),
    };
    QCOMPARE(seen, expected);

    // Exactly two types are essential, and neither may be created or deleted.
    QStringList essential;
    for (const NodeTypeSpec &spec : all) {
        if (spec.essential)
            essential.append(spec.typeId);
    }
    QCOMPARE(essential, QStringList({QStringLiteral("output"), QStringLiteral("audio")}));

    // createNode refuses a type it has never heard of rather than substituting one.
    QTest::ignoreMessage(QtWarningMsg, "mv: no node type spec for 'hologram'");
    QVERIFY(!nodeTypeSpec(QStringLiteral("hologram")));
    QVERIFY(!NodeGraph::createNode(QStringLiteral("hologram")));
}

void TestGraph::portTableInvariantsHold()
{
    for (const NodeTypeSpec &spec : allNodeTypes()) {
        QSet<QString> names;
        for (const PortSpec &port : spec.inputs) {
            const QByteArray where = (spec.typeId + QLatin1Char('.') + port.name).toUtf8();

            // Port names are serialized, so they must be non-empty and unique
            // within a node -- a connection is keyed by (toId, portName).
            QVERIFY2(!port.name.isEmpty(), qPrintable(spec.typeId));
            QVERIFY2(!names.contains(port.name), where.constData());
            names.insert(port.name);

            // An input that accepts nothing can never be connected.
            QVERIFY2(!port.accepts.isEmpty(), where.constData());

            // An audio edge selects a source; it never contributes pixels.
            if (port.kind == PortKind::Audio) {
                QVERIFY2(!port.stacked, where.constData());
                // And a node with no audio has nothing to work with at all, so
                // every audio input is a real dependency rather than an option.
                QVERIFY2(port.required, where.constData());
            }
        }

        // Output is the root of the render and so has nothing downstream of it;
        // everything else produces something or it could not be wired in.
        if (spec.typeId == QLatin1String("output"))
            QVERIFY(!spec.hasOutput);
        else
            QVERIFY2(spec.hasOutput, qPrintable(spec.typeId));

        // A node that draws must be able to sit in a visual chain.
        if (spec.visual)
            QCOMPARE(spec.outputKind, PortKind::Visual);
    }
}

void TestGraph::maskInputsAcceptVisualOutputs()
{
    // The rule "blue accepts purple": a mask is a Visual image sampled as a
    // matte, so it must accept Visual outputs and must NOT join the draw list --
    // a stacked mask would be composited underneath its owner as well as sampled
    // by it.
    int maskPorts = 0;
    for (const NodeTypeSpec &spec : allNodeTypes()) {
        for (const PortSpec &port : spec.inputs) {
            if (port.kind != PortKind::Mask)
                continue;
            ++maskPorts;
            QVERIFY(port.accepts.contains(PortKind::Visual));
            QVERIFY(!port.stacked);
        }
    }
    QVERIFY(maskPorts > 0);
}

void TestGraph::onlyDataDependenciesAreRequired()
{
    // The editor draws a warning ring on an unconnected REQUIRED input, so getting
    // this wrong either hides a real problem or covers every ordinary graph in
    // false alarms and teaches people to ignore the marker.
    //
    // The rule: an input is required when the node produces nothing without it. A
    // spectrum with nothing on its visual input is just the bottom of the chain.
    const auto requiredPorts = [](const QString &typeId) {
        QStringList names;
        const NodeTypeSpec *spec = nodeTypeSpec(typeId);
        for (const PortSpec &port : spec->inputs) {
            if (port.required)
                names.append(port.name);
        }
        return names;
    };

    // Nothing reaches the Output's input and nothing renders at all.
    QCOMPARE(requiredPorts(QStringLiteral("output")), QStringList{QStringLiteral("visual")});
    // No audio, no bands.
    QCOMPARE(requiredPorts(QStringLiteral("separator")), QStringList{QStringLiteral("audio")});
    // A spectrum needs its audio but NOT something behind it.
    QCOMPARE(requiredPorts(QStringLiteral("spectrum")), QStringList{QStringLiteral("audio")});
    // Text over nothing is a perfectly ordinary title card.
    QCOMPARE(requiredPorts(QStringLiteral("text")), QStringList());
    // A half-wired merge is a pass-through, not a mistake -- flagging it would
    // mean a warning ring on every merge the moment it is dropped on the canvas.
    QCOMPARE(requiredPorts(QStringLiteral("merge")), QStringList());
    // And a transform over nothing simply transforms nothing.
    QCOMPARE(requiredPorts(QStringLiteral("transform")), QStringList());
    // The image has no inputs at all; stacking is Merge's job.
    QCOMPARE(requiredPorts(QStringLiteral("image")), QStringList());
    // A mask over nothing cuts nothing out, like a transform. Without the mask it does nothing.
    QCOMPARE(requiredPorts(QStringLiteral("mask")), QStringList{QStringLiteral("mask")});
}

void TestGraph::portKindNamesRoundTrip()
{
    // These strings are the on-disk `kind` and what Theme.portColor() switches
    // on, so the mapping has to be total and stable in both directions.
    for (PortKind kind : {PortKind::Visual, PortKind::Audio, PortKind::Mask}) {
        const QString name = portKindName(kind);
        QVERIFY(!name.isEmpty());
        QCOMPARE(portKindFromName(name), kind);
    }

    QCOMPARE(portKindName(PortKind::Visual), QStringLiteral("visual"));
    QCOMPARE(portKindName(PortKind::Audio), QStringLiteral("audio"));
    QCOMPARE(portKindName(PortKind::Mask), QStringLiteral("mask"));

    // An unknown name falls back to Visual rather than asserting: a hand-edited
    // file should lose one edge at most, not fail to load.
    QCOMPARE(portKindFromName(QStringLiteral("nonsense")), PortKind::Visual);
}

// -------------------------------------------------------------------- the graph

void TestGraph::defaultProjectHasExactlyOneOutputAndOneAudio()
{
    NodeGraph graph;
    graph.loadDefaults();

    int outputs = 0;
    int audios = 0;
    for (Node *node : graph.nodes()) {
        if (node->typeId() == QLatin1String("output"))
            ++outputs;
        if (node->typeId() == QLatin1String("audio"))
            ++audios;
    }
    QCOMPARE(outputs, 1);
    QCOMPARE(audios, 1);

    // And it is a working project out of the box: a user should see bars move
    // without having to discover that an analyser is needed first.
    QCOMPARE(graph.renderList()->nodes().size(), 2);
    QCOMPARE(graph.liveAudioSources().size(), 2);
    SpectrumNode *spectrum = graph.spectrumNodes().first();
    QVERIFY(spectrum->sourceId(QStringLiteral("audio")) != 0);
    QVERIFY(spectrum->sourceId(QStringLiteral("visual")) != 0);
}

void TestGraph::essentialNodesCannotBeCreatedOrRemoved()
{
    NodeGraph graph;
    graph.loadDefaults();
    const int before = graph.count();

    QTest::ignoreMessage(QtWarningMsg,
                         "mv: output is an essential node type and cannot be added");
    QCOMPARE(graph.addNode(QStringLiteral("output"), 0, 0), 0);
    QTest::ignoreMessage(QtWarningMsg,
                         "mv: audio is an essential node type and cannot be added");
    QCOMPARE(graph.addNode(QStringLiteral("audio"), 0, 0), 0);
    QCOMPARE(graph.count(), before);

    const int outputId = graph.outputNode()->nodeId();
    const int audioId = graph.audioNode()->nodeId();
    QVERIFY(!graph.canRemove(outputId));
    QVERIFY(!graph.canRemove(audioId));
    QVERIFY(!graph.removeNode(outputId));
    QVERIFY(!graph.removeNode(audioId));
    QCOMPARE(graph.count(), before);

    // Nor do they appear in what the add menu is allowed to offer.
    const QVariantList creatable = graph.creatableTypes();
    QVERIFY(!creatable.contains(QVariant(QStringLiteral("output"))));
    QVERIFY(!creatable.contains(QVariant(QStringLiteral("audio"))));
    QVERIFY(creatable.contains(QVariant(QStringLiteral("spectrum"))));

    // A non-essential node still goes.
    const int text = graph.addNode(QStringLiteral("text"), 0, 0);
    QVERIFY(graph.canRemove(text));
    QVERIFY(graph.removeNode(text));
    QCOMPARE(graph.count(), before);

    // And a node that does not exist is not removable either.
    QVERIFY(!graph.canRemove(0));
    QVERIFY(!graph.canRemove(9999));
}

void TestGraph::mismatchedTypesCannotConnect()
{
    NodeGraph graph;
    graph.loadDefaults();

    const int audio = graph.audioNode()->nodeId();
    const int spectrum = graph.spectrumNodes().first()->nodeId();
    const int background = graph.addNode(QStringLiteral("background"), 0, 0);

    // An audio output into a visual input, and a visual output into an audio
    // input. canLink and link must agree: the QML side runs canLink for the hover
    // preview, and if the two ever disagreed a drop would look legal and fail.
    for (const auto &bad : QVector<QPair<QPair<int, int>, QString>>{
             {{audio, spectrum}, QStringLiteral("visual")},
             {{background, spectrum}, QStringLiteral("audio")},
         }) {
        QVERIFY(!graph.canLink(bad.first.first, bad.first.second, bad.second));
        QVERIFY(!graph.link(bad.first.first, bad.first.second, bad.second));
        QCOMPARE(graph.nodeById(bad.first.second)->sourceId(bad.second) == bad.first.first,
                 false);
    }

    // A port that does not exist on the target.
    QVERIFY(!graph.canLink(background, spectrum, QStringLiteral("mask")));
    // The Output has no output of its own, so nothing can be driven from it.
    QVERIFY(!graph.canLink(graph.outputNode()->nodeId(), spectrum, QStringLiteral("visual")));
    // And nothing connects to itself.
    QVERIFY(!graph.canLink(background, background, QStringLiteral("visual")));

    // The matching cases still work, so the test is not just rejecting everything.
    QVERIFY(graph.canLink(background, spectrum, QStringLiteral("visual")));
}

void TestGraph::oneOutputFeedsManyInputs()
{
    NodeGraph graph;
    graph.loadDefaults();

    auto *separator = qobject_cast<AudioSourceNode *>(
        graph.spectrumNodes().first()->input(QStringLiteral("audio")));
    QVERIFY(separator);

    // Three spectrum nodes on one separator: one FFT, three things drawing it.
    // The relationship a flat stack had no way to express.
    QVector<int> spectra{graph.spectrumNodes().first()->nodeId()};
    for (int i = 0; i < 2; ++i) {
        const int id = graph.addNode(QStringLiteral("spectrum"), 0, 0);
        QVERIFY(graph.link(separator->nodeId(), id, QStringLiteral("audio")));
        spectra.append(id);
    }

    for (int id : spectra)
        QCOMPARE(graph.nodeById(id)->sourceId(QStringLiteral("audio")), separator->nodeId());

    // The cost is still one analysis per source, not one per consumer.
    QCOMPARE(graph.liveAudioSources().size(), 2);
}

void TestGraph::connectingAnOccupiedInputReplacesTheEdge()
{
    NodeGraph graph;
    graph.loadDefaults();

    const int spectrum = graph.spectrumNodes().first()->nodeId();
    const int firstSource = graph.nodeById(spectrum)->sourceId(QStringLiteral("visual"));
    QVERIFY(firstSource != 0);

    const int text = graph.addNode(QStringLiteral("text"), 0, 0);
    QVERIFY(graph.link(text, spectrum, QStringLiteral("visual")));

    // Replaced, not added: an input is one slot, so there is nowhere for a second
    // source to go even if something tried.
    QCOMPARE(graph.nodeById(spectrum)->sourceId(QStringLiteral("visual")), text);

    int incoming = 0;
    for (int port = 0; port < graph.nodeById(spectrum)->inputCount(); ++port) {
        if (graph.nodeById(spectrum)->input(port))
            ++incoming;
    }
    QCOMPARE(incoming, 2); // one visual, one audio

    graph.unlink(spectrum, QStringLiteral("visual"));
    QCOMPARE(graph.nodeById(spectrum)->sourceId(QStringLiteral("visual")), 0);
}

void TestGraph::cyclesAreRejected()
{
    NodeGraph graph;
    graph.loadDefaults();

    // Two-node visual loop.
    const int a = graph.addNode(QStringLiteral("text"), 0, 0);
    const int b = graph.addNode(QStringLiteral("text"), 0, 0);
    QVERIFY(graph.link(a, b, QStringLiteral("visual")));
    QVERIFY(!graph.canLink(b, a, QStringLiteral("visual")));
    QVERIFY(!graph.link(b, a, QStringLiteral("visual")));

    // Three-node visual loop: the walk has to go more than one hop.
    const int c = graph.addNode(QStringLiteral("text"), 0, 0);
    QVERIFY(graph.link(b, c, QStringLiteral("visual")));
    QVERIFY(!graph.canLink(c, a, QStringLiteral("visual")));

    // An AUDIO loop, which is the one that is easy to forget: a
    // separator -> separator -> separator cycle hangs audioRoot() exactly as
    // readily as a visual cycle hangs the flatten, so canLink walks every input
    // port rather than only the stacked ones.
    const int s1 = graph.addNode(QStringLiteral("separator"), 0, 0);
    const int s2 = graph.addNode(QStringLiteral("separator"), 0, 0);
    const int s3 = graph.addNode(QStringLiteral("separator"), 0, 0);
    QVERIFY(graph.link(s1, s2, QStringLiteral("audio")));
    QVERIFY(graph.link(s2, s3, QStringLiteral("audio")));
    QVERIFY(!graph.canLink(s3, s1, QStringLiteral("audio")));
    QVERIFY(!graph.canLink(s2, s1, QStringLiteral("audio")));

    // A cycle that would close through a MIXED chain -- spectrum's visual input
    // downstream, its audio input upstream -- is caught too.
    const int spectrum = graph.spectrumNodes().first()->nodeId();
    QVERIFY(graph.link(s3, spectrum, QStringLiteral("audio")));
    QVERIFY(!graph.canLink(spectrum, s1, QStringLiteral("audio")));
}

void TestGraph::flattenSurvivesACycleBuiltByHand()
{
    // canLink is not allowed to be the only guard. It currently makes a cycle
    // unreachable through every public path -- including a corrupt file, because
    // resetNodes applies the edge list through canLink one edge at a time -- but
    // unguarded recursion on A->B->A is a hard crash rather than a bad picture, and
    // "unreachable today" is a weak thing to stake a crash on.
    //
    // m_inputs is private to NodeGraph, so a real loop cannot be built from here.
    // Instead flatten is entered with its path set already containing the node,
    // which is EXACTLY the state the recursion reaches on the second visit to a
    // node in a cycle -- the same branch, reached the same way.
    NodeGraph graph;
    minimalGraph(graph);
    const int a = graph.addNode(QStringLiteral("text"), 0, 0);
    const int b = graph.addNode(QStringLiteral("text"), 0, 0);
    QVERIFY(graph.link(a, b, QStringLiteral("visual")));
    QVERIFY(graph.link(b, graph.outputNode()->nodeId(), QStringLiteral("visual")));
    QVERIFY(!graph.link(b, a, QStringLiteral("visual"))); // refused, as it must be

    Node *nodeA = graph.nodeById(a);
    Node *nodeB = graph.nodeById(b);

    // The sane case first, so the guard below is not passing for the wrong reason.
    QVector<RenderList::Entry> out;
    QVector<const Node *> onPath;
    QVector<Node *> stack;
    QVector<Node *> effects;
    RenderList::flatten(nodeB, out, onPath, stack, effects);
    QCOMPARE(out.size(), 2);
    QVERIFY(onPath.isEmpty()); // the walk leaves the path set as it found it
    QVERIFY(stack.isEmpty()); // and leaves the transform stack as it found it too
    QVERIFY(effects.isEmpty()); // and the effect stack likewise

    // Re-entered on the path: terminate, warn, contribute nothing.
    QVector<RenderList::Entry> again;
    QVector<const Node *> reentered{nodeA};
    QVector<Node *> againStack;
    QVector<Node *> againEffects;
    QTest::ignoreMessage(QtWarningMsg,
                         qPrintable(QStringLiteral("mv: cycle in the visual chain at node %1")
                                        .arg(a)));
    RenderList::flatten(nodeA, again, reentered, againStack, againEffects);
    QVERIFY(again.isEmpty());

    // rebuild() over the real graph terminates and produces the chain.
    graph.renderList()->rebuild();
    QCOMPARE(graph.renderList()->nodes().size(), 2);
}

void TestGraph::deletingSeveralIsOneChange()
{
    NodeGraph graph;
    graph.loadDefaults(); // 1 output, 2 audio, 3 separator, 4 background, 5 spectrum
    const int transform = graph.addNode(QStringLiteral("transform"), 0, 0);
    QVERIFY(graph.addDrive(3, transform, QStringLiteral("scale")));
    graph.setSelectedIds({4, 1, transform, 3});

    QSignalSpy topology(&graph, &NodeGraph::topologyChanged);
    QSignalSpy count(&graph, &NodeGraph::countChanged);
    QSignalSpy drives(&graph, &NodeGraph::drivesChanged);
    QSignalSpy selection(&graph, &NodeGraph::selectionChanged);
    // The Output is among them, as it is after Select all, and stays.
    QVERIFY(graph.removeNodes(graph.selectedIds()));
    QCOMPARE(topology.size(), 1);
    QCOMPARE(count.size(), 1);
    QCOMPARE(drives.size(), 1);
    // Not once per node: with one left for a moment, its settings would flash up.
    QCOMPARE(selection.size(), 1);
    QCOMPARE(graph.count(), 3);
    QCOMPARE(graph.selectedIds(), QList<int>{1});
    QVERIFY(graph.drives().isEmpty());
    QCOMPARE(graph.nodeById(5)->sourceId(QStringLiteral("visual")), 0);
    QCOMPARE(graph.nodeById(5)->sourceId(QStringLiteral("audio")), 0);

    // Nothing in it that can go is nothing done, and not an edit.
    QSignalSpy edits(&graph, &NodeGraph::graphChanged);
    QVERIFY(!graph.removeNodes({1, 2, 99}));
    QCOMPARE(edits.size(), 0);
}

void TestGraph::theSelectionIsASet()
{
    NodeGraph graph;
    graph.loadDefaults();
    QSignalSpy changed(&graph, &NodeGraph::selectionChanged);
    QSignalSpy edits(&graph, &NodeGraph::graphChanged);

    graph.setSelectedIds({4, 99, 5, 4, 0});
    QCOMPARE(graph.selectedIds(), QList<int>({4, 5}));
    QCOMPARE(changed.size(), 1);
    graph.setSelectedIds({5, 4}); // the same ones
    QCOMPARE(changed.size(), 1);

    // "The selected node" is the one there is, so with two there is none. Whatever edits it
    // would otherwise be editing one of several, and not say which.
    QCOMPARE(graph.selectedNodeId(), 0);
    QVERIFY(!graph.selectedNode());
    graph.toggleSelected(4);
    QCOMPARE(graph.selectedNodeId(), 5);
    QCOMPARE(graph.selectedNode(), graph.nodeById(5));
    graph.toggleSelected(3);
    QCOMPARE(graph.selectedIds(), QList<int>({5, 3}));

    graph.setSelectedNodeId(4);
    QCOMPARE(graph.selectedIds(), QList<int>{4});
    graph.selectAll();
    QCOMPARE(graph.selectedIds().size(), graph.count());
    graph.setSelectedNodeId(0);
    QVERIFY(graph.selectedIds().isEmpty());

    // None of it is an edit.
    QCOMPARE(edits.size(), 0);
}

void TestGraph::deletingANodeBreaksItsConnections()
{
    NodeGraph graph;
    graph.loadDefaults();

    // background -> victim -> spectrum -> output, then delete the middle.
    const int spectrum = graph.spectrumNodes().first()->nodeId();
    const int background = graph.nodeById(spectrum)->sourceId(QStringLiteral("visual"));
    const int victim = graph.addNode(QStringLiteral("text"), 0, 0);
    QVERIFY(graph.link(background, victim, QStringLiteral("visual")));
    QVERIFY(graph.link(victim, spectrum, QStringLiteral("visual")));
    QCOMPARE(graph.renderList()->nodes().size(), 3);

    QVERIFY(graph.removeNode(victim));

    // The downstream input is null, not dangling.
    QCOMPARE(graph.nodeById(spectrum)->sourceId(QStringLiteral("visual")), 0);
    QVERIFY(!graph.nodeById(victim));

    // And the render list shrank rather than holding a pointer to a dead node.
    const QVector<VisualNode *> drawn = graph.renderList()->nodes();
    QCOMPARE(drawn.size(), 1);
    QCOMPARE(drawn.first()->nodeId(), spectrum);

    // Deleting the selection clears it rather than leaving it pointing at nothing.
    const int another = graph.addNode(QStringLiteral("text"), 0, 0);
    graph.setSelectedNodeId(another);
    QCOMPARE(graph.selectedNodeId(), another);
    QVERIFY(graph.removeNode(another));
    QCOMPARE(graph.selectedNodeId(), 0);
    QVERIFY(!graph.selectedNode());
}

void TestGraph::renderListIgnoresPropertyChanges()
{
    // This is what protects the drag path. Dragging a node writes graphX at 60 Hz;
    // if that reached the render list it would beginResetModel the canvas model
    // every frame of every drag, and the preview would strobe.
    NodeGraph graph;
    graph.loadDefaults();

    SpectrumNode *spectrum = graph.spectrumNodes().first();
    QSignalSpy topology(&graph, &NodeGraph::topologyChanged);
    QSignalSpy document(&graph, &NodeGraph::graphChanged);

    spectrum->setProperty("colorA", QColor(QStringLiteral("#123456")));
    spectrum->setProperty("graphX", 512.0);
    spectrum->setProperty("graphY", 256.0);
    spectrum->setName(QStringLiteral("Renamed"));

    QCOMPARE(topology.count(), 0);
    // But they ARE edits: moving a node dirties the document.
    QVERIFY(document.count() >= 4);

    // Adding an unrelated node off to the side changes the topology but not the
    // draw order, so the canvas model must not churn either.
    const QVector<VisualNode *> before = graph.renderList()->nodes();
    QSignalSpy reset(graph.renderList(), &QAbstractItemModel::modelReset);
    const int stray = graph.addNode(QStringLiteral("separator"), 0, 0);
    QVERIFY(stray > 0);
    QCOMPARE(topology.count(), 1);
    QCOMPARE(graph.renderList()->nodes(), before);
    QCOMPARE(reset.count(), 0);
}

void TestGraph::renderListSkipsUnreachableNodes()
{
    NodeGraph graph;
    graph.loadDefaults();
    const int reachable = graph.renderList()->nodes().size();
    QVERIFY(reachable > 0);

    // A visual node wired to nothing downstream is not part of the render.
    const int orphan = graph.addNode(QStringLiteral("text"), 0, 0);
    QVERIFY(orphan > 0);
    QCOMPARE(graph.renderList()->nodes().size(), reachable);

    // Unplugging the Output empties the list entirely.
    graph.unlink(graph.outputNode()->nodeId(), QStringLiteral("visual"));
    QVERIFY(graph.renderList()->nodes().isEmpty());

    // Plugging the orphan in puts exactly it there.
    QVERIFY(graph.link(orphan, graph.outputNode()->nodeId(), QStringLiteral("visual")));
    QCOMPARE(graph.renderList()->nodes().size(), 1);
    QCOMPARE(graph.renderList()->nodes().first()->nodeId(), orphan);
}

void TestGraph::renderListDrawsASharedSubgraphTwice()
{
    // `onPath` is a PATH set, not a global visited set, so it breaks cycles
    // without deduplicating legitimate reuse -- a subgraph reached by two stacked
    // inputs is meant to be drawn once per path.
    NodeGraph graph;
    minimalGraph(graph);

    const int background = graph.addNode(QStringLiteral("background"), 0, 0);
    const int merge = graph.addNode(QStringLiteral("merge"), 0, 0);
    QVERIFY(background > 0 && merge > 0);

    // One node into BOTH of the merge's inputs: a diamond, not a cycle.
    QVERIFY(graph.link(background, merge, QStringLiteral("background")));
    QVERIFY(graph.link(background, merge, QStringLiteral("foreground")));
    QVERIFY(graph.link(merge, graph.outputNode()->nodeId(), QStringLiteral("visual")));

    const QVector<VisualNode *> drawn = graph.renderList()->nodes();
    QCOMPARE(drawn.size(), 2);
    QCOMPARE(drawn.at(0)->nodeId(), background);
    QCOMPARE(drawn.at(1)->nodeId(), background);
}

void TestGraph::mergeDrawsItsBackgroundArmFirst()
{
    // Port index IS compositing order, and `background` is index 0. This is the
    // whole of Merge's behaviour -- there is no code on the class at all.
    NodeGraph graph;
    minimalGraph(graph);

    const int back = graph.addNode(QStringLiteral("background"), 0, 0);
    const int front = graph.addNode(QStringLiteral("text"), 0, 0);
    const int merge = graph.addNode(QStringLiteral("merge"), 0, 0);
    QVERIFY(back > 0 && front > 0 && merge > 0);

    QVERIFY(graph.link(back, merge, QStringLiteral("background")));
    QVERIFY(graph.link(front, merge, QStringLiteral("foreground")));
    QVERIFY(graph.link(merge, graph.outputNode()->nodeId(), QStringLiteral("visual")));

    QVector<VisualNode *> drawn = graph.renderList()->nodes();
    QCOMPARE(drawn.size(), 2);
    QCOMPARE(drawn.at(0)->nodeId(), back);
    QCOMPARE(drawn.at(1)->nodeId(), front);

    // Swap the two edges and the order flips -- which is what makes the two
    // ports meaningfully different rather than just differently named.
    QVERIFY(graph.link(front, merge, QStringLiteral("background")));
    QVERIFY(graph.link(back, merge, QStringLiteral("foreground")));

    drawn = graph.renderList()->nodes();
    QCOMPARE(drawn.size(), 2);
    QCOMPARE(drawn.at(0)->nodeId(), front);
    QCOMPARE(drawn.at(1)->nodeId(), back);
}

void TestGraph::aNodeStandsForWhatFeedsIntoIt()
{
    NodeGraph graph;
    minimalGraph(graph);
    const int image = graph.addNode(QStringLiteral("image"), 0, 0);
    const int blur = graph.addNode(QStringLiteral("blur"), 0, 0);
    const int text = graph.addNode(QStringLiteral("text"), 0, 0);
    const int merge = graph.addNode(QStringLiteral("merge"), 0, 0);
    QVERIFY(graph.link(image, blur, QStringLiteral("visual")));
    QVERIFY(graph.link(blur, merge, QStringLiteral("background")));
    QVERIFY(graph.link(text, merge, QStringLiteral("foreground")));
    QVERIFY(graph.link(merge, 1, QStringLiteral("visual")));

    const RenderList *drawn = graph.renderList();
    QCOMPARE(drawn->rowCount(), 2);
    QCOMPARE(drawn->nodeAt(0), graph.nodeById(image));
    QCOMPARE(drawn->nodeAt(1), graph.nodeById(text));
    QCOMPARE(drawn->nodeAt(2), nullptr);

    QCOMPARE(drawn->rowsOf(image), QList<int>{0});
    QCOMPARE(drawn->rowsOf(blur), QList<int>{0});
    QCOMPARE(drawn->rowsOf(text), QList<int>{1});
    QCOMPARE(drawn->rowsOf(merge), (QList<int>{0, 1}));
    // The whole picture, and what all of it is made from.
    QCOMPARE(drawn->rowsOf(1), (QList<int>{0, 1}));
    QCOMPARE(drawn->rowsOf(2), (QList<int>{0, 1}));
    QCOMPARE(drawn->rowsOf(999), QList<int>());
}

void TestGraph::aDrawingNodeStandsForItselfAlone()
{
    // It draws over what comes in, which is not a part of it.
    NodeGraph graph;
    minimalGraph(graph);
    const int below = graph.addNode(QStringLiteral("background"), 0, 0);
    const int text = graph.addNode(QStringLiteral("text"), 0, 0);
    const int separator = graph.addNode(QStringLiteral("separator"), 0, 0);
    QVERIFY(graph.link(below, text, QStringLiteral("visual")));
    QVERIFY(graph.link(text, 1, QStringLiteral("visual")));

    QCOMPARE(graph.renderList()->rowsOf(below), QList<int>{0});
    QCOMPARE(graph.renderList()->rowsOf(text), QList<int>{1});
    QVERIFY(graph.addDrive(separator, text, QStringLiteral("posX")));
    QCOMPARE(graph.renderList()->rowsOf(separator), QList<int>{1});
}

void TestGraph::aNodeDrawnTwiceHasTwoRows()
{
    NodeGraph graph;
    minimalGraph(graph);
    const int text = graph.addNode(QStringLiteral("text"), 0, 0);
    const int blur = graph.addNode(QStringLiteral("blur"), 0, 0);
    const int merge = graph.addNode(QStringLiteral("merge"), 0, 0);
    QVERIFY(graph.link(text, blur, QStringLiteral("visual")));
    QVERIFY(graph.link(blur, merge, QStringLiteral("background")));
    QVERIFY(graph.link(text, merge, QStringLiteral("foreground")));
    QVERIFY(graph.link(merge, 1, QStringLiteral("visual")));

    QCOMPARE(graph.renderList()->rowsOf(text), (QList<int>{0, 1}));
    // The blur is only on the way to one of them.
    QCOMPARE(graph.renderList()->rowsOf(blur), QList<int>{0});
}

void TestGraph::aSeparatorStandsForWhatItMoves()
{
    NodeGraph graph;
    minimalGraph(graph);
    const int low = graph.addNode(QStringLiteral("separator"), 0, 0);
    const int lower = graph.addNode(QStringLiteral("separator"), 0, 0);
    const int high = graph.addNode(QStringLiteral("separator"), 0, 0);
    QVERIFY(graph.link(2, low, QStringLiteral("audio")));
    QVERIFY(graph.link(low, lower, QStringLiteral("audio")));
    QVERIFY(graph.link(2, high, QStringLiteral("audio")));

    // Bottom to top: one bar drawing per separator, then a text under a transform.
    const int text = graph.addNode(QStringLiteral("text"), 0, 0);
    const int transform = graph.addNode(QStringLiteral("transform"), 0, 0);
    QVERIFY(graph.link(text, transform, QStringLiteral("visual")));
    int below = transform;
    QList<int> spectrums;
    for (const int source : {high, lower, low}) {
        const int spectrum = graph.addNode(QStringLiteral("spectrum"), 0, 0);
        const int merge = graph.addNode(QStringLiteral("merge"), 0, 0);
        QVERIFY(graph.link(source, spectrum, QStringLiteral("audio")));
        QVERIFY(graph.link(spectrum, merge, QStringLiteral("background")));
        QVERIFY(graph.link(below, merge, QStringLiteral("foreground")));
        spectrums.prepend(spectrum);
        below = merge;
    }
    QVERIFY(graph.link(below, 1, QStringLiteral("visual")));

    const RenderList *drawn = graph.renderList();
    QCOMPARE(drawn->nodes().size(), 4);
    QCOMPARE(drawn->nodeAt(0), graph.nodeById(spectrums[0])); // low
    QCOMPARE(drawn->nodeAt(1), graph.nodeById(spectrums[1])); // lower
    QCOMPARE(drawn->nodeAt(2), graph.nodeById(spectrums[2])); // high

    QCOMPARE(drawn->rowsOf(low), (QList<int>{0, 1}));
    QCOMPARE(drawn->rowsOf(lower), QList<int>{1});
    QCOMPARE(drawn->rowsOf(high), QList<int>{2});

    // A link counts as well, on whatever is on the way to what is drawn. It moves no row, so
    // it has to say by itself that the answer is another one now.
    const int before = drawn->revision();
    QVERIFY(graph.addDrive(lower, transform, QStringLiteral("scale")));
    QVERIFY(drawn->revision() > before);
    QCOMPARE(drawn->rowsOf(lower), (QList<int>{1, 3}));
    QCOMPARE(drawn->rowsOf(low), (QList<int>{0, 1, 3}));
    QCOMPARE(drawn->rowsOf(high), QList<int>{2});
}

void TestGraph::anInsertedMergeChangesPathsWithoutAReset()
{
    NodeGraph graph;
    minimalGraph(graph);
    const int text = graph.addNode(QStringLiteral("text"), 0, 0);
    QVERIFY(graph.link(text, 1, QStringLiteral("visual")));

    RenderList *drawn = graph.renderList();
    const QSignalSpy resets(drawn, &QAbstractItemModel::modelReset);
    const QSignalSpy changes(drawn, &RenderList::revisionChanged);
    const int before = drawn->revision();

    const int merge = graph.addNode(QStringLiteral("merge"), 0, 0);
    QVERIFY(graph.link(text, merge, QStringLiteral("background")));
    QCOMPARE(changes.count(), 0);
    QVERIFY(graph.link(merge, 1, QStringLiteral("visual")));

    // The same text drawn the same way, so the canvas is left alone. What a node stands for
    // is not the same.
    QCOMPARE(resets.count(), 0);
    QCOMPARE(changes.count(), 1);
    QCOMPARE(drawn->revision(), before + 1);
    QCOMPARE(drawn->rowsOf(merge), QList<int>{0});
}

void TestGraph::whatIsNotConnectedIsInTheLooseList()
{
    NodeGraph graph;
    minimalGraph(graph);
    const int image = graph.addNode(QStringLiteral("image"), 0, 0);
    const int blur = graph.addNode(QStringLiteral("blur"), 0, 0);
    const int text = graph.addNode(QStringLiteral("text"), 0, 0);
    QVERIFY(graph.link(image, blur, QStringLiteral("visual")));
    QVERIFY(graph.link(text, 1, QStringLiteral("visual")));

    const RenderList *loose = graph.looseList();
    QCOMPARE(loose->rowCount(), 1);
    QCOMPARE(loose->nodeAt(0), graph.nodeById(image));
    // As it would be drawn, so under the blur that it does go into.
    QCOMPARE(loose->entries().first().effects, QVector<Node *>{graph.nodeById(blur)});
    QCOMPARE(loose->rowsOf(blur), QList<int>{0});
    QCOMPARE(loose->rowsOf(text), QList<int>());

    QVERIFY(graph.link(blur, 1, QStringLiteral("visual")));
    // And the text is loose now.
    QCOMPARE(loose->rowsOf(image), QList<int>());
    QCOMPARE(loose->rowsOf(text), QList<int>{0});
    QCOMPARE(graph.renderList()->rowsOf(image), QList<int>{0});
}

void TestGraph::aCycleThroughAMergesSecondInputIsRefused()
{
    // Merge is the first type with two stacked visual inputs, so it is also the
    // first that could close a visual loop through a port the old chain never
    // had. canLink walks every input port, so this needs no special case -- but
    // "needs no special case" is exactly the kind of claim worth pinning.
    NodeGraph graph;
    minimalGraph(graph);

    const int merge = graph.addNode(QStringLiteral("merge"), 0, 0);
    const int text = graph.addNode(QStringLiteral("text"), 0, 0);
    QVERIFY(merge > 0 && text > 0);

    QVERIFY(graph.link(merge, text, QStringLiteral("visual")));

    // text is downstream of merge, so feeding it back into EITHER input closes
    // a loop.
    QVERIFY(!graph.canLink(text, merge, QStringLiteral("background")));
    QVERIFY(!graph.canLink(text, merge, QStringLiteral("foreground")));
    QVERIFY(!graph.link(text, merge, QStringLiteral("foreground")));

    // And a merge cannot feed itself.
    QVERIFY(!graph.canLink(merge, merge, QStringLiteral("background")));
}

void TestGraph::transformsAccumulateOutermostFirst()
{
    // A transform applies to its whole upstream subgraph, and the list stays
    // flat: each drawn node just records which transforms enclose it. Order
    // matters -- matrices do not commute -- and the recursion descends from the
    // Output, so the outermost transform must be first.
    NodeGraph graph;
    minimalGraph(graph);

    const int inner = graph.addNode(QStringLiteral("transform"), 0, 0);
    const int outer = graph.addNode(QStringLiteral("transform"), 0, 0);
    const int under = graph.addNode(QStringLiteral("background"), 0, 0);
    const int sibling = graph.addNode(QStringLiteral("text"), 0, 0);
    const int merge = graph.addNode(QStringLiteral("merge"), 0, 0);
    QVERIFY(inner > 0 && outer > 0 && under > 0 && sibling > 0 && merge > 0);

    // under -> inner -> outer -> merge.background, and sibling straight into
    // merge.foreground, so the two arms differ only in what encloses them.
    QVERIFY(graph.link(under, inner, QStringLiteral("visual")));
    QVERIFY(graph.link(inner, outer, QStringLiteral("visual")));
    QVERIFY(graph.link(outer, merge, QStringLiteral("background")));
    QVERIFY(graph.link(sibling, merge, QStringLiteral("foreground")));
    QVERIFY(graph.link(merge, graph.outputNode()->nodeId(), QStringLiteral("visual")));

    const QVector<RenderList::Entry> entries = graph.renderList()->entries();
    QCOMPARE(entries.size(), 2);

    QCOMPARE(entries.at(0).node->nodeId(), under);
    QCOMPARE(entries.at(0).transforms.size(), 2);
    QCOMPARE(entries.at(0).transforms.at(0)->nodeId(), outer);
    QCOMPARE(entries.at(0).transforms.at(1)->nodeId(), inner);

    // The sibling arm is untouched: a transform is not a global setting.
    QCOMPARE(entries.at(1).node->nodeId(), sibling);
    QVERIFY(entries.at(1).transforms.isEmpty());
}

void TestGraph::blursAccumulateOutermostFirst()
{
    // The same enclosing-stack mechanism transforms use, on a second stack --
    // and the reason Entry::effects exists at all. A blur draws nothing, so if
    // this stack were not recorded the node would have no effect whatsoever.
    NodeGraph graph;
    minimalGraph(graph);

    const int inner = graph.addNode(QStringLiteral("blur"), 0, 0);
    const int outer = graph.addNode(QStringLiteral("blur"), 0, 0);
    const int spectrum = graph.addNode(QStringLiteral("spectrum"), 0, 0);
    QVERIFY(inner > 0 && outer > 0 && spectrum > 0);

    // spectrum -> inner -> outer -> output.
    QVERIFY(graph.link(spectrum, inner, QStringLiteral("visual")));
    QVERIFY(graph.link(inner, outer, QStringLiteral("visual")));
    QVERIFY(graph.link(outer, graph.outputNode()->nodeId(), QStringLiteral("visual")));

    QVector<RenderList::Entry> entries = graph.renderList()->entries();
    QCOMPARE(entries.size(), 1);
    QCOMPARE(entries.at(0).node->nodeId(), spectrum);
    // Nested blurs report both, and the ORDER is what the QML chain recurses
    // down: outermost node is the outermost pass.
    QCOMPARE(entries.at(0).effects.size(), 2);
    QCOMPARE(entries.at(0).effects.at(0)->nodeId(), outer);
    QCOMPARE(entries.at(0).effects.at(1)->nodeId(), inner);
    // And the blurs themselves are organizers, not layers.
    QCOMPARE(graph.renderList()->nodes().size(), 1);

    // Re-plugging a blur changes no node in the draw list, so only
    // Entry::operator== comparing `effects` makes the model rebuild. Without
    // that, dropping a blur out of the chain would leave the canvas blurred.
    QSignalSpy reset(graph.renderList(), &QAbstractItemModel::modelReset);
    QVERIFY(graph.link(spectrum, outer, QStringLiteral("visual")));
    QCOMPARE(reset.count(), 1);

    entries = graph.renderList()->entries();
    QCOMPARE(entries.size(), 1);
    QCOMPARE(entries.at(0).node->nodeId(), spectrum);
    QCOMPARE(entries.at(0).effects.size(), 1);
    QCOMPARE(entries.at(0).effects.first()->nodeId(), outer);
}

void TestGraph::whatAMaskCutsWithIsNotDrawn()
{
    // text -> mask.visual, and spectrum -> blur -> mask.mask. The spectrum is in the picture only
    // as the shape of a hole.
    NodeGraph graph;
    minimalGraph(graph);
    const int text = graph.addNode(QStringLiteral("text"), 0, 0);
    const int spectrum = graph.addNode(QStringLiteral("spectrum"), 0, 0);
    const int blur = graph.addNode(QStringLiteral("blur"), 0, 0);
    const int mask = graph.addNode(QStringLiteral("mask"), 0, 0);
    QVERIFY(graph.link(text, mask, QStringLiteral("visual")));
    QVERIFY(graph.link(mask, 1, QStringLiteral("visual")));

    // With nothing to cut with it lets everything through, and the canvas need not even know.
    const RenderList *drawn = graph.renderList();
    QCOMPARE(drawn->nodes(), QVector<VisualNode *>{qobject_cast<VisualNode *>(graph.nodeById(text))});
    QVERIFY(drawn->entries().first().effects.isEmpty());
    QCOMPARE(drawn->rowsOf(mask), QList<int>{0});

    QSignalSpy resets(drawn, &QAbstractItemModel::modelReset);
    QVERIFY(graph.link(spectrum, blur, QStringLiteral("visual")));
    QCOMPARE(resets.count(), 0);
    QVERIFY(graph.link(blur, mask, QStringLiteral("mask")));
    QCOMPARE(resets.count(), 1);

    QCOMPARE(drawn->nodes().size(), 1);
    QCOMPARE(drawn->entries().first().effects, QVector<Node *>{graph.nodeById(mask)});
    const RenderList *matte = qobject_cast<MaskNode *>(graph.nodeById(mask))->matte();
    QCOMPARE(matte->nodes().size(), 1);
    QCOMPARE(matte->nodeAt(0), graph.nodeById(spectrum));
    QCOMPARE(matte->entries().first().effects, QVector<Node *>{graph.nodeById(blur)});

    // Nobody sees them, so they stand for no part of the picture, but they are not unused.
    QCOMPARE(drawn->rowsOf(spectrum), QList<int>());
    QVERIFY(drawn->cutsWith(graph.nodeById(spectrum)));
    QVERIFY(drawn->cutsWith(graph.nodeById(blur)));
    QVERIFY(!drawn->cutsWith(graph.nodeById(text)));
    QVERIFY(!drawn->cutsWith(graph.nodeById(mask)));
    // Their cards show them as they are, and that comes from here.
    QCOMPARE(graph.looseList()->rowsOf(spectrum), QList<int>{0});

    // A new mask of the same Mask changes only the list that belongs to it.
    QVERIFY(graph.link(spectrum, mask, QStringLiteral("mask")));
    QCOMPARE(resets.count(), 1);
    QVERIFY(matte->entries().first().effects.isEmpty());

    QVERIFY(graph.removeNode(spectrum));
    QCOMPARE(matte->rowCount(), 0);
    QVERIFY(drawn->entries().first().effects.isEmpty());

    // The way round through a mask is a circle like any other.
    QVERIFY(graph.link(blur, mask, QStringLiteral("mask")));
    QVERIFY(!graph.canLink(mask, blur, QStringLiteral("visual")));
}

void TestGraph::aMaskKnowsWhichTransformsItIsUnder()
{
    // image -> inner -> mask -> outer. The inner one slides the picture past behind the mask, the
    // outer one moves both. The same three nodes the other way round are the same lists of
    // transforms and effects, and another picture.
    NodeGraph graph;
    minimalGraph(graph);
    const int image = graph.addNode(QStringLiteral("image"), 0, 0);
    const int inner = graph.addNode(QStringLiteral("transform"), 0, 0);
    const int outer = graph.addNode(QStringLiteral("transform"), 0, 0);
    const int mask = graph.addNode(QStringLiteral("mask"), 0, 0);
    const int text = graph.addNode(QStringLiteral("text"), 0, 0);
    QVERIFY(graph.link(text, mask, QStringLiteral("mask")));
    QVERIFY(graph.link(image, inner, QStringLiteral("visual")));
    QVERIFY(graph.link(inner, mask, QStringLiteral("visual")));
    QVERIFY(graph.link(mask, outer, QStringLiteral("visual")));
    QVERIFY(graph.link(outer, 1, QStringLiteral("visual")));

    const RenderList::Entry between = graph.renderList()->entries().first();
    QCOMPARE(between.transforms, (QVector<Node *>{graph.nodeById(outer), graph.nodeById(inner)}));
    QCOMPARE(between.effects, QVector<Node *>{graph.nodeById(mask)});
    QCOMPARE(between.effectDepths, QVector<int>{1});

    // image -> mask -> inner -> outer
    graph.unlink(inner, QStringLiteral("visual"));
    graph.unlink(outer, QStringLiteral("visual"));
    QVERIFY(graph.link(image, mask, QStringLiteral("visual")));
    QVERIFY(graph.link(mask, inner, QStringLiteral("visual")));
    QVERIFY(graph.link(inner, outer, QStringLiteral("visual")));
    const RenderList::Entry within = graph.renderList()->entries().first();
    QCOMPARE(within.transforms, between.transforms);
    QCOMPARE(within.effects, between.effects);
    QCOMPARE(within.effectDepths, QVector<int>{2});
    QVERIFY(within != between);
}

void TestGraph::aMaskCanBeCutOutByAMask()
{
    NodeGraph graph;
    minimalGraph(graph);
    const int image = graph.addNode(QStringLiteral("image"), 0, 0);
    const int bars = graph.addNode(QStringLiteral("spectrum"), 0, 0);
    const int text = graph.addNode(QStringLiteral("text"), 0, 0);
    const int first = graph.addNode(QStringLiteral("mask"), 0, 0);
    const int second = graph.addNode(QStringLiteral("mask"), 0, 0);
    // The second one's own, made of bars that a text is cut out of.
    QVERIFY(graph.link(bars, first, QStringLiteral("visual")));
    QVERIFY(graph.link(text, first, QStringLiteral("mask")));
    QVERIFY(graph.link(image, second, QStringLiteral("visual")));
    QVERIFY(graph.link(first, second, QStringLiteral("mask")));
    QVERIFY(graph.link(second, 1, QStringLiteral("visual")));

    const RenderList *drawn = graph.renderList();
    QCOMPARE(drawn->nodes().size(), 1);
    const RenderList *matte = qobject_cast<MaskNode *>(graph.nodeById(second))->matte();
    QCOMPARE(matte->nodeAt(0), graph.nodeById(bars));
    QCOMPARE(matte->entries().first().effects, QVector<Node *>{graph.nodeById(first)});
    for (const int id : {bars, first, text})
        QVERIFY(drawn->cutsWith(graph.nodeById(id)));
    QVERIFY(!drawn->cutsWith(graph.nodeById(image)));
}

void TestGraph::organizingNodesNeverAppearInTheRenderList()
{
    // Merge, Transform, Blur and the Output shape the draw list without being
    // drawn. If any of them were a VisualNode it would land in the list and the
    // canvas would try to find a delegate for it.
    NodeGraph graph;
    minimalGraph(graph);

    const int merge = graph.addNode(QStringLiteral("merge"), 0, 0);
    const int transform = graph.addNode(QStringLiteral("transform"), 0, 0);
    const int blur = graph.addNode(QStringLiteral("blur"), 0, 0);
    const int image = graph.addNode(QStringLiteral("image"), 0, 0);
    QVERIFY(merge > 0 && transform > 0 && blur > 0 && image > 0);

    QVERIFY(graph.link(image, merge, QStringLiteral("background")));
    QVERIFY(graph.link(merge, blur, QStringLiteral("visual")));
    QVERIFY(graph.link(blur, transform, QStringLiteral("visual")));
    QVERIFY(graph.link(transform, graph.outputNode()->nodeId(), QStringLiteral("visual")));

    const QVector<VisualNode *> drawn = graph.renderList()->nodes();
    QCOMPARE(drawn.size(), 1);
    QCOMPARE(drawn.first()->nodeId(), image);

    // Stated as the class-level fact it rests on, not just as an absence from
    // this one list.
    QVERIFY(!qobject_cast<VisualNode *>(graph.nodeById(merge)));
    QVERIFY(!qobject_cast<VisualNode *>(graph.nodeById(transform)));
    QVERIFY(!qobject_cast<VisualNode *>(graph.nodeById(blur)));
    QVERIFY(qobject_cast<VisualNode *>(graph.nodeById(image)));

    // The image is enclosed by both even with a merge in between: the stacks
    // follow the recursion, not the immediate parent.
    const RenderList::Entry &entry = graph.renderList()->entries().first();
    QCOMPARE(entry.transforms.size(), 1);
    QCOMPARE(entry.transforms.first()->nodeId(), transform);
    QCOMPARE(entry.effects.size(), 1);
    QCOMPARE(entry.effects.first()->nodeId(), blur);
}

void TestGraph::nodeIdsAreNotReusedAfterDeletion()
{
    // Reuse would let a deleted node's SpectrumAnalyzer in SpectrumWorker be
    // inherited by a new node, cross-wiring two smoothing envelopes into what
    // looks like random flicker.
    NodeGraph graph;
    graph.loadDefaults();

    QSet<int> everSeen;
    for (Node *node : graph.nodes())
        everSeen.insert(node->nodeId());

    for (int i = 0; i < 20; ++i) {
        const int id = graph.addNode(QStringLiteral("separator"), 0, 0);
        QVERIFY(id > 0);
        QVERIFY2(!everSeen.contains(id), qPrintable(QString::number(id)));
        everSeen.insert(id);
        QVERIFY(graph.removeNode(id));
    }
}

void TestGraph::unconnectedSeparatorsAreNotAnalyzed()
{
    NodeGraph graph;
    graph.loadDefaults();
    QCOMPARE(graph.liveAudioSources().size(), 2);

    // A separator plugged into nothing has no PCM to analyse, so it costs nothing.
    const int stray = graph.addNode(QStringLiteral("separator"), 0, 0);
    auto *strayNode = qobject_cast<AudioSourceNode *>(graph.nodeById(stray));
    QVERIFY(strayNode);
    QVERIFY(!strayNode->audioRoot());
    QCOMPARE(graph.liveAudioSources().size(), 2);

    // Wire it to the audio node and it becomes live.
    QVERIFY(graph.link(graph.audioNode()->nodeId(), stray, QStringLiteral("audio")));
    QCOMPARE(strayNode->audioRoot(), graph.audioNode());
    QCOMPARE(graph.liveAudioSources().size(), 3);

    // The audio node is its own root, always.
    QCOMPARE(graph.audioNode()->audioRoot(), graph.audioNode());
}

void TestGraph::chainedSeparatorsBothResolveToTheSameAudioRoot()
{
    // Chained separators do NOT cascade: each analyses the same PCM independently,
    // with its own band count and smoothing. Allowed, because forbidding it would
    // be a special case in an otherwise uniform type system -- but it is not a
    // two-stage filter, and this test is where that is written down.
    NodeGraph graph;
    graph.loadDefaults();

    auto *first = qobject_cast<AudioSourceNode *>(
        graph.spectrumNodes().first()->input(QStringLiteral("audio")));
    QVERIFY(first);

    const int secondId = graph.addNode(QStringLiteral("separator"), 0, 0);
    QVERIFY(graph.link(first->nodeId(), secondId, QStringLiteral("audio")));
    auto *second = qobject_cast<AudioSourceNode *>(graph.nodeById(secondId));
    QVERIFY(second);

    QCOMPARE(first->audioRoot(), graph.audioNode());
    QCOMPARE(second->audioRoot(), graph.audioNode());

    // Both are scheduled, and they really are independent: changing one's band
    // count does not change the other's.
    QCOMPARE(graph.liveAudioSources().size(), 3);
    second->setProperty("bandCount", 7);
    QCOMPARE(second->analysisParams().bandCount, 7);
    QCOMPARE(first->analysisParams().bandCount, 48);
}

void TestGraph::replacingTheNodesNeverExposesADeadOne()
{
    // QML re-evaluates a binding from inside the destructor of an object it read, so the
    // graph is read back while its nodes are being deleted. Opening a project with a
    // spectrum's inspector on screen crashed on exactly this.
    NodeGraph graph;
    minimalGraph(graph);
    const int separator = graph.addNode(QStringLiteral("separator"), 0, 0);
    const int spectrum = graph.addNode(QStringLiteral("spectrum"), 0, 0);
    QVERIFY(graph.link(separator, spectrum, QStringLiteral("audio")));
    QVERIFY(!graph.connections().isEmpty());

    int deaths = 0;
    for (int row = 0; row < graph.count(); ++row) {
        connect(graph.nodeAt(row), &QObject::destroyed, this, [&] {
            ++deaths;
            QVERIFY(graph.connections().isEmpty());
            QVERIFY(!graph.nodeById(separator));
        });
    }
    const int before = graph.count();
    minimalGraph(graph);
    QCOMPARE(deaths, before);
}

void TestGraph::defaultValuesComeFromAFreshNode()
{
    // The inspector's "modified" dot and "Reset to Default" both read this. It has
    // to be the value the C++ member initializer gives, not a copy kept in QML --
    // two lists of sixty defaults would agree for about a week.
    NodeGraph graph;
    minimalGraph(graph);

    for (const QVariant &type : graph.creatableTypes()) {
        const std::unique_ptr<Node> fresh(NodeGraph::createNode(type.toString()));
        const QMetaObject *meta = fresh->metaObject();
        for (int i = Node::staticMetaObject.propertyOffset(); i < meta->propertyCount(); ++i) {
            const QMetaProperty property = meta->property(i);
            // `live` is a map each node has for itself, not a setting with a default.
            if (!property.isStored())
                continue;
            QCOMPARE(graph.defaultValue(type.toString(), QString::fromLatin1(property.name())),
                     property.read(fresh.get()));
        }
    }

    // Editing a node in the graph must not move the default out from under it.
    const int id = graph.addNode(QStringLiteral("separator"), 0, 0);
    graph.nodeById(id)->setProperty("bandCount", 7);
    QCOMPARE(graph.defaultValue(QStringLiteral("separator"), QStringLiteral("bandCount")),
             QVariant(48));

    // Unknown names answer "no default" rather than a made-up zero.
    QVERIFY(!graph.defaultValue(QStringLiteral("separator"), QStringLiteral("nope")).isValid());
    QVERIFY(!graph.defaultValue(QStringLiteral("nope"), QStringLiteral("bandCount")).isValid());
}

// --------------------------------------------------------------- live values

void TestGraph::onlyThePictureCanBeDriven()
{
    // Spelt out, though the code works it out from each property's type: this is the list a
    // creator can link to the music, and it should not grow or shrink unnoticed.
    const auto of = [](const char *type) {
        const std::unique_ptr<Node> n(NodeGraph::createNode(QString::fromLatin1(type)));
        const QStringList s = n->drivableSettings();
        return QSet<QString>(s.begin(), s.end());
    };
    QCOMPARE(of("background"),
             (QSet<QString>{"layerOpacity", "posX", "posY", "sizeW", "sizeH", "layerRotation",
                            "wiggleX", "wiggleY", "wiggleRotation"}));
    QCOMPARE(of("transform"), (QSet<QString>{"offsetX", "offsetY", "scale", "scaleX", "scaleY",
                                             "rotation", "pivotX", "pivotY", "wiggleX",
                                             "wiggleY", "wiggleRotation"}));
    QCOMPARE(of("blur"), (QSet<QString>{"gaussianAmount", "chromaBlurAmount", "chromaSplitAmount",
                                        "chromaSplitSmear", "chromaSplitKeep", "chromaSplitStrength",
                                        "maskX", "maskY",
                                        "maskRadius", "maskSoftness"}));
    // Not when a streak comes, nor how long it takes: see TextNode::canBeDriven().
    QCOMPARE(of("text"), of("background") + (QSet<QString>{"fontScale", "glitchAmount", "glitchOften",
                                                            "glitchSplit", "sweepWidth", "sweepGlow"}));
    // How the words look, and nothing of when or how they come on: see Node::canBeDriven().
    QCOMPARE(of("lyrics"), of("background") + (QSet<QString>{"fontScale", "letterSpacing", "glowSize",
                                                              "glowStrength", "shadowSize",
                                                              "shadowX", "shadowY"}));
    // What a moment looks like, and nothing that a place is multiplied up from over time.
    QCOMPARE(of("particles"), of("background") + (QSet<QString>{"size", "sizeVariation", "stretch",
                                                                 "brightness", "twinkle", "sway", "push",
                                                                 "defocus", "focus", "edgeFade"}));
    // Audio nodes have decimal settings too. Driving those is what could make a loop.
    for (const char *type : {"audio", "separator", "merge", "output"})
        QVERIFY2(of(type).isEmpty(), type);
}

void TestGraph::aLiveValueFollowsItsSettingUntilDriven()
{
    const std::unique_ptr<Node> t(NodeGraph::createNode(QStringLiteral("transform")));
    const auto live = [&t](const char *setting) {
        return t->live()->value(QString::fromLatin1(setting)).toReal();
    };

    t->setProperty("scale", 1.2);
    QCOMPARE(live("scale"), 1.2);
    QCOMPARE(t->loudestOf("scale"), 1.2);

    t->setDriven("scale", 1.5);
    QVERIFY(t->isDriven("scale"));
    QCOMPARE(t->loudestOf("scale"), 1.5);
    t->setLive("scale", 1.35);
    QCOMPARE(live("scale"), 1.35);
    QCOMPARE(t->property("scale").toReal(), 1.2); // the setting is untouched
    t->setProperty("scale", 1.1);
    QCOMPARE(live("scale"), 1.35); // an edit does not flicker for a frame

    t->clearDriven("scale");
    QVERIFY(!t->isDriven("scale"));
    QCOMPARE(live("scale"), 1.1);

    t->setLive("rotation", 90.0);
    QCOMPARE(live("rotation"), 0.0); // not driven
}

void TestGraph::aLiveValueIsNotAnEdit()
{
    // `changed` marks the project as modified, so one from here would do that sixty times a
    // second for as long as a track plays.
    const std::unique_ptr<Node> t(NodeGraph::createNode(QStringLiteral("transform")));
    QSignalSpy edits(t.get(), &Node::changed);
    QSignalSpy driven(t.get(), &Node::drivenChanged);
    t->setDriven("scale", 1.5);
    t->setLive("scale", 1.4);
    t->clearDriven("scale");
    QCOMPARE(edits.count(), 0);
    QCOMPARE(driven.count(), 2);
}

// ------------------------------------------------------------------- wiggle

void TestGraph::aWiggleDependsOnTheTimeAlone()
{
    // Preview and export run at different rates, and a seek lands anywhere. All three have to
    // find the same picture at the same moment.
    const std::unique_ptr<Node> made(NodeGraph::createNode(QStringLiteral("image")));
    auto *node = qobject_cast<PlacedNode *>(made.get());
    QVERIFY(node);
    node->setProperty("wiggleSpeed", 1.3);
    node->setProperty("wiggleSeed", 4);

    for (int i = 0; i <= 60 * 7; ++i)
        node->wiggleTo(i / 60.0);
    const QVector3D at60 = node->wiggle();
    for (int i = 0; i <= 24 * 7; ++i)
        node->wiggleTo(i / 24.0);
    QCOMPARE(node->wiggle(), at60);
    node->wiggleTo(120.0);
    QVERIFY(node->wiggle() != at60);
    node->wiggleTo(7.0);
    QCOMPARE(node->wiggle(), at60);

    // The numbers themselves, because a finished project's picture is made of them.
    const QVector3D pinned = wiggleAt(7.0, 1.3, 4);
    QCOMPARE(at60, pinned);
    QVERIFY(wiggleAt(7.0, 1.3, 5) != pinned);
    QVERIFY(pinned.x() != pinned.y() && pinned.y() != pinned.z());
}

void TestGraph::aWiggleIsSmoothAndStaysWithinItsAmount()
{
    constexpr double step = 1.0 / 240.0;
    double furthest = 0.0;
    QVector3D before = wiggleAt(-step, 1.0, 0);
    QVector3D speedBefore = (wiggleAt(0.0, 1.0, 0) - before) / float(step);
    before = wiggleAt(0.0, 1.0, 0);
    for (int i = 1; i < 240 * 60; ++i) {
        const QVector3D now = wiggleAt(i * step, 1.0, 0);
        const QVector3D speed = (now - before) / float(step);
        for (int axis = 0; axis < 3; ++axis) {
            furthest = std::max(furthest, double(std::abs(now[axis])));
            // Neither the place nor the speed ever jumps.
            QVERIFY(std::abs(speed[axis]) < 3.0f);
            QVERIFY(std::abs(speed[axis] - speedBefore[axis]) < 0.05f);
        }
        before = now;
        speedBefore = speed;
    }
    QVERIFY(furthest <= 1.0);
    QVERIFY(furthest > 0.7); // or the amounts would promise more than they give
}

void TestGraph::aWiggleIsNotAnEdit()
{
    const std::unique_ptr<Node> made(NodeGraph::createNode(QStringLiteral("transform")));
    auto *node = qobject_cast<PlacedNode *>(made.get());
    QVERIFY(node);
    QSignalSpy edits(node, &Node::changed);
    QSignalSpy moves(node, &PlacedNode::wiggled);
    node->wiggleTo(1.0);
    node->wiggleTo(1.0); // paused
    QCOMPARE(moves.count(), 1);
    QCOMPARE(edits.count(), 0);
}

void TestGraph::particlesGoByTheTimeAlone()
{
    const std::unique_ptr<Node> made(NodeGraph::createNode(QStringLiteral("particles")));
    auto *node = qobject_cast<ParticlesNode *>(made.get());
    QVERIFY(node);
    node->setProperty("speed", 0.1);
    const auto now = [node] { return QList<qreal>{node->travel(), node->swayTurns(), node->twinkleTurns()}; };

    for (int i = 0; i <= 60 * 7; ++i)
        node->driftTo(i / 60.0);
    const QList<qreal> at60 = now();
    node->driftTo(500.0);
    QVERIFY(now() != at60);
    node->driftTo(7.0);
    QCOMPARE(now(), at60);
    QCOMPARE(node->travel(), 0.7);

    // Not an edit, and nothing at all while paused.
    QSignalSpy edits(node, &Node::changed);
    QSignalSpy moves(node, &ParticlesNode::drifted);
    node->driftTo(8.0);
    node->driftTo(8.0);
    QCOMPARE(moves.count(), 1);
    QCOMPARE(edits.count(), 0);

    // The size `travel` is a share of stays put while the box pulses with the music.
    node->setProperty("sizeW", 0.5);
    node->setDriven("sizeW", 2.0);
    node->setLive("sizeW", 2.0);
    QCOMPARE(node->restSize(), QSizeF(0.5, 1.0));
}

void TestGraph::aTearDependsOnTheTimeAlone()
{
    // As for a wiggle: played, exported at another rate, or jumped to.
    const std::unique_ptr<Node> made(NodeGraph::createNode(QStringLiteral("text")));
    auto *node = qobject_cast<TextNode *>(made.get());
    QVERIFY(node);
    node->setProperty("glitchEnabled", true);
    node->setProperty("sweepEnabled", true);
    const auto now = [node] {
        return QList<qreal>{node->glitchChance(), node->streak()} + node->glitchSlices();
    };
    for (int i = 0; i <= 60 * 8; ++i)
        node->effectsTo(i / 60.0 + 0.26);
    const QList<qreal> at60 = now();
    for (int i = 0; i <= 24 * 8; ++i)
        node->effectsTo(i / 24.0 + 0.26);
    QCOMPARE(now(), at60);
    node->effectsTo(120.0);
    QVERIFY(now() != at60);
    node->effectsTo(8.26);
    QCOMPARE(now(), at60);

    // A moment is half a second, and what is torn changes ten times in it.
    for (const double moment : {0.0, 7.5, 180.0}) {
        QSet<QList<qreal>> tears;
        for (int i = 0; i < 100; ++i) {
            const Tear tear = tearAt(moment + (i + 0.5) / 200.0);
            QCOMPARE(tear.chance, tearAt(moment + 0.001).chance);
            tears.insert(tear.slices);
        }
        QCOMPARE(tears.size(), 10);
        QVERIFY(tearAt(moment + 0.501).chance != tearAt(moment).chance);
    }

    int still = 0;
    constexpr int tears = 1000;
    for (int i = 0; i < tears; ++i) {
        const Tear tear = tearAt((i + 0.5) / 20.0);
        QCOMPARE(tear.slices.size(), 9);
        const auto stays = tear.slices.count(0.0);
        QVERIFY(stays < 9); // or a glitch would be over before it is
        still += int(stays);
        for (const qreal slice : tear.slices)
            QVERIFY(std::abs(slice) <= 1.0);
    }
    // Most of the line stays, so that it can still be read.
    QVERIFY(still > tears * 9 / 2 && still < tears * 9 * 4 / 5);

    // The numbers themselves, because a finished project's picture is made of them.
    const Tear pinned = tearAt(7.0);
    QVERIFY(std::abs(pinned.chance - 0.555167516133) < 1e-9);
    QVERIFY(std::abs(pinned.slices.at(1) - -0.804514832888) < 1e-9);
}

void TestGraph::aShareOfTheMomentsGlitches()
{
    constexpr int moments = 4000;
    for (const double often : {0.1, 0.25, 0.8}) {
        int torn = 0;
        for (int i = 0; i < moments; ++i)
            torn += tearAt(i * 0.5 + 0.2).chance < often;
        QVERIFY(std::abs(double(torn) / moments - often) < 0.03);
    }
    // The ends mean never and always.
    for (int i = 0; i < moments; ++i) {
        const double chance = tearAt(i * 0.5).chance;
        QVERIFY(chance >= 0.0 && chance < 1.0);
    }
}

void TestGraph::aStreakCrossesAndWaits()
{
    QCOMPARE(sweepAt(0.0, 4.0, 1.0), 0.0);
    QCOMPARE(sweepAt(0.5, 4.0, 1.0), 0.5);
    QCOMPARE(sweepAt(1.0, 4.0, 1.0), -1.0);
    QCOMPARE(sweepAt(3.9, 4.0, 1.0), -1.0);
    QCOMPARE(sweepAt(4.0, 4.0, 1.0), 0.0);
    QCOMPARE(sweepAt(404.5, 4.0, 1.0), 0.5);
    // One that takes longer than there is until the next is off when that comes.
    QCOMPARE(sweepAt(3.0, 4.0, 9.0), 0.75);
    QCOMPARE(sweepAt(4.0, 4.0, 9.0), 0.0);
    // Whatever a file says.
    for (const double seconds : {-1.0, 0.0, 2.7}) {
        for (const double every : {-4.0, 0.0, 4.0}) {
            for (const double takes : {-1.0, 0.0, 1.0}) {
                const double at = sweepAt(seconds, every, takes);
                QVERIFY(at == -1.0 || (at >= 0.0 && at < 1.0));
            }
        }
    }
}

void TestGraph::textEffectsAreNotAnEdit()
{
    const std::unique_ptr<Node> made(NodeGraph::createNode(QStringLiteral("text")));
    auto *node = qobject_cast<TextNode *>(made.get());
    QVERIFY(node);
    QSignalSpy edits(node, &Node::changed);
    QSignalSpy moves(node, &TextNode::effectsMoved);
    // A text with neither is most of them, and has nothing to say sixty times a second.
    for (int i = 0; i < 100; ++i)
        node->effectsTo(i / 30.0);
    QCOMPARE(moves.count(), 0);

    node->setProperty("glitchEnabled", true);
    node->setProperty("sweepEnabled", true);
    edits.clear();
    node->effectsTo(0.3);
    node->effectsTo(0.3); // paused
    QCOMPARE(moves.count(), 1);
    QCOMPARE(edits.count(), 0);
}

// ------------------------------------------------------------------- drives

namespace {

/// The audio node, a separator wired to it, and a transform.
struct DriveFixture
{
    NodeGraph graph;
    int audio = 0;
    int separator = 0;
    int transform = 0;

    DriveFixture()
    {
        minimalGraph(graph);
        audio = graph.audioNode()->nodeId();
        separator = graph.addNode(QStringLiteral("separator"), 0, 0);
        transform = graph.addNode(QStringLiteral("transform"), 0, 0);
        graph.link(audio, separator, QStringLiteral("audio"));
    }
    Node *target() const { return graph.nodeById(transform); }
    Drive *driveScale() { return graph.addDrive(separator, transform, QStringLiteral("scale")); }

    /// One analysed frame from the separator, as the engine would hand it over.
    void hear(const QVector<float> &bands, int activeFrom = 0)
    {
        SpectrumFrame frame;
        frame.bands = bands;
        frame.activeFrom = activeFrom;
        source()->applyFrame(frame);
    }
    AudioSourceNode *source() const
    {
        return qobject_cast<AudioSourceNode *>(graph.nodeById(separator));
    }
    double liveScale() const
    {
        return target()->live()->value(QStringLiteral("scale")).toDouble();
    }
};

/// Bands are floats and settings doubles, so a value that has been through a band is only
/// good to seven digits.
bool close(double a, double b)
{
    return qAbs(a - b) < 1e-6;
}

} // namespace

void TestGraph::aNewDriveMovesNothing()
{
    // Nothing is guessed. Until the creator says how far, both ends are the same place.
    DriveFixture f;
    f.target()->setProperty("scale", 1.2);
    Drive *d = f.driveScale();
    QVERIFY(d);
    QCOMPARE(d->sourceId(), f.separator);
    QCOMPARE(d->targetId(), f.transform);
    QCOMPARE(d->setting(), QStringLiteral("scale"));
    QCOMPARE(d->property("loudest").toReal(), 1.2);
    QCOMPARE(d->property("quietAt").toReal(), 0.0);
    QCOMPARE(d->property("loudAt").toReal(), 1.0);
    QCOMPARE(d->property("riseMs").toReal(), 0.0);
    QCOMPARE(d->property("fallMs").toReal(), 0.0);
    QVERIFY(f.target()->isDriven("scale"));
    QCOMPARE(f.graph.driveFor(f.transform, "scale"), d);
}

void TestGraph::audioSettingsCannotBeDriven()
{
    DriveFixture f;
    const int text = f.graph.addNode(QStringLiteral("text"), 0, 0);
    const struct
    {
        int from;
        int to;
        const char *setting;
    } refused[] = {
        {f.audio, f.separator, "minHz"},    // could end up reacting to itself
        {text, f.transform, "scale"},       // a text has no volume
        {f.audio, f.transform, "nonsense"}, // no such setting
        {f.audio, f.transform, "graphX"},   // where the card sits, not the picture
        {f.audio, 9999, "scale"},           // no such node
        {9999, f.transform, "scale"},
    };
    for (const auto &r : refused) {
        const QString setting = QString::fromLatin1(r.setting);
        QVERIFY2(!f.graph.canDrive(r.from, r.to, setting), r.setting);
        QVERIFY2(!f.graph.addDrive(r.from, r.to, setting), r.setting);
    }
    QVERIFY(f.graph.drives().isEmpty());
    QVERIFY(f.graph.canDrive(f.audio, f.transform, "scale"));
    QVERIFY(f.graph.isDrivable(f.transform, "scale"));
    QVERIFY(!f.graph.isDrivable(f.separator, "minHz"));

    QVERIFY(f.graph.hasAudio(f.separator));
    f.graph.unlink(f.separator, QStringLiteral("audio"));
    QVERIFY(!f.graph.hasAudio(f.separator));
    QVERIFY(!f.graph.hasAudio(f.transform));
}

void TestGraph::aSettingHasOneDrive()
{
    // Picking another source is a change of mind about the source, not about the numbers.
    DriveFixture f;
    Drive *d = f.driveScale();
    d->setProperty("loudest", 1.5);

    QCOMPARE(f.graph.addDrive(f.audio, f.transform, "scale"), d);
    QCOMPARE(d->sourceId(), f.audio);
    QCOMPARE(d->property("loudest").toReal(), 1.5);
    QCOMPARE(f.graph.drives().size(), 1);

    // The source it already has is not an edit.
    QSignalSpy document(&f.graph, &NodeGraph::graphChanged);
    QCOMPARE(f.graph.addDrive(f.audio, f.transform, "scale"), d);
    QCOMPARE(document.count(), 0);
}

void TestGraph::deletingEitherEndRemovesTheDrive()
{
    {
        DriveFixture f;
        QVERIFY(f.driveScale());
        QSignalSpy drives(&f.graph, &NodeGraph::drivesChanged);
        QVERIFY(f.graph.removeNode(f.separator));
        QVERIFY(f.graph.drives().isEmpty());
        QVERIFY(!f.target()->isDriven("scale"));
        QCOMPARE(drives.count(), 1);
    }
    {
        DriveFixture f;
        QVERIFY(f.driveScale());
        QVERIFY(f.graph.removeNode(f.transform));
        QVERIFY(f.graph.drives().isEmpty());
    }
    {
        // And another project takes all of them.
        DriveFixture f;
        QVERIFY(f.driveScale());
        f.graph.loadDefaults();
        QVERIFY(f.graph.drives().isEmpty());
    }
}

void TestGraph::renamingASourceKeepsItsDrives()
{
    DriveFixture f;
    Drive *d = f.driveScale();
    f.graph.nodeById(f.separator)->setName(QStringLiteral("Kick"));
    QCOMPARE(f.graph.driveFor(f.transform, "scale"), d);
    QCOMPARE(d->sourceId(), f.separator);
}

void TestGraph::drivesAreNotTopology()
{
    // The draw order is the same with and without a drive, so re-flattening for one would
    // be waste -- and rebuilding the dashed lines while `loudest` is dragged would flicker.
    DriveFixture f;
    QSignalSpy topology(&f.graph, &NodeGraph::topologyChanged);
    QSignalSpy drives(&f.graph, &NodeGraph::drivesChanged);
    QSignalSpy document(&f.graph, &NodeGraph::graphChanged);
    const auto counts = [&] {
        const QList<int> n{int(topology.count()), int(drives.count()), int(document.count())};
        topology.clear();
        drives.clear();
        document.clear();
        return n;
    };

    Drive *d = f.driveScale();
    QCOMPARE(counts(), QList<int>({0, 1, 1}));
    d->setProperty("loudest", 1.5);
    QCOMPARE(counts(), QList<int>({0, 0, 1}));
    QCOMPARE(f.target()->loudestOf("scale"), 1.5);
    f.graph.removeDrive(f.transform, "scale");
    QCOMPARE(counts(), QList<int>({0, 1, 1}));
    QVERIFY(!f.target()->isDriven("scale"));

    f.graph.removeDrive(f.transform, "scale"); // nothing there
    QCOMPARE(counts(), QList<int>({0, 0, 0}));
}

void TestGraph::driveLinesJoinPairsOfNodes()
{
    DriveFixture f;
    const int text = f.graph.addNode(QStringLiteral("text"), 0, 0);
    QVERIFY(f.driveScale());
    QVERIFY(f.graph.addDrive(f.separator, text, "posY"));
    QVERIFY(f.graph.addDrive(f.separator, f.transform, "rotation"));

    const QVariantList lines = f.graph.driveLines();
    QCOMPARE(lines.size(), 2);
    const QVariantMap first = lines.at(0).toMap();
    QCOMPARE(first.value("fromId").toInt(), f.separator);
    QCOMPARE(first.value("toId").toInt(), f.transform);
    QCOMPARE(first.value("fromNode").value<Node *>(), f.graph.nodeById(f.separator));
    QCOMPARE(first.value("toNode").value<Node *>(), f.target());
    QCOMPARE(first.value("settings").toStringList(), QStringList({"scale", "rotation"}));
    QCOMPARE(lines.at(1).toMap().value("settings").toStringList(), QStringList({"posY"}));
}

void TestGraph::aVolumeRangeMapsToAnAmount()
{
    DriveFixture f;
    Drive *d = f.driveScale();
    d->setProperty("quietAt", 0.30);
    d->setProperty("loudAt", 0.80);
    QCOMPARE(d->amountFor(0.10), 0.0);
    QCOMPARE(d->amountFor(0.30), 0.0);
    QCOMPARE(d->amountFor(0.55), 0.5);
    QCOMPARE(d->amountFor(0.80), 1.0);
    QCOMPARE(d->amountFor(0.95), 1.0);
}

void TestGraph::aRangeWithNoWidthIsASwitch()
{
    DriveFixture f;
    Drive *d = f.driveScale();
    d->setProperty("quietAt", 0.5);
    d->setProperty("loudAt", 0.5);
    QCOMPARE(d->amountFor(0.49), 0.0);
    QCOMPARE(d->amountFor(0.50), 1.0);

    // Back to front, as only a hand-edited file can say.
    d->setProperty("quietAt", 0.9);
    QCOMPARE(d->amountFor(0.49), 0.0);
    QCOMPARE(d->amountFor(0.50), 1.0);
}

// ------------------------------------------------------------- running drives

void TestGraph::levelIsTheAverageOfTheBandsThatMeanSomething()
{
    DriveFixture f;
    QCOMPARE(f.source()->level(), 0.0); // nothing heard yet

    // Bands under the lowest frequency the window can resolve all repeat the first real
    // bin. Counted, they would drown out the ones that mean something.
    f.hear({1.0f, 1.0f, 0.5f, 0.3f}, 2);
    QVERIFY2(close(f.source()->level(), 0.4), qPrintable(QString::number(f.source()->level())));
    f.hear({1.0f, 1.0f, 0.5f, 0.3f}, 4);
    QCOMPARE(f.source()->level(), 0.0);
}

void TestGraph::aDriveMovesItsSettingBetweenItsEnds()
{
    DriveFixture f;
    Drive *d = f.driveScale();
    d->setProperty("loudest", 1.12);
    d->setProperty("quietAt", 0.30);
    d->setProperty("loudAt", 0.80);

    DriveRunner runner;
    const struct
    {
        float volume;
        double scale;
    } steps[] = {{0.1f, 1.0}, {0.30f, 1.0}, {0.55f, 1.06}, {0.80f, 1.12}, {1.0f, 1.12}};
    for (const auto &step : steps) {
        f.hear({step.volume});
        runner.advance(f.graph, 1.0 / 60.0);
        QVERIFY2(close(f.liveScale(), step.scale), qPrintable(QString::number(f.liveScale())));
    }
    QCOMPARE(f.target()->property("scale").toReal(), 1.0);

    // Loudest under quiet is a shrink, not a mistake.
    d->setProperty("loudest", 0.8);
    runner.advance(f.graph, 1.0 / 60.0);
    QVERIFY2(close(f.liveScale(), 0.8), qPrintable(QString::number(f.liveScale())));
}

void TestGraph::anUnwiredSourceIsSilent()
{
    // Its last frame stays in the node when the wire goes, and nothing will replace it.
    DriveFixture f;
    f.driveScale()->setProperty("loudest", 2.0);
    DriveRunner runner;
    f.hear({1.0f});
    runner.advance(f.graph, 1.0 / 60.0);
    QCOMPARE(f.liveScale(), 2.0);

    f.graph.unlink(f.separator, QStringLiteral("audio"));
    runner.advance(f.graph, 1.0 / 60.0);
    QCOMPARE(f.liveScale(), 1.0);
}

void TestGraph::driveSmoothingIsFrameRateIndependent()
{
    // One loud frame, then half a second of silence with a 200 ms fall. A factor per frame
    // instead of a time constant would fall twice as fast in the 60 fps run.
    const auto fallFor = [](int fps) {
        DriveFixture f;
        Drive *d = f.driveScale();
        d->setProperty("loudest", 2.0);
        d->setProperty("fallMs", 200.0);
        DriveRunner runner;
        f.hear({1.0f});
        runner.advance(f.graph, 1.0 / fps);
        f.hear({0.0f});
        for (int i = 0; i < fps / 2; ++i)
            runner.advance(f.graph, 1.0 / fps);
        return f.liveScale();
    };
    const double at60 = fallFor(60);
    const double at30 = fallFor(30);
    QVERIFY2(qAbs(at60 - at30) < 0.02, qPrintable(QStringLiteral("%1 %2").arg(at60).arg(at30)));
    // Still falling, so two runs that ignore the time entirely cannot pass.
    QVERIFY2(at60 > 1.02 && at60 < 1.2, qPrintable(QString::number(at60)));

    // And the way up is its own setting.
    DriveFixture f;
    Drive *d = f.driveScale();
    d->setProperty("loudest", 2.0);
    d->setProperty("riseMs", 200.0);
    DriveRunner runner;
    f.hear({1.0f});
    runner.advance(f.graph, 0.2);
    QVERIFY2(qAbs(f.liveScale() - 1.632) < 0.001, qPrintable(QString::number(f.liveScale())));
    f.hear({0.0f});
    runner.advance(f.graph, 0.001);
    QCOMPARE(f.liveScale(), 1.0);
}

void TestGraph::aNegativeTimeIsInstant()
{
    DriveFixture f;
    Drive *d = f.driveScale();
    d->setProperty("loudest", 2.0);
    d->setProperty("fallMs", -50.0);
    DriveRunner runner;
    f.hear({1.0f});
    runner.advance(f.graph, 1.0 / 60.0);
    f.hear({0.0f});
    runner.advance(f.graph, 1.0 / 60.0);
    QCOMPARE(f.liveScale(), 1.0);
}

void TestGraph::resettingDropsWhatWasBuiltUp()
{
    DriveFixture f;
    Drive *d = f.driveScale();
    d->setProperty("loudest", 2.0);
    d->setProperty("fallMs", 10000.0);
    DriveRunner runner;
    f.hear({1.0f});
    runner.advance(f.graph, 1.0 / 60.0);
    QCOMPARE(f.liveScale(), 2.0);

    runner.reset();
    f.hear({0.0f});
    runner.advance(f.graph, 1.0 / 60.0);
    QCOMPARE(f.liveScale(), 1.0);
}

void TestGraph::aHeldRunStaysWhereItWas()
{
    // Paused half way down. The source goes on settling under it, and must not take the
    // picture with it.
    DriveFixture f;
    Drive *d = f.driveScale();
    d->setProperty("loudest", 2.0);
    d->setProperty("fallMs", 200.0);
    DriveRunner runner;
    f.hear({1.0f});
    runner.advance(f.graph, 1.0 / 60.0);
    f.hear({0.0f});
    runner.advance(f.graph, 0.1);
    const double paused = f.liveScale();
    QVERIFY2(paused > 1.5 && paused < 1.7, qPrintable(QString::number(paused)));

    for (float volume : {0.5f, 0.0f, 1.0f}) {
        f.hear({volume});
        runner.hold(f.graph);
        QCOMPARE(f.liveScale(), paused);
    }

    // And it goes on from there, not from where it would have got to.
    f.hear({0.0f});
    runner.advance(f.graph, 0.001);
    QVERIFY2(f.liveScale() < paused && f.liveScale() > paused - 0.01,
             qPrintable(QString::number(f.liveScale())));
}

void TestGraph::editsToALinkShowWhileHeld()
{
    // Pausing on a hit is how somebody sets a link up, so everything about it still has to
    // answer: both ends, the range, and a link made only now.
    DriveFixture f;
    Drive *d = f.driveScale();
    d->setProperty("loudest", 2.0);
    DriveRunner runner;
    f.hear({0.5f});
    runner.advance(f.graph, 1.0 / 60.0);
    QCOMPARE(f.liveScale(), 1.5);
    f.hear({0.4f}); // it has drifted since; only a new link may take any notice

    d->setProperty("loudest", 3.0);
    runner.hold(f.graph);
    QCOMPARE(f.liveScale(), 2.0);
    f.target()->setProperty("scale", 2.0);
    runner.hold(f.graph);
    QCOMPARE(f.liveScale(), 2.5);
    d->setProperty("loudAt", 0.5);
    runner.hold(f.graph);
    QCOMPARE(f.liveScale(), 3.0);
    d->setProperty("loudAt", 1.0);
    runner.hold(f.graph);
    QCOMPARE(f.liveScale(), 2.5);

    Drive *turn = f.graph.addDrive(f.separator, f.transform, QStringLiteral("rotation"));
    turn->setProperty("loudest", 10.0);
    runner.hold(f.graph);
    const auto rotation = [&f] {
        return f.target()->live()->value(QStringLiteral("rotation")).toDouble();
    };
    QVERIFY2(close(rotation(), 4.0), qPrintable(QString::number(rotation())));

    // A link handed to another source follows that one, held or not.
    f.graph.addDrive(f.audio, f.transform, QStringLiteral("rotation"));
    runner.hold(f.graph);
    QCOMPARE(rotation(), 0.0);
}

QTEST_MAIN(TestGraph)
#include "tst_graph.moc"
