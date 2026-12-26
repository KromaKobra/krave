#include "NodeGraph.h"
#include "NodePorts.h"
#include "RenderList.h"

#include <QDir>
#include <QGuiApplication>
#include <QImage>
#include <QMatrix4x4>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickItemGrabResult>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QSet>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace mv;

namespace {

QStringList warnings;
QtMessageHandler previousHandler = nullptr;

void collect(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    if (type != QtDebugMsg && type != QtInfoMsg && message.contains(QLatin1String(".qml")))
        warnings << message;
    previousHandler(type, context, message);
}

/// The canvas at preview size, drawing `graph`. Null if it did not load; `warnings` says why.
std::unique_ptr<QQuickItem> makeCanvas(QQmlEngine &engine, NodeGraph &graph)
{
    QQmlComponent component(&engine);
    component.loadFromModule("krave.canvas", "VisualizerCanvas");
    std::unique_ptr<QObject> object(component.create());
    auto *canvas = qobject_cast<QQuickItem *>(object.get());
    if (!canvas) {
        warnings << component.errorString();
        return nullptr;
    }
    object.release();
    canvas->setSize(QSizeF(320, 180));
    canvas->setProperty("layers", QVariant::fromValue(graph.renderList()));
    return std::unique_ptr<QQuickItem>(canvas);
}

/// The LayerFrame drawing entry `layer` of the render list, or null. Each sits in a Loader
/// whose z is its place in the list; a layer that failed to load is an empty Loader, not an
/// error from the canvas.
QQuickItem *frameAt(QQuickItem *canvas, int layer)
{
    const auto children = canvas->childItems();
    for (QQuickItem *child : children) {
        if (child->inherits("QQuickLoader") && int(child->z()) == layer)
            return qobject_cast<QQuickItem *>(qvariant_cast<QObject *>(child->property("item")));
    }
    return nullptr;
}

/// A graph holding one node of `type`, id 3, feeding the output.
void graphOf(NodeGraph &graph, const char *type)
{
    graph.resetNodes({NodeGraph::createNode(QStringLiteral("output"), 1),
                      NodeGraph::createNode(QStringLiteral("audio"), 2),
                      NodeGraph::createNode(QString::fromLatin1(type), 3)},
                     {{3, 1, QStringLiteral("visual")}});
}

/// The first item of `className` at or below `root`, or null.
QQuickItem *itemOf(QQuickItem *root, const char *className)
{
    if (root->inherits(className))
        return root;
    const auto children = root->childItems();
    for (QQuickItem *child : children) {
        if (QQuickItem *found = itemOf(child, className))
            return found;
    }
    return nullptr;
}

/// What VisualizerCanvas.layerItem(row) gives, copied by itself at the canvas's own size.
QImage copyOf(QQuickItem *canvas, int row)
{
    QQuickItem *item = nullptr;
    QMetaObject::invokeMethod(canvas, "layerItem", Q_RETURN_ARG(QQuickItem *, item), Q_ARG(int, row));
    if (!item)
        return {};
    const auto grab = item->grabToImage(QSize(320, 180));
    if (!grab)
        return {};
    QSignalSpy ready(grab.data(), &QQuickItemGrabResult::ready);
    return ready.wait() ? grab->image() : QImage();
}

/// An 8 x 8 red square on disk, as the url an image node takes.
QUrl writePicture(const QTemporaryDir &dir)
{
    const QString path = dir.filePath(QStringLiteral("picture.png"));
    QImage image(8, 8, QImage::Format_RGB32);
    image.fill(Qt::red);
    return image.save(path) ? QUrl::fromLocalFile(path) : QUrl();
}

} // namespace

/// The picture, alone: gui/canvas with no Quilt, no theme and no editor, which is how
/// the exporter uses it.
///
/// What makes that a test is the link line in CMakeLists.txt. This program contains
/// krave.canvas and no other QML module of ours, so a canvas file that imports Quilt or
/// `krave` cannot load here, though it would in the app.
class TestCanvas : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init()
    {
        // Here and not in main(): QTest installs a handler of its own first.
        previousHandler = qInstallMessageHandler(collect);
        warnings.clear();
    }
    void cleanup() { qInstallMessageHandler(previousHandler); }

    void drawsEveryVisualNodeByItself();
    void scaleMultipliesBothAxes();
    void stackedBlursNestOneLevelEach();
    void everyDrivableSettingIsReadLive();
    void everyDrivableSettingMovesThePicture_data();
    void everyDrivableSettingMovesThePicture();
    void aLiveValueMovesThePicture();
    void aDrivenImageDecodesOnce();
    void aHiddenLayerCanStillBeCopied();
    void aCopyHasTheWholePlacement();
    void aDeletedNodeIsNotRead_data();
    void aDeletedNodeIsNotRead();
};

void TestCanvas::drawsEveryVisualNodeByItself()
{
    QTemporaryDir dir;
    const QUrl picture = writePicture(dir);
    QVERIFY(!picture.isEmpty());

    // Merged one over another, so that all of them reach the output whatever inputs they
    // have; then blurred and moved, for the files that do that. From the port table, so a
    // new visual node is covered without being listed.
    NodeGraph graph;
    graph.resetNodes({NodeGraph::createNode(QStringLiteral("output"), 1),
                      NodeGraph::createNode(QStringLiteral("audio"), 2)},
                     {});
    int below = 0;
    int visualTypes = 0;
    for (const NodeTypeSpec &spec : allNodeTypes()) {
        if (!spec.visual)
            continue;
        ++visualTypes;
        const int id = graph.addNode(spec.typeId, 0, 0);
        if (spec.typeId == QLatin1String("image"))
            graph.nodeById(id)->setProperty("source", picture);
        graph.nodeById(id)->setProperty("blendMode", QStringLiteral("screen"));
        const int merge = graph.addNode(QStringLiteral("merge"), 0, 0);
        QVERIFY(below == 0 || graph.link(below, merge, QStringLiteral("background")));
        QVERIFY(graph.link(id, merge, QStringLiteral("foreground")));
        below = merge;
    }
    for (const char *type : {"blur", "transform"}) {
        const int id = graph.addNode(QString::fromLatin1(type), 0, 0);
        QVERIFY(graph.link(below, id, QStringLiteral("visual")));
        below = id;
    }
    QVERIFY(graph.link(below, 1, QStringLiteral("visual")));
    QCOMPARE(graph.renderList()->rowCount(), visualTypes);

    QQmlEngine engine;
    const auto canvas = makeCanvas(engine, graph);
    QVERIFY2(canvas, qPrintable(warnings.join(QLatin1Char('\n'))));
    for (int layer = 0; layer < visualTypes; ++layer)
        QVERIFY(frameAt(canvas.get(), layer));
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join(QLatin1Char('\n'))));
}

void TestCanvas::scaleMultipliesBothAxes()
{
    NodeGraph graph;
    graph.resetNodes({NodeGraph::createNode(QStringLiteral("output"), 1),
                      NodeGraph::createNode(QStringLiteral("background"), 2),
                      NodeGraph::createNode(QStringLiteral("transform"), 3),
                      NodeGraph::createNode(QStringLiteral("audio"), 4)},
                     {{2, 3, QStringLiteral("visual")}, {3, 1, QStringLiteral("visual")}});
    Node *transform = graph.nodeById(3);
    transform->setProperty("scale", 1.5);
    transform->setProperty("scaleX", 2.0);

    QQmlEngine engine;
    const auto canvas = makeCanvas(engine, graph);
    QVERIFY(canvas);
    QVariant matrix;
    QVERIFY(QMetaObject::invokeMethod(frameAt(canvas.get(), 0), "composedMatrix",
                                      Q_RETURN_ARG(QVariant, matrix)));
    QCOMPARE(matrix.value<QMatrix4x4>()(0, 0), 3.0f);
    QCOMPARE(matrix.value<QMatrix4x4>()(1, 1), 1.5f);
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join(QLatin1Char('\n'))));
}

void TestCanvas::stackedBlursNestOneLevelEach()
{
    // BlurChain loads itself, so a level that is unsure of its depth loads another, and that
    // one another, until the engine runs out of stack. Three, so that a level which was itself
    // loaded has one to load too.
    NodeGraph graph;
    graph.resetNodes({NodeGraph::createNode(QStringLiteral("output"), 1),
                      NodeGraph::createNode(QStringLiteral("audio"), 2),
                      NodeGraph::createNode(QStringLiteral("blur"), 3),
                      NodeGraph::createNode(QStringLiteral("blur"), 4),
                      NodeGraph::createNode(QStringLiteral("blur"), 5),
                      NodeGraph::createNode(QStringLiteral("background"), 6)},
                     {{6, 3, QStringLiteral("visual")},
                      {3, 4, QStringLiteral("visual")},
                      {4, 5, QStringLiteral("visual")},
                      {5, 1, QStringLiteral("visual")}});

    QQmlEngine engine;
    const auto canvas = makeCanvas(engine, graph);
    QVERIFY(canvas);
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join(QLatin1Char('\n'))));

    // Up from the layer itself, so what is found is what it is drawn through.
    const auto *box = frameAt(canvas.get(), 0)->property("box").value<QQuickItem *>();
    QVERIFY(box);
    QList<int> passedThrough;
    for (const QQuickItem *item = box->parentItem(); item; item = item->parentItem()) {
        if (!item->property("effects").isValid())
            continue; // not a BlurChain
        const auto *node = item->property("node").value<Node *>();
        passedThrough << (node ? node->nodeId() : 0);
    }
    QCOMPARE(passedThrough, (QList<int>{3, 4, 5})); // the first blur wired is the innermost
}

void TestCanvas::everyDrivableSettingIsReadLive()
{
    // A view that reads the setting itself looks right in every way until somebody links
    // that setting to the music, and then it silently does not move. So this reads the QML.
    QSet<QString> settings;
    for (const NodeTypeSpec &spec : allNodeTypes()) {
        const std::unique_ptr<Node> node(NodeGraph::createNode(spec.typeId));
        const QStringList drivable = node->drivableSettings();
        settings.unite(QSet<QString>(drivable.begin(), drivable.end()));
    }
    QVERIFY(settings.contains(QStringLiteral("scale")));

    QString code;
    const QDir canvasDir(QStringLiteral(MV_CANVAS_DIR));
    const QStringList files = canvasDir.entryList({QStringLiteral("*.qml")}, QDir::Files);
    for (const QString &name : files) {
        QFile file(canvasDir.filePath(name));
        QVERIFY(file.open(QIODevice::ReadOnly));
        code += QString::fromUtf8(file.readAll());
    }
    code.remove(QRegularExpression(QStringLiteral("//[^\n]*")));
    QVERIFY(!code.isEmpty());

    for (const QString &s : std::as_const(settings)) {
        const QRegularExpression raw(QStringLiteral("\\b(layerData|node|t)\\.%1\\b").arg(s));
        const QRegularExpression live(QStringLiteral("\\blive\\.%1\\b").arg(s));
        QVERIFY2(!code.contains(raw), qPrintable(s + QStringLiteral(" is read past its live value")));
        QVERIFY2(code.contains(live), qPrintable(s + QStringLiteral(" is not drawn")));
    }
}

void TestCanvas::everyDrivableSettingMovesThePicture_data()
{
    QTest::addColumn<QString>("type");
    QTest::addColumn<QString>("setting");
    for (const NodeTypeSpec &spec : allNodeTypes()) {
        const std::unique_ptr<Node> node(NodeGraph::createNode(spec.typeId));
        const QStringList drivable = node->drivableSettings();
        for (const QString &s : drivable)
            QTest::newRow(qPrintable(spec.typeId + QLatin1Char(' ') + s)) << spec.typeId << s;
    }
}

void TestCanvas::everyDrivableSettingMovesThePicture()
{
    // The case above finds the live value being read. This one finds it being used, by
    // looking at the picture.
    if (QGuiApplication::platformName() == QLatin1String("offscreen"))
        QSKIP("the blur and the blend modes are shaders, which need a display");

    QFETCH(QString, type);
    QFETCH(QString, setting);

    // Sharp edges all over and no two parts alike, so that whatever moves, crops, turns or
    // blurs it shows.
    QTemporaryDir dir;
    QImage picture(320, 180, QImage::Format_RGB32);
    for (int y = 0; y < picture.height(); ++y) {
        for (int x = 0; x < picture.width(); ++x)
            picture.setPixel(x, y, qRgb(x / 16 % 2 * 255, y / 12 % 2 * 255, (x + y) / 2));
    }
    const QString path = dir.filePath(QStringLiteral("picture.png"));
    QVERIFY(picture.save(path));

    const bool draws = type != QLatin1String("transform") && type != QLatin1String("blur");
    NodeGraph graph;
    if (draws) {
        graphOf(graph, qPrintable(type));
    } else {
        graph.resetNodes({NodeGraph::createNode(QStringLiteral("output"), 1),
                          NodeGraph::createNode(QStringLiteral("audio"), 2),
                          NodeGraph::createNode(type, 3),
                          NodeGraph::createNode(QStringLiteral("image"), 4)},
                         {{4, 3, QStringLiteral("visual")}, {3, 1, QStringLiteral("visual")}});
    }
    Node *node = graph.nodeById(3);
    Node *layer = graph.nodeById(draws ? 3 : 4);

    // Everything on that a setting could need before it makes a difference.
    layer->setProperty("source", QUrl::fromLocalFile(path));
    layer->setProperty("color", QColor(Qt::red)); // a background's own is nearly black
    layer->setProperty("sizeW", 0.6);
    layer->setProperty("sizeH", 0.6);
    for (const char *flag : {"gaussianEnabled", "chromaBlurEnabled", "chromaSplitEnabled", "maskEnabled"})
        node->setProperty(flag, true);
    if (!draws)
        node->setProperty("rotation", 30.0); // a pivot is nothing without a turn to make
    if (auto *spectrum = qobject_cast<SpectrumNode *>(node)) {
        spectrum->setProperty("orientation", setting == QLatin1String("innerRadius")
                                                 ? QStringLiteral("radial")
                                                 : QStringLiteral("linear"));
        SpectrumFrame frame;
        frame.bands = {0.0f, 0.9f, 0.5f, 0.7f, 0.2f, 0.4f, 0.8f, 0.1f};
        spectrum->takeFrame(frame);
    }

    QQmlEngine engine;
    QQuickWindow window;
    window.setColor(Qt::black);
    window.resize(320, 180);
    const auto canvas = makeCanvas(engine, graph);
    QVERIFY(canvas);
    canvas->setParentItem(window.contentItem());
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    if (const QQuickItem *image = itemOf(frameAt(canvas.get(), 0), "QQuickImage"))
        QTRY_COMPARE(image->property("status").toInt(), 1);

    const QImage before = window.grabWindow();
    QVERIFY(!before.isNull());
    QCOMPARE(window.grabWindow(), before); // or a difference would mean nothing

    const double rest = node->property(qPrintable(setting)).toDouble();
    const double to = setting.endsWith(QLatin1String("otation")) ? rest + 20.0
                    : rest >= 0.5                                ? rest * 0.5
                                                                 : rest + 0.3;
    node->setDriven(setting, to);
    node->setLive(setting, to);
    QVERIFY(window.grabWindow() != before);
    QCOMPARE(node->property(qPrintable(setting)).toDouble(), rest);
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join(QLatin1Char('\n'))));
}

void TestCanvas::aHiddenLayerCanStillBeCopied()
{
    // A hidden node has a picture on its card, and the exporter must not see it.
    if (QGuiApplication::platformName() == QLatin1String("offscreen"))
        QSKIP("copying an item needs a display");
    NodeGraph graph;
    graphOf(graph, "background");
    graph.nodeById(3)->setProperty("color", QColor(Qt::red));
    graph.nodeById(3)->setProperty("layerVisible", false);

    QQmlEngine engine;
    QQuickWindow window;
    window.resize(320, 180);
    const auto canvas = makeCanvas(engine, graph);
    QVERIFY(canvas);
    canvas->setProperty("canvasColor", QColor(Qt::black));
    canvas->setParentItem(window.contentItem());
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    QCOMPARE(window.grabWindow().pixelColor(160, 90), QColor(Qt::black));
    QCOMPARE(copyOf(canvas.get(), 0).pixelColor(160, 90), QColor(Qt::red));
    // Copying it did not bring it back.
    QCOMPARE(window.grabWindow().pixelColor(160, 90), QColor(Qt::black));
    QVERIFY(copyOf(canvas.get(), 1).isNull());

    graph.nodeById(3)->setProperty("layerVisible", true);
    QCOMPARE(window.grabWindow().pixelColor(160, 90), QColor(Qt::red));
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join(QLatin1Char('\n'))));
}

void TestCanvas::aCopyHasTheWholePlacement()
{
    // What an item is a texture of leaves out the item's own transform, and a Transform
    // node's is on the root of the layer.
    if (QGuiApplication::platformName() == QLatin1String("offscreen"))
        QSKIP("copying an item needs a display");
    NodeGraph graph;
    graph.resetNodes({NodeGraph::createNode(QStringLiteral("output"), 1),
                      NodeGraph::createNode(QStringLiteral("audio"), 2),
                      NodeGraph::createNode(QStringLiteral("transform"), 3),
                      NodeGraph::createNode(QStringLiteral("background"), 4)},
                     {{4, 3, QStringLiteral("visual")}, {3, 1, QStringLiteral("visual")}});
    graph.nodeById(3)->setProperty("scale", 0.5);
    graph.nodeById(4)->setProperty("color", QColor(Qt::red));

    QQmlEngine engine;
    QQuickWindow window;
    window.resize(320, 180);
    const auto canvas = makeCanvas(engine, graph);
    QVERIFY(canvas);
    canvas->setParentItem(window.contentItem());
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    const QImage copy = copyOf(canvas.get(), 0);
    QCOMPARE(copy.pixelColor(160, 90), QColor(Qt::red));
    QCOMPARE(copy.pixelColor(85, 50), QColor(Qt::red));
    QCOMPARE(copy.pixelColor(75, 40).alpha(), 0);
}

void TestCanvas::aLiveValueMovesThePicture()
{
    NodeGraph graph;
    graphOf(graph, "background");
    Node *node = graph.nodeById(3);

    QQmlEngine engine;
    const auto canvas = makeCanvas(engine, graph);
    QVERIFY(canvas);
    auto *box = frameAt(canvas.get(), 0)->property("box").value<QQuickItem *>();
    QVERIFY(box);
    QCOMPARE(box->width(), 320.0);

    node->setDriven("sizeW", 1.0);
    node->setLive("sizeW", 0.5);
    QCOMPARE(box->width(), 160.0);
    QCOMPARE(node->property("sizeW").toReal(), 1.0);
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join(QLatin1Char('\n'))));
}

void TestCanvas::aDrivenImageDecodesOnce()
{
    // sourceSize is what makes Image read the file again, so while a link moves the size or
    // the crop it has to stay put -- at whatever the bigger end of the link needs.
    QTemporaryDir dir;
    NodeGraph graph;
    graphOf(graph, "image");
    Node *node = graph.nodeById(3);
    node->setProperty("source", writePicture(dir));

    QQmlEngine engine;
    const auto canvas = makeCanvas(engine, graph);
    QVERIFY(canvas);
    const QQuickItem *image = itemOf(frameAt(canvas.get(), 0), "QQuickImage");
    QVERIFY(image);
    const auto decodedWidth = [image] { return image->property("sourceSize").toSize().width(); };
    QCOMPARE(decodedWidth(), 320);

    node->setDriven("sizeW", 1.5);
    QCOMPARE(decodedWidth(), 480); // 1.5 x 320
    node->setLive("sizeW", 1.25);
    QCOMPARE(image->width(), 400.0);
    QCOMPARE(decodedWidth(), 480);
    node->setDriven("cropW", 0.5);
    QCOMPARE(decodedWidth(), 960);
    node->setLive("cropW", 0.75);
    QCOMPARE(decodedWidth(), 960);
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join(QLatin1Char('\n'))));
}

void TestCanvas::aDeletedNodeIsNotRead_data()
{
    QTest::addColumn<QString>("type");
    QTest::addColumn<QString>("role");
    for (const NodeTypeSpec &spec : allNodeTypes()) {
        if (spec.visual)
            QTest::newRow(qPrintable(spec.typeId)) << spec.typeId << QStringLiteral("layerData");
    }
    QTest::newRow("transform") << QStringLiteral("transform") << QStringLiteral("layerTransforms");
    QTest::newRow("blur") << QStringLiteral("blur") << QStringLiteral("layerEffects");
}

void TestCanvas::aDeletedNodeIsNotRead()
{
    // Opening another project deletes the nodes and replaces the layers, and a binding may
    // run between the two. A var goes back to null when its node is deleted. An entry in a
    // list does not: it becomes an object whose every property is undefined, `live` too.
    QFETCH(QString, type);
    QFETCH(QString, role);
    NodeGraph graph;
    graphOf(graph, role == QLatin1String("layerData") ? qPrintable(type) : "background");

    QQmlEngine engine;
    const auto canvas = makeCanvas(engine, graph);
    QVERIFY(canvas);
    QQuickItem *frame = frameAt(canvas.get(), 0);
    QVERIFY(frame);

    Node *node = NodeGraph::createNode(type);
    for (const char *flag : {"gaussianEnabled", "chromaBlurEnabled", "chromaSplitEnabled", "maskEnabled"})
        node->setProperty(flag, true);
    // From QML, as VisualizerCanvas does it: a var that is written from C++ instead does not
    // notice its object going.
    QQmlEngine::setObjectOwnership(node, QQmlEngine::CppOwnership);
    const QJSValue assign = engine.evaluate(QStringLiteral(
        "(function(frame, role, node) { frame[role] = role === 'layerData' ? node : [node] })"));
    const QJSValue done = assign.call({engine.newQObject(frame), role, engine.newQObject(node)});
    QVERIFY2(!done.isError(), qPrintable(done.toString()));
    delete node;
    canvas->setSize(QSizeF(640, 360)); // which every one of those bindings depends on
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join(QLatin1Char('\n'))));
}

QTEST_MAIN(TestCanvas)
#include "tst_canvas.moc"
