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

bool lit(const QImage &image, int x, int y)
{
    return image.valid(x, y) && image.pixelColor(x, y).value() > 90;
}

/// How two pictures of the same spectrum differ. Whatever is lit in one should have something
/// lit within two pixels in the other, both ways round. Not spot for spot: a ring's bars are
/// rectangles and stand apart at the rim, and no two ways of drawing share their soft edges.
struct Difference
{
    int covered = 0; ///< spots lit in `drawn`
    int extra = 0;   ///< of those, with nothing near them in `expected`
    int lost = 0;    ///< and the other way round
};

Difference differenceOf(const QImage &drawn, const QImage &expected)
{
    Difference found;
    for (int y = 0; y < drawn.height(); ++y) {
        for (int x = 0; x < drawn.width(); ++x) {
            const bool inDrawn = lit(drawn, x, y);
            found.covered += inDrawn;
            if (inDrawn == lit(expected, x, y))
                continue;
            bool near = false;
            for (int i = 0; i < 25 && !near; ++i)
                near = lit(inDrawn ? expected : drawn, x + i % 5 - 2, y + i / 5 - 2);
            (inDrawn ? found.extra : found.lost) += !near;
        }
    }
    return found;
}

/// How high a shape on the bottom edge stands at `x`, in pixels.
int heightAt(const QImage &image, int x)
{
    int y = 0;
    while (y < image.height() && image.pixelColor(x, y).value() < 128)
        ++y;
    return image.height() - y;
}

/// Round white bars on the whole of a 320 x 180 window: 18 px high at rest, 180 at most, corners
/// of 10 px. On an arc, but one that strays under two pixels from a straight line. Eight of them
/// have slots of 40 px, so bar 3 stands in the middle of 120 to 160.
struct RoundBars
{
    NodeGraph graph;
    SpectrumNode *spectrum = nullptr;
    QQmlEngine engine;
    QQuickWindow window;
    std::unique_ptr<QQuickItem> canvas;

    /// Whether there is a window to look at now.
    bool show(double width)
    {
        graphOf(graph, "spectrum");
        spectrum = qobject_cast<SpectrumNode *>(graph.nodeById(3));
        for (const auto &[name, value] : std::initializer_list<std::pair<const char *, QVariant>>{
                 {"arc", 0.01}, {"barsMatchArc", true}, {"roundCorners", true}, {"minHeight", 0.1},
                 {"maxHeight", 1.0}, {"barWidthRatio", width}, {"cornerRadius", 10.0},
                 {"colorMode", QStringLiteral("solid")}, {"colorA", QColor(Qt::white)},
                 {"posX", 0.5}, {"posY", 0.5}, {"sizeW", 1.0}, {"sizeH", 1.0}}) {
            if (!spectrum->setProperty(name, value))
                return false;
        }
        window.setColor(Qt::black);
        window.resize(320, 180);
        canvas = makeCanvas(engine, graph);
        if (!canvas)
            return false;
        canvas->setProperty("canvasColor", QColor(Qt::black));
        canvas->setParentItem(window.contentItem());
        window.show();
        return QTest::qWaitForWindowExposed(&window);
    }

    QImage draw(const QList<float> &bands)
    {
        SpectrumFrame frame;
        frame.bands = bands;
        spectrum->takeFrame(frame);
        return window.grabWindow().scaled(320, 180).convertToFormat(QImage::Format_RGB32);
    }
};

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
    void cornersKeepTheirShareOfThePicture();
    void aCurveStandsWhereTheBarsWould_data();
    void aCurveStandsWhereTheBarsWould();
    void fluidBarsAreRoundAndFlowOutOfTheGround();
    void roundBarsStandWhereSquareOnesDo_data();
    void roundBarsStandWhereSquareOnesDo();
    void roundCornersRoundTheTops();
    void touchingBarsRoundInwardToo();
    void aStepOfAnyHeightLeavesNoLine();
    void touchingBarsAreOneShape();
    void roundBarsTakeAnyValue();
    void barsPastTheirBoxAreNotCutOff_data();
    void barsPastTheirBoxAreNotCutOff();
    void aThinGapIsAsDarkAsItIsWide();
    void aWiggleMovesLayersAndGroups();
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
    if (auto *placed = qobject_cast<PlacedNode *>(node))
        placed->wiggleTo(1.0); // an amount of no motion is no motion
    if (auto *spectrum = qobject_cast<SpectrumNode *>(node)) {
        if (setting == QLatin1String("melt"))
            spectrum->setProperty("shape", QStringLiteral("fluid"));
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

void TestCanvas::cornersKeepTheirShareOfThePicture()
{
    // Corner radius is the one setting in pixels, and those are pixels of the project's canvas.
    // Drawn as they are, a small preview has rounder corners than the video it is a preview of.
    NodeGraph graph;
    graphOf(graph, "spectrum");
    auto *spectrum = qobject_cast<SpectrumNode *>(graph.nodeById(3));
    spectrum->setProperty("cornerRadius", 24.0);
    spectrum->setProperty("arc", 0.3);
    SpectrumFrame frame;
    frame.bands = {0.0f, 0.9f, 0.5f, 0.7f, 0.2f, 0.4f, 0.8f, 0.1f};
    spectrum->takeFrame(frame);

    QQmlEngine engine;
    const auto canvas = makeCanvas(engine, graph);
    QVERIFY(canvas);
    // Of every bar there is: the straight row and the ring are there too, hidden by the arc.
    const auto radii = [&canvas] {
        QSet<double> found;
        int bars = 0;
        QList<QQuickItem *> items{frameAt(canvas.get(), 0)};
        while (!items.isEmpty()) {
            const QQuickItem *item = items.takeLast();
            items << item->childItems();
            if (item->inherits("QQuickRectangle") && item->property("radius").toDouble() > 0) {
                found << item->property("radius").toDouble();
                ++bars;
            }
        }
        // Eight in each of the three, and each has one for the other direction.
        return bars == 48 ? found : QSet<double>{-1.0};
    };

    canvas->setProperty("projectHeight", 1080.0);
    QCOMPARE(radii(), QSet<double>{4.0});
    canvas->setSize(QSizeF(1920, 1080));
    QCOMPARE(radii(), QSet<double>{24.0});
    // One that was not told what they are pixels of takes them for its own.
    canvas->setProperty("projectHeight", 0.0);
    canvas->setSize(QSizeF(320, 180));
    QCOMPARE(radii(), QSet<double>{24.0});
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join(QLatin1Char('\n'))));
}

void TestCanvas::aCurveStandsWhereTheBarsWould_data()
{
    QTest::addColumn<QString>("orientation");
    QTest::addColumn<double>("arc");
    QTest::addColumn<bool>("mirrored");
    QTest::addColumn<bool>("up");
    QTest::newRow("straight") << "linear" << 0.0 << false << true;
    QTest::newRow("hanging") << "linear" << 0.0 << false << false;
    QTest::newRow("both ways") << "linear" << 0.0 << true << true;
    QTest::newRow("dome") << "linear" << 0.6 << false << true;
    QTest::newRow("dome, hanging") << "linear" << 0.6 << false << false;
    QTest::newRow("dome, both ways") << "linear" << 0.6 << true << true;
    QTest::newRow("bowl") << "linear" << -0.6 << false << true;
    QTest::newRow("bowl, hanging") << "linear" << -0.6 << false << false;
    QTest::newRow("ring") << "radial" << 0.0 << false << true;
    QTest::newRow("ring, both ways") << "radial" << 0.0 << true << true;
}

void TestCanvas::aCurveStandsWhereTheBarsWould()
{
    // The curve's geometry is written out a second time, in a shader. So this draws the same
    // levels both ways, with bars wide enough to leave no gaps, and compares the pictures.
    if (QGuiApplication::platformName() == QLatin1String("offscreen"))
        QSKIP("a curve is a shader, which needs a display");

    QFETCH(QString, orientation);
    QFETCH(double, arc);
    QFETCH(bool, mirrored);
    QFETCH(bool, up);

    NodeGraph graph;
    graphOf(graph, "spectrum");
    auto *spectrum = qobject_cast<SpectrumNode *>(graph.nodeById(3));
    for (const auto &[name, value] : std::initializer_list<std::pair<const char *, QVariant>>{
             {"orientation", orientation}, {"arc", arc}, {"mirrorBars", mirrored},
             {"growUpward", up}, {"innerRadius", 0.4}, {"minHeight", 0.0}, {"maxHeight", 1.0},
             {"barWidthRatio", 1.0}, {"cornerRadius", 0.0}, {"barsMatchArc", true},
             {"colorMode", QStringLiteral("gradient")}, {"colorA", QColor(255, 60, 60)},
             {"colorB", QColor(60, 60, 255)}, {"posX", 0.5}, {"posY", 0.5},
             {"sizeW", 0.6}, {"sizeH", orientation == QLatin1String("radial") ? 0.9 : 0.3}}) {
        QVERIFY2(spectrum->setProperty(name, value), name);
    }
    // Louder from one end to the other, so a curve drawn backwards is not the same picture.
    // The steps are under a pixel, or bars would be a staircase and the curve not.
    SpectrumFrame frame;
    for (int i = 0; i < 64; ++i)
        frame.bands << 0.3f + 0.5f * float(i) / 63.0f;
    spectrum->takeFrame(frame);

    QQmlEngine engine;
    QQuickWindow window;
    window.setColor(Qt::black);
    window.resize(320, 180);
    const auto canvas = makeCanvas(engine, graph);
    QVERIFY(canvas);
    canvas->setParentItem(window.contentItem());
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    const auto drawnAs = [&](const char *shape) {
        spectrum->setProperty("shape", QString::fromLatin1(shape));
        return window.grabWindow().convertToFormat(QImage::Format_RGB32);
    };
    const QImage bars = drawnAs("bars");
    const QImage curve = drawnAs("curve");
    QCOMPARE(curve.size(), bars.size());

    // Which end of the row a spot belongs to. A rim that is half background keeps this.
    const auto redness = [](const QColor &c) { return double(c.red() - c.blue()) / c.value(); };
    int miscoloured = 0;
    for (int y = 0; y < curve.height(); ++y) {
        for (int x = 0; x < curve.width(); ++x) {
            miscoloured += lit(curve, x, y) && lit(bars, x, y)
                && qAbs(redness(curve.pixelColor(x, y)) - redness(bars.pixelColor(x, y))) > 0.2;
        }
    }
    const auto [covered, extra, lost] = differenceOf(curve, bars);
    QVERIFY(covered > 1000);
    // In a ring the quietest bar is next to the loudest, and a curve rounds that step off.
    const int allowed = covered * (orientation == QLatin1String("radial") ? 0.02 : 0.002);
    QVERIFY2(extra <= allowed && lost <= allowed && miscoloured <= allowed,
             qPrintable(QStringLiteral("%1 extra, %2 lost, %3 miscoloured, of %4")
                            .arg(extra).arg(lost).arg(miscoloured).arg(covered)));

    // One loud band among silent ones is a rounded hill: lower than its bar, and nowhere
    // above it. Its top is at two thirds, the most a B-spline gives one value of its four.
    if (orientation == QLatin1String("linear") && arc == 0.0 && up && !mirrored) {
        spectrum->setProperty("sizeW", 1.0);
        spectrum->setProperty("sizeH", 1.0);
        frame.bands = {0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f};
        spectrum->takeFrame(frame);
        const QImage hill = drawnAs("curve");
        const auto inHill = [&](double y) {
            return lit(hill, hill.width() / 2, int(y * hill.height()));
        };
        QVERIFY(!inHill(0.31));
        QVERIFY(inHill(0.36));
        QVERIFY(inHill(0.9));
    }

    // And nothing at all when nothing is plugged in, as with bars.
    spectrum->clearFrame();
    const QImage empty = drawnAs("curve");
    QImage background = empty;
    background.fill(empty.pixelColor(0, 0));
    QCOMPARE(empty, background);
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join(QLatin1Char('\n'))));
}

void TestCanvas::fluidBarsAreRoundAndFlowOutOfTheGround()
{
    if (QGuiApplication::platformName() == QLatin1String("offscreen"))
        QSKIP("fluid bars are a shader, which needs a display");

    // Eight bars over 320 px, each half of its 40 px slot, 18 px of ground and 180 to the top.
    NodeGraph graph;
    graphOf(graph, "spectrum");
    auto *spectrum = qobject_cast<SpectrumNode *>(graph.nodeById(3));
    for (const auto &[name, value] : std::initializer_list<std::pair<const char *, QVariant>>{
             {"shape", QStringLiteral("fluid")}, {"minHeight", 0.1}, {"maxHeight", 1.0},
             {"barWidthRatio", 0.5}, {"melt", 0.0}, {"colorMode", QStringLiteral("solid")},
             {"colorA", QColor(Qt::white)}, {"posX", 0.5}, {"posY", 0.5}, {"sizeW", 1.0},
             {"sizeH", 1.0}}) {
        QVERIFY2(spectrum->setProperty(name, value), name);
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

    const auto draw = [&](const QList<float> &bands) {
        SpectrumFrame frame;
        frame.bands = bands;
        spectrum->takeFrame(frame);
        return window.grabWindow().scaled(320, 180);
    };

    // Silence is a flat line, with nothing of the bars in it.
    const QImage silent = draw({0, 0, 0, 0, 0, 0, 0, 0});
    for (int x = 2; x < 318; ++x)
        QVERIFY2(qAbs(heightAt(silent, x) - 18) <= 1, qPrintable(QString::number(x)));

    // Bars 3 and 4 at half: 18 + 81 px, in the middle of slots that begin at 120 and 160.
    const QImage two = draw({0, 0, 0, 0.5f, 0.5f, 0, 0, 0});
    for (const int middle : {140, 180}) {
        QVERIFY2(qAbs(heightAt(two, middle) - 99) <= 2,
                 qPrintable(QString::number(heightAt(two, middle))));
        // A half circle of 10 px: near its edge it is most of that lower.
        for (const int side : {middle - 9, middle + 8})
            QVERIFY(heightAt(two, side) < 95 && heightAt(two, side) > 85);
    }
    // The valley between is down on the ground in the middle and climbs to either side of it.
    const int valley = heightAt(two, 160);
    QVERIFY2(qAbs(valley - 18) <= 2, qPrintable(QString::number(valley)));
    QVERIFY(heightAt(two, 152) > valley + 2 && heightAt(two, 167) > valley + 2);
    QVERIFY(qAbs(heightAt(two, 60) - 18) <= 1);

    // With melt the ground comes up between them, and the bars are where they were.
    spectrum->setProperty("melt", 0.6);
    const QImage melted = draw({0, 0, 0, 0.5f, 0.5f, 0, 0, 0});
    QVERIFY(heightAt(melted, 160) > valley + 30);
    QVERIFY2(qAbs(heightAt(melted, 140) - 99) <= 2,
             qPrintable(QString::number(heightAt(melted, 140))));
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join(QLatin1Char('\n'))));
}

void TestCanvas::roundBarsStandWhereSquareOnesDo_data()
{
    QTest::addColumn<double>("arc");
    QTest::addColumn<bool>("mirrored");
    QTest::addColumn<bool>("up");
    QTest::addColumn<double>("width");
    for (const double arc : {0.6, -0.6}) {
        for (const char *way : {"up", "hanging", "both ways"}) {
            for (const double width : {0.7, 1.0, 1.2}) {
                QTest::addRow("%s, %s, width %g", arc > 0 ? "dome" : "bowl", way, width)
                    << arc << (qstrcmp(way, "both ways") == 0) << (qstrcmp(way, "hanging") != 0)
                    << width;
            }
        }
    }
}

void TestCanvas::roundBarsStandWhereSquareOnesDo()
{
    // The same bars out of a shader, with no radius to round them by: ticking the box must
    // move nothing.
    if (QGuiApplication::platformName() == QLatin1String("offscreen"))
        QSKIP("round bars are a shader, which needs a display");

    QFETCH(double, arc);
    QFETCH(bool, mirrored);
    QFETCH(bool, up);
    QFETCH(double, width);

    NodeGraph graph;
    graphOf(graph, "spectrum");
    auto *spectrum = qobject_cast<SpectrumNode *>(graph.nodeById(3));
    for (const auto &[name, value] : std::initializer_list<std::pair<const char *, QVariant>>{
             {"arc", arc}, {"mirrorBars", mirrored}, {"growUpward", up}, {"minHeight", 0.0},
             {"maxHeight", 1.0}, {"barWidthRatio", width}, {"cornerRadius", 0.0},
             {"barsMatchArc", true}, {"colorMode", QStringLiteral("gradient")},
             {"colorA", QColor(200, 50, 50)}, {"colorB", QColor(50, 50, 200)},
             {"reactiveBrightness", 0.5}, {"posX", 0.5}, {"posY", 0.5}, {"sizeW", 0.6},
             {"sizeH", 0.3}}) {
        QVERIFY2(spectrum->setProperty(name, value), name);
    }
    // No two neighbours alike, and two at the edge that are left out.
    SpectrumFrame frame;
    frame.bands = {0.9f, 0.9f, 0.3f, 0.8f, 0.5f, 0.95f, 0.2f, 0.6f,
                   0.4f, 1.0f, 0.7f, 0.25f, 0.55f, 0.85f, 0.35f, 0.65f};
    frame.activeFrom = 2;
    spectrum->takeFrame(frame);

    QQmlEngine engine;
    QQuickWindow window;
    window.setColor(Qt::black);
    window.resize(320, 180);
    const auto canvas = makeCanvas(engine, graph);
    QVERIFY(canvas);
    canvas->setProperty("canvasColor", QColor(Qt::black));
    canvas->setParentItem(window.contentItem());
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    const auto drawn = [&](bool round) {
        spectrum->setProperty("roundCorners", round);
        return window.grabWindow().convertToFormat(QImage::Format_RGB32);
    };
    const QImage square = drawn(false);
    const QImage round = drawn(true);
    QVERIFY(itemOf(frameAt(canvas.get(), 0), "QQuickShaderEffect"));
    const auto [covered, extra, lost] = differenceOf(round, square);
    QVERIFY2(covered > 1000 && extra <= covered * 0.002 && lost <= covered * 0.002,
             qPrintable(QStringLiteral("%1 extra, %2 lost, of %3").arg(extra).arg(lost).arg(covered)));

    // The colours too, away from the edges. Not where the bars touch: those are one shape.
    if (width < 1.0) {
        int compared = 0;
        for (int y = 2; y < round.height() - 2; ++y) {
            for (int x = 2; x < round.width() - 2; ++x) {
                // Of the square ones the brightest close by: growing both ways, each is two
                // shapes, with a dark line where their soft edges meet.
                bool within = true;
                QColor b(Qt::black);
                for (int i = 0; i < 25 && within; ++i) {
                    const QPoint at(x + i % 5 - 2, y + i / 5 - 2);
                    within = lit(round, at.x(), at.y()) && lit(square, at.x(), at.y());
                    if (within && square.pixelColor(at).value() > b.value())
                        b = square.pixelColor(at);
                }
                if (!within)
                    continue;
                ++compared;
                const QColor a = round.pixelColor(x, y);
                QVERIFY2(qAbs(a.red() - b.red()) <= 12 && qAbs(a.green() - b.green()) <= 12
                             && qAbs(a.blue() - b.blue()) <= 12,
                         qPrintable(QStringLiteral("%1, %2: %3 and not %4")
                                        .arg(x).arg(y).arg(a.name(), b.name())));
            }
        }
        QVERIFY2(compared > 300, qPrintable(QString::number(compared)));
    }

    // And nothing at all when nothing is plugged in.
    spectrum->clearFrame();
    const QImage empty = drawn(true);
    QImage background = empty;
    background.fill(Qt::black);
    QCOMPARE(empty, background);
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join(QLatin1Char('\n'))));
}

void TestCanvas::roundCornersRoundTheTops()
{
    if (QGuiApplication::platformName() == QLatin1String("offscreen"))
        QSKIP("round bars are a shader, which needs a display");

    RoundBars bars;
    QVERIFY(bars.show(0.5));

    // Bars 3 and 4 at half: 18 + 81 px, from 130 to 150 and from 170 to 190.
    const QImage two = bars.draw({0, 0, 0, 0.5f, 0.5f, 0, 0, 0});
    QVERIFY2(qAbs(heightAt(two, 140) - 99) <= 3, qPrintable(QString::number(heightAt(two, 140))));
    for (const int side : {131, 148}) {
        QVERIFY2(heightAt(two, side) < 97 && heightAt(two, side) > 88,
                 qPrintable(QString::number(heightAt(two, side))));
    }
    QCOMPARE(heightAt(two, 160), 0);                 // a gap, down to the base line
    QVERIFY(two.pixelColor(132, 174).value() > 200); // and square at the bottom

    // A spectrum with no Separator before it is one bar, with no neighbours to ask about.
    const QImage one = bars.draw({0.5f});
    QVERIFY2(qAbs(heightAt(one, 160) - 99) <= 3, qPrintable(QString::number(heightAt(one, 160))));
    QVERIFY2(heightAt(one, 82) <= heightAt(one, 160) - 2 && heightAt(one, 82) > 80,
             qPrintable(QString::number(heightAt(one, 82))));
    QCOMPARE(heightAt(one, 70), 0);
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join(QLatin1Char('\n'))));
}

void TestCanvas::touchingBarsRoundInwardToo()
{
    if (QGuiApplication::platformName() == QLatin1String("offscreen"))
        QSKIP("round bars are a shader, which needs a display");
    RoundBars bars;
    QVERIFY(bars.show(1.0));
    const auto height = [](const QImage &image, int x) {
        return qPrintable(QStringLiteral("%1 high at %2").arg(heightAt(image, x)).arg(x));
    };

    const QImage one = bars.draw({0, 0, 0, 0.5f, 0, 0, 0, 0});
    QVERIFY2(qAbs(heightAt(one, 140) - 99) <= 3, height(one, 140));
    // Rounded outward at the top of its side, and inward at the foot of it.
    for (const int x : {122, 157})
        QVERIFY2(heightAt(one, x) < 98 && heightAt(one, x) > 90, height(one, x));
    for (const int x : {118, 161})
        QVERIFY2(heightAt(one, x) > 21 && heightAt(one, x) < 30, height(one, x));
    QVERIFY2(qAbs(heightAt(one, 104) - 18) <= 2, height(one, 104));

    // Two of nearly one height meet in a soft S, and not in a stair.
    const QImage close = bars.draw({0, 0, 0, 0.5f, 0.55f, 0, 0, 0});
    QVERIFY2(heightAt(close, 180) - heightAt(close, 140) >= 6, height(close, 180));
    for (int x = 141; x <= 180; ++x)
        QVERIFY2(qAbs(heightAt(close, x) - heightAt(close, x - 1)) <= 3, height(close, x));

    // Silence is an even strip, with nothing of the bars in it.
    const QImage silent = bars.draw({0, 0, 0, 0, 0, 0, 0, 0});
    for (int x = 10; x < 310; ++x)
        QVERIFY2(qAbs(heightAt(silent, x) - 18) <= 2, height(silent, x));

    // Wider than its slot, a bar reaches over a shorter neighbour: to 116 here.
    bars.spectrum->setProperty("barWidthRatio", 1.2);
    const QImage wide = bars.draw({0, 0, 0, 0.5f, 0, 0, 0, 0});
    QVERIFY2(heightAt(wide, 118) > 80, height(wide, 118));
    QVERIFY2(heightAt(wide, 113) > 21 && heightAt(wide, 113) < 40, height(wide, 113));
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join(QLatin1Char('\n'))));
}

void TestCanvas::aStepOfAnyHeightLeavesNoLine()
{
    // A step is drawn one way when it is two corners high and another when it is lower. Right
    // where the two meet, a distance that is only good near the outline comes near 0 all the way
    // up and down the side as well: a faint line in the sky, and a dark one through the bars.
    if (QGuiApplication::platformName() == QLatin1String("offscreen"))
        QSKIP("round bars are a shader, which needs a display");
    RoundBars bars;
    QVERIFY(bars.show(1.0));
    for (int drop = 0; drop < 44; ++drop) {
        // Eighths of a pixel around the 20 where it changes, and whole ones around those.
        const double pixels = drop < 24 ? drop : 18.5 + (drop - 24) / 8.0;
        const float high = 0.3f + float(pixels / 162.0);
        const QImage step = bars.draw({0.3f, 0.3f, high, high, 0.3f, 0.3f, high, high});
        for (int x = 10; x < 310; ++x) {
            int low = 180;
            int top = 0;
            for (int near = x - 3; near <= x + 3; ++near) {
                low = qMin(low, heightAt(step, near));
                top = qMax(top, heightAt(step, near));
            }
            for (int up = 3; up < 178; ++up) {
                const int seen = step.pixelColor(x, 179 - up).value();
                QVERIFY2((up >= low - 3 || seen >= 250) && (up <= top + 3 || seen <= 5),
                         qPrintable(QStringLiteral("%1 at %2, %3 up, with a step of %4")
                                        .arg(seen).arg(x).arg(up).arg(pixels)));
            }
        }
    }
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join(QLatin1Char('\n'))));
}

void TestCanvas::touchingBarsAreOneShape()
{
    if (QGuiApplication::platformName() == QLatin1String("offscreen"))
        QSKIP("round bars are a shader, which needs a display");
    RoundBars bars;
    QVERIFY(bars.show(1.0));

    // See through it, and there is no line where two bars meet and nothing drawn twice.
    const QList<float> uneven{0.2f, 0.9f, 0.4f, 0.45f, 0.7f, 0, 0.3f, 0.6f};
    for (const double width : {1.0, 1.2}) {
        bars.spectrum->setProperty("barWidthRatio", width);
        bars.spectrum->setProperty("colorA", QColor(Qt::white));
        const QImage solid = bars.draw(uneven);
        bars.spectrum->setProperty("colorA", QColor(255, 255, 255, 128));
        const QImage half = bars.draw(uneven);
        for (int x = 10; x < 310; ++x) {
            // Three pixels in from the outline, sideways too: some of it runs straight up.
            int top = 180;
            for (int near = x - 3; near <= x + 3; ++near)
                top = qMin(top, heightAt(solid, near));
            for (int up = 3; up < top - 3; ++up) {
                const int seen = half.pixelColor(x, 179 - up).value();
                QVERIFY2(qAbs(seen - 128) <= 3, qPrintable(QStringLiteral("%1 at %2, %3 up, width %4")
                                                               .arg(seen).arg(x).arg(up).arg(width)));
            }
        }
    }

    // Each bar's own colour in its middle, brightness and all, and a blend on the way.
    bars.spectrum->setProperty("barWidthRatio", 1.0);
    bars.spectrum->setProperty("colorMode", QStringLiteral("gradient"));
    bars.spectrum->setProperty("colorA", QColor(200, 50, 50));
    bars.spectrum->setProperty("colorB", QColor(50, 50, 200));
    bars.spectrum->setProperty("reactiveBrightness", 0.3);
    const QImage joined = bars.draw(uneven);
    bars.spectrum->setProperty("roundCorners", false);
    const QImage square = bars.draw(uneven);
    const QRgb three = joined.pixel(140, 170);
    const QRgb four = joined.pixel(180, 170);
    const QRgb between = joined.pixel(160, 170);
    const auto same = [](QRgb a, QRgb b) {
        return qAbs(qRed(a) - qRed(b)) <= 12 && qAbs(qGreen(a) - qGreen(b)) <= 12
            && qAbs(qBlue(a) - qBlue(b)) <= 12;
    };
    QVERIFY2(same(three, square.pixel(140, 170)), qPrintable(QColor(three).name()));
    QVERIFY2(same(four, square.pixel(180, 170)), qPrintable(QColor(four).name()));
    QVERIFY(qBlue(four) > qBlue(three) + 20);
    QVERIFY2(qBlue(between) > qBlue(three) + 6 && qBlue(between) < qBlue(four) - 6,
             qPrintable(QColor(between).name()));
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join(QLatin1Char('\n'))));
}

void TestCanvas::roundBarsTakeAnyValue()
{
    // Past the ends of their fields: typed there, or driven there by the music.
    if (QGuiApplication::platformName() == QLatin1String("offscreen"))
        QSKIP("round bars are a shader, which needs a display");
    RoundBars bars;
    QVERIFY(bars.show(1.0));
    const QList<float> one{0, 0, 0, 0.5f, 0, 0, 0, 0};

    // A corner below 0 is a square one, and one too large is as round as fits.
    const QImage round = bars.draw(one);
    bars.spectrum->setProperty("cornerRadius", 0.0);
    const QImage square = bars.draw(one);
    QVERIFY(square != round);
    bars.spectrum->setProperty("cornerRadius", -5.0);
    QCOMPARE(bars.draw(one), square);
    bars.spectrum->setProperty("cornerRadius", 500.0);
    const QImage huge = bars.draw(one);
    QVERIFY2(qAbs(heightAt(huge, 140) - 99) <= 3, qPrintable(QString::number(heightAt(huge, 140))));
    QVERIFY(heightAt(huge, 124) < 95);

    // Wide enough to cover its neighbours whole, or wider, a bar leaves no crack in them: that
    // is a dark spot with bright ones two pixels to either side.
    for (const double radius : {0.0, 10.0}) {
        bars.spectrum->setProperty("cornerRadius", radius);
        for (const double width : {1.0, 1.5, 2.0, 3.0, 50.0}) {
            bars.spectrum->setProperty("barWidthRatio", width);
            const QImage wide = bars.draw({0.2f, 0.9f, 0.4f, 0.45f, 0.7f, 0, 0.3f, 0.6f});
            const auto bright = [&wide](int x, int y) { return wide.pixelColor(x, y).value() > 200; };
            for (int y = 0; y < 177; ++y) {
                for (int x = 2; x < 318; ++x)
                    QVERIFY2(bright(x, y) || !bright(x - 2, y) || !bright(x + 2, y),
                             qPrintable(QStringLiteral("%1, %2 at width %3").arg(x).arg(y).arg(width)));
            }
            QVERIFY(heightAt(wide, 60) > 160);
        }
    }

    // The radius the music gives it, and not the one that was set.
    bars.spectrum->setProperty("barWidthRatio", 1.0);
    bars.spectrum->setDriven(QStringLiteral("cornerRadius"), 0.0);
    bars.spectrum->setLive(QStringLiteral("cornerRadius"), 0.0);
    QCOMPARE(bars.draw(one), square);
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join(QLatin1Char('\n'))));
}

void TestCanvas::barsPastTheirBoxAreNotCutOff_data()
{
    QTest::addColumn<double>("minHeight");
    QTest::addColumn<double>("maxHeight");
    QTest::addColumn<float>("level");
    QTest::addColumn<QString>("shape");
    QTest::newRow("tall, round") << 0.0 << 1.5 << 0.9f << "bars";
    QTest::newRow("tall at rest, round") << 1.5 << 0.5 << 0.0f << "bars";
    QTest::newRow("tall, curve") << 0.0 << 1.5 << 0.9f << "curve";
}

void TestCanvas::barsPastTheirBoxAreNotCutOff()
{
    // A height of more than 1 can be typed, and a link can go there. Square bars simply grow
    // past the box; a shader has an item to end with, which has to be as large as they get.
    if (QGuiApplication::platformName() == QLatin1String("offscreen"))
        QSKIP("round bars are a shader, which needs a display");
    QFETCH(double, minHeight);
    QFETCH(double, maxHeight);
    QFETCH(float, level);
    QFETCH(QString, shape);

    // On a strong arc, where the outer bars lean out sideways, and all of it in the window.
    RoundBars bars;
    QVERIFY(bars.show(1.0));
    for (const auto &[name, value] : std::initializer_list<std::pair<const char *, QVariant>>{
             {"arc", 0.8}, {"sizeW", 0.4}, {"sizeH", 0.2}, {"posY", 0.6}, {"cornerRadius", 0.0},
             {"minHeight", minHeight}, {"maxHeight", maxHeight}}) {
        QVERIFY2(bars.spectrum->setProperty(name, value), name);
    }
    const QList<float> even(16, level);
    bars.spectrum->setProperty("roundCorners", false);
    const QImage square = bars.draw(even);
    bars.spectrum->setProperty("roundCorners", true);
    bars.spectrum->setProperty("shape", shape);
    const auto [covered, extra, lost] = differenceOf(bars.draw(even), square);
    QVERIFY2(covered > 1000 && extra <= covered * 0.005 && lost <= covered * 0.005,
             qPrintable(QStringLiteral("%1 extra, %2 lost, of %3").arg(extra).arg(lost).arg(covered)));
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join(QLatin1Char('\n'))));
}

void TestCanvas::aThinGapIsAsDarkAsItIsWide()
{
    // Many bars in a small preview leave less than a pixel between them, and a pixel there has
    // some of either bar in it. With only the nearer one's share it is too dark, and the row
    // looks heavier than in the video, where the same gaps are wider.
    if (QGuiApplication::platformName() == QLatin1String("offscreen"))
        QSKIP("round bars are a shader, which needs a display");
    RoundBars bars;
    QVERIFY(bars.show(1.0));
    bars.spectrum->setProperty("arc", 0.3);
    bars.spectrum->setProperty("cornerRadius", 0.0);
    const auto light = [&bars](double width, int count) {
        bars.spectrum->setProperty("barWidthRatio", width);
        const QImage image = bars.draw(QList<float>(count, 0.3f));
        double sum = 0;
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x)
                sum += image.pixelColor(x, y).value();
        }
        return sum;
    };
    // Bars that touch are one shape, so that is all the light there could be.
    for (const int count : {80, 110}) {
        const double whole = light(1.0, count);
        for (const double width : {0.8, 0.9, 0.97}) {
            const double share = light(width, count) / whole;
            QVERIFY2(qAbs(share - width) < 0.01, qPrintable(QStringLiteral("%1 of the light, with %2 bars of width %3")
                                                                .arg(share).arg(count).arg(width)));
        }
    }
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join(QLatin1Char('\n'))));
}

void TestCanvas::aWiggleMovesLayersAndGroups()
{
    NodeGraph graph;
    graph.resetNodes({NodeGraph::createNode(QStringLiteral("output"), 1),
                      NodeGraph::createNode(QStringLiteral("audio"), 2),
                      NodeGraph::createNode(QStringLiteral("transform"), 3),
                      NodeGraph::createNode(QStringLiteral("background"), 4)},
                     {{4, 3, QStringLiteral("visual")}, {3, 1, QStringLiteral("visual")}});
    auto *group = qobject_cast<PlacedNode *>(graph.nodeById(3));
    auto *layer = qobject_cast<PlacedNode *>(graph.nodeById(4));
    QVERIFY(group && layer);

    QQmlEngine engine;
    const auto canvas = makeCanvas(engine, graph);
    QVERIFY(canvas);
    QQuickItem *frame = frameAt(canvas.get(), 0);
    auto *box = qvariant_cast<QQuickItem *>(frame->property("box"));
    QVERIFY(box);
    const auto matrix = [frame] {
        QVariant m;
        QMetaObject::invokeMethod(frame, "composedMatrix", Q_RETURN_ARG(QVariant, m));
        return m.value<QMatrix4x4>();
    };

    // With no amounts set, time passing moves nothing.
    layer->wiggleTo(2.0);
    group->wiggleTo(2.0);
    QCOMPARE(box->position(), QPointF(0, 0));
    QCOMPARE(box->rotation(), 0.0);
    QVERIFY(matrix().isIdentity());

    for (PlacedNode *node : {layer, group}) {
        node->setProperty("wiggleX", 0.1);
        node->setProperty("wiggleY", 0.2);
    }
    layer->setProperty("wiggleRotation", 10.0);
    const QVector3D at = layer->wiggle();
    QVERIFY(!at.isNull());
    QVERIFY(QLineF(box->position(), QPointF(0.1 * 320 * at.x(), 0.2 * 180 * at.y())).length() < 0.01);
    QVERIFY(std::abs(box->rotation() - 10.0 * at.z()) < 0.01);
    QVERIFY(std::abs(matrix()(0, 3) - 0.1f * 320 * at.x()) < 0.01f);
    QVERIFY(std::abs(matrix()(1, 3) - 0.2f * 180 * at.y()) < 0.01f);

    // And on its own from then on, frame by frame.
    layer->wiggleTo(3.0);
    QVERIFY(std::abs(box->x() - 0.1 * 320 * layer->wiggle().x()) < 0.01);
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
    QTest::newRow("round bars") << QStringLiteral("spectrum") << QStringLiteral("layerData");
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
    if (qstrcmp(QTest::currentDataTag(), "round bars") == 0) {
        node->setProperty("arc", 0.3);
        node->setProperty("barsMatchArc", true);
        node->setProperty("roundCorners", true);
    }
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
