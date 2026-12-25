#include "NodeGraph.h"
#include "NodePorts.h"
#include "RenderList.h"

#include <QImage>
#include <QMatrix4x4>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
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
};

void TestCanvas::drawsEveryVisualNodeByItself()
{
    QTemporaryDir dir;
    const QString picture = dir.filePath(QStringLiteral("picture.png"));
    QImage image(8, 8, QImage::Format_RGB32);
    image.fill(Qt::red);
    QVERIFY(image.save(picture));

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
            graph.nodeById(id)->setProperty("source", QUrl::fromLocalFile(picture));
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

QTEST_MAIN(TestCanvas)
#include "tst_canvas.moc"
