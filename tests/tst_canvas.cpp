#include "NodeGraph.h"
#include "NodePorts.h"
#include "RenderList.h"

#include <QDir>
#include <QGuiApplication>
#include <QImage>
#include <QMatrix4x4>
#include <QMetaProperty>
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

/// The first item of `className` at or below `root`, or null. A class of Qt's, or the name of a
/// QML file.
QQuickItem *itemOf(QQuickItem *root, const char *className)
{
    if (root->inherits(className)
        || QByteArray(root->metaObject()->className()).startsWith(QByteArray(className) + "_QMLTYPE"))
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

/// A window with nothing on the canvas but one line of lyrics, white on black.
struct LyricsPicture
{
    explicit LyricsPicture(const QString &text, QSize size = QSize(320, 180))
    {
        graphOf(graph, "lyrics");
        node = qobject_cast<LyricsNode *>(graph.nodeById(3));
        node->setProperty("lyrics", QString(QStringLiteral("[00:00.00]") + text)
                                        .replace(u'/', QStringLiteral("\n[00:00.00]")));
        for (const char *place : {"posX", "posY"})
            node->setProperty(place, 0.5);
        for (const char *extra : {"glowEnabled", "shadowEnabled"})
            node->setProperty(extra, false);
        canvas = makeCanvas(engine, graph);
        if (!canvas)
            return;
        canvas->setSize(size);
        canvas->setProperty("canvasColor", QColor(Qt::black));
        window.setColor(Qt::black);
        window.resize(size);
        canvas->setParentItem(window.contentItem());
        window.show();
        ready = QTest::qWaitForWindowExposed(&window);
    }

    /// The picture at 2 s, when it is all there, or at another moment.
    QImage at(double seconds = 2.0)
    {
        node->showAt(seconds, 1.0);
        return window.grabWindow().convertToFormat(QImage::Format_RGB32);
    }

    NodeGraph graph;
    LyricsNode *node = nullptr;
    QQmlEngine engine;
    QQuickWindow window;
    std::unique_ptr<QQuickItem> canvas;
    bool ready = false;
};

/// A window with nothing on the canvas but particles, white on black, that neither twinkle, stray nor
/// fade unless a test wants them to.
struct ParticlesPicture
{
    explicit ParticlesPicture(const QVariantMap &settings = {}, QSize size = QSize(320, 180))
    {
        graphOf(graph, "particles");
        node = qobject_cast<ParticlesNode *>(graph.nodeById(3));
        QVariantMap all{{"colorA", QColor(Qt::white)}, {"colorB", QColor(Qt::white)}, {"twinkle", 0.0},
                        {"sway", 0.0}, {"edgeFade", 0.0}, {"defocus", 0.0}};
        all.insert(settings);
        for (auto it = all.cbegin(); it != all.cend(); ++it) {
            if (!node->setProperty(qPrintable(it.key()), it.value()))
                qFatal("no setting %s", qPrintable(it.key()));
        }
        canvas = makeCanvas(engine, graph);
        if (!canvas)
            return;
        canvas->setSize(size);
        canvas->setProperty("canvasColor", QColor(Qt::black));
        window.setColor(Qt::black);
        window.resize(size);
        canvas->setParentItem(window.contentItem());
        window.show();
        ready = QTest::qWaitForWindowExposed(&window);
    }

    QImage at(double seconds)
    {
        node->driftTo(seconds);
        return window.grabWindow().convertToFormat(QImage::Format_RGB32);
    }

    NodeGraph graph;
    ParticlesNode *node = nullptr;
    QQmlEngine engine;
    QQuickWindow window;
    std::unique_ptr<QQuickItem> canvas;
    bool ready = false;
};

/// A red box on black, seen through a mask: a white box over the left half of the canvas.
///
/// image 3 -> inner 4 -> mask 6 -> outer 5 -> output, and 7 -> 6.mask. The red box is a Background
/// too, in the middle half of the canvas.
struct MaskPicture
{
    MaskPicture()
    {
        graph.resetNodes({NodeGraph::createNode(QStringLiteral("output"), 1),
                          NodeGraph::createNode(QStringLiteral("audio"), 2),
                          NodeGraph::createNode(QStringLiteral("background"), 3),
                          NodeGraph::createNode(QStringLiteral("transform"), 4),
                          NodeGraph::createNode(QStringLiteral("transform"), 5),
                          NodeGraph::createNode(QStringLiteral("mask"), 6),
                          NodeGraph::createNode(QStringLiteral("background"), 7),
                          NodeGraph::createNode(QStringLiteral("blur"), 8)},
                         {{3, 4, QStringLiteral("visual")},
                          {4, 6, QStringLiteral("visual")},
                          {6, 5, QStringLiteral("visual")},
                          {5, 1, QStringLiteral("visual")},
                          {7, 6, QStringLiteral("mask")}});
        set(3, {{"color", QColor(Qt::red)}, {"sizeW", 0.5}, {"sizeH", 0.5}});
        set(7, {{"color", QColor(Qt::white)}, {"sizeW", 0.5}, {"posX", 0.25}});
        canvas = makeCanvas(engine, graph);
        if (!canvas)
            return;
        canvas->setProperty("canvasColor", QColor(Qt::black));
        window.setColor(Qt::black);
        window.resize(320, 180);
        canvas->setParentItem(window.contentItem());
        window.show();
        ready = QTest::qWaitForWindowExposed(&window);
    }

    void set(int id, const QVariantMap &settings)
    {
        for (auto it = settings.cbegin(); it != settings.cend(); ++it) {
            if (!graph.nodeById(id)->setProperty(qPrintable(it.key()), it.value()))
                qFatal("no setting %s", qPrintable(it.key()));
        }
    }

    /// How red the canvas is in the middle of each of its eighths, along half its height.
    QList<int> reds()
    {
        const QImage image = window.grabWindow();
        QList<int> result;
        for (int eighth = 0; eighth < 8; ++eighth)
            result << image.pixelColor(image.width() * (2 * eighth + 1) / 16, image.height() / 2).red();
        return result;
    }

    NodeGraph graph;
    QQmlEngine engine;
    QQuickWindow window;
    std::unique_ptr<QQuickItem> canvas;
    bool ready = false;
};

/// A window with nothing on the canvas but a text, white on black, and what glitches and shines.
struct TextPicture
{
    /// In a moment that glitches a text one time in four, and in one that does not. A streak is
    /// half way across in the first and not there in the second.
    static constexpr double torn = 0.45;
    static constexpr double whole = 1.2;
    /// The most a pixel may differ, of 255, in two pictures that are the same. Where in Qt's
    /// texture of letters each one is comes out differently every run, and with it the rounding at
    /// the edges, by up to 6.
    static constexpr int asGoodAsNothing = 8;

    explicit TextPicture(const QString &text, QSize size = QSize(640, 360))
    {
        graphOf(graph, "text");
        node = qobject_cast<TextNode *>(graph.nodeById(3));
        for (const auto &[name, value] : std::initializer_list<std::pair<const char *, QVariant>>{
                 {"text", text}, {"posX", 0.5}, {"posY", 0.5}, {"fontScale", 0.12},
                 {"sweepTakes", 0.9}})
            node->setProperty(name, value);
        canvas = makeCanvas(engine, graph);
        if (!canvas)
            return;
        canvas->setSize(size);
        canvas->setProperty("canvasColor", QColor(Qt::black));
        window.setColor(Qt::black);
        window.resize(size);
        canvas->setParentItem(window.contentItem());
        window.show();
        ready = QTest::qWaitForWindowExposed(&window);
    }

    QImage at(double seconds)
    {
        node->effectsTo(seconds);
        return window.grabWindow().convertToFormat(QImage::Format_RGB32);
    }
    void turn(bool glitch, bool sweep)
    {
        node->setProperty("glitchEnabled", glitch);
        node->setProperty("sweepEnabled", sweep);
    }

    NodeGraph graph;
    TextNode *node = nullptr;
    QQmlEngine engine;
    QQuickWindow window;
    std::unique_ptr<QQuickItem> canvas;
    bool ready = false;
};

/// All the light in a picture, in pixels' worth of white.
double lightIn(const QImage &image)
{
    double sum = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x)
            sum += qGray(image.pixel(x, y)) / 255.0;
    }
    return sum;
}

/// The light that is in one of the two pictures and not in the other.
double lightMoved(const QImage &a, const QImage &b)
{
    double sum = 0;
    for (int y = 0; y < a.height(); ++y) {
        for (int x = 0; x < a.width(); ++x)
            sum += std::abs(qGray(a.pixel(x, y)) - qGray(b.pixel(x, y))) / 255.0;
    }
    return sum;
}

/// The smallest rectangle with everything in it that is brighter than `least`.
QRect extentOf(const QImage &image, int least = 60)
{
    QRect extent;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            if (qGray(image.pixel(x, y)) > least)
                extent |= QRect(x, y, 1, 1);
        }
    }
    return extent;
}

/// How many pixels are not the same, give or take what rounding makes of them.
int pixelsApart(const QImage &a, const QImage &b)
{
    if (a.size() != b.size())
        return std::max(a.width() * a.height(), b.width() * b.height());
    int apart = 0;
    for (int y = 0; y < a.height(); ++y) {
        for (int x = 0; x < a.width(); ++x) {
            const QRgb p = a.pixel(x, y), q = b.pixel(x, y);
            apart += std::max({qAbs(qRed(p) - qRed(q)), qAbs(qGreen(p) - qGreen(q)),
                               qAbs(qBlue(p) - qBlue(q))}) > 2;
        }
    }
    return apart;
}

/// The most any channel of any pixel is apart.
int largestDifference(const QImage &a, const QImage &b)
{
    int largest = a.size() == b.size() ? 0 : 255;
    for (int y = 0; largest < 255 && y < a.height(); ++y) {
        for (int x = 0; x < a.width(); ++x) {
            const QRgb p = a.pixel(x, y);
            const QRgb q = b.pixel(x, y);
            largest = std::max({largest, qAbs(qRed(p) - qRed(q)), qAbs(qGreen(p) - qGreen(q)),
                                qAbs(qBlue(p) - qBlue(q))});
        }
    }
    return largest;
}

} // namespace

#define NEEDS_A_DISPLAY()                                                                    \
    do {                                                                                     \
        if (QGuiApplication::platformName() == QLatin1String("offscreen"))                   \
            QSKIP("the words are drawn by a shader, which needs a display");                 \
    } while (false)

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
    void aMaskShowsWhatIsBehindIt();
    void aMaskStandsStillWhileThePictureMoves();
    void aMaskIsDrawnAsAnyPictureIs();
    void aMaskedLayerStillBlends();
    void aSeparationCanKeepTheColour();
    void aSidewaysSeparationLeavesTheTopsAlone();
    void everyDrivableSettingIsReadLive();
    void everyDrivableSettingMovesThePicture_data();
    void everyDrivableSettingMovesThePicture();
    void aLiveValueMovesThePicture();
    void cornersKeepTheirShareOfThePicture();
    void aCurveStandsWhereTheBarsWould_data();
    void aCurveStandsWhereTheBarsWould();
    void fluidBarsAreRoundAndFlowOutOfTheGround();
    void deadBarsAreLeftOutWhereverTheyLand_data();
    void deadBarsAreLeftOutWhereverTheyLand();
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

    // ---- what a text does
    void effectsThatAreOffCostNothing();
    void anEffectAtRestChangesNothing_data();
    void anEffectAtRestChangesNothing();
    void aGlitchTearsTheLine();
    void aTornLineIsNotCutOff();
    void aStreakLightsWhereItIs_data();
    void aStreakLightsWhereItIs();
    void aStreakKeepsTheTextAsSeeThrough();
    void effectsTakeAnyValue_data();
    void effectsTakeAnyValue();
    void aSizeThatFollowsTheMusicKeepsItsTexture();

    // ---- lyrics
    void aLineIsSetLikeText_data();
    void aLineIsSetLikeText();
    void aLineFitsItsBox();
    void theLineIsTheSameAtEverySize_data();
    void theLineIsTheSameAtEverySize();
    void nothingIsDrawnBetweenLines();
    void oneLineFollowsAnotherAtOnce();
    void aSizeThatFollowsTheMusicStartsNothingOver();
    void theGlowFadesWithItsLetter();
    void nothingIsCutOff_data();
    void nothingIsCutOff();
    void offCostsNothing();
    void picturesInALineKeepTheirColours();
    void piecesLandWhereTheLineWould_data();
    void piecesLandWhereTheLineWould();
    void everyWayOfComingOnMovesThePicture_data();
    void everyWayOfComingOnMovesThePicture();
    void aLineThatMovesIsNotCutOff_data();
    void aLineThatMovesIsNotCutOff();
    void whatIsFarAwayTakesNoRoom();
    void aLineTurnsAndGrowsAboutItsOwnMiddle_data();
    void aLineTurnsAndGrowsAboutItsOwnMiddle();
    void aWordInTwoRowsMovesAsOne();

    // ---- particles
    void anyOrderOfFramesGivesTheSameParticles();
    void aLinkNeverMakesParticlesJump_data();
    void aLinkNeverMakesParticlesJump();
    void particlesGoWhereTheyAreSent();
    void particlesComeAndGoOutOfSight_data();
    void particlesComeAndGoOutOfSight();
    void particlesAreTheSameAtEverySize_data();
    void particlesAreTheSameAtEverySize();
    void thereAreAsManyParticlesAsAskedFor();
    void particlesAddTheirOwnLight_data();
    void particlesAddTheirOwnLight();
    void particlesTakeAnyValue();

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
    // EffectChain loads itself, so a level that is unsure of its depth loads another, and that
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
            continue; // not an EffectChain
        const auto *node = item->property("node").value<Node *>();
        passedThrough << (node ? node->nodeId() : 0);
    }
    QCOMPARE(passedThrough, (QList<int>{3, 4, 5})); // the first blur wired is the innermost
}

void TestCanvas::aMaskShowsWhatIsBehindIt()
{
    NEEDS_A_DISPLAY();
    MaskPicture picture;
    QVERIFY(picture.ready);
    // The box is in eighths 2 to 5, and the mask covers 0 to 3. It is white and is not seen.
    QCOMPARE(picture.reds(), (QList<int>{0, 0, 255, 255, 0, 0, 0, 0}));
    picture.set(6, {{"invert", true}});
    QCOMPARE(picture.reds(), (QList<int>{0, 0, 0, 0, 255, 255, 0, 0}));

    // How solid it is counts, and not its colour.
    picture.set(6, {{"invert", false}});
    picture.set(7, {{"color", QColor(Qt::black)}});
    QCOMPARE(picture.reds(), (QList<int>{0, 0, 255, 255, 0, 0, 0, 0}));
    picture.set(7, {{"layerOpacity", 0.5}});
    const QList<int> half = picture.reds();
    QVERIFY2(qAbs(half.at(2) - 128) <= 2 && half.at(4) == 0, qPrintable(QString::number(half.at(2))));

    // A mask that draws nothing leaves nothing. No mask at all leaves everything.
    picture.set(7, {{"layerVisible", false}});
    QCOMPARE(picture.reds(), (QList<int>{0, 0, 0, 0, 0, 0, 0, 0}));
    picture.graph.unlink(6, QStringLiteral("mask"));
    QCOMPARE(picture.reds(), (QList<int>{0, 0, 255, 255, 255, 255, 0, 0}));
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join(QLatin1Char('\n'))));
}

void TestCanvas::aMaskStandsStillWhileThePictureMoves()
{
    // The transforms are all on the outside of the layer, mask included, so one that is upstream
    // of the mask has to be taken back out of it.
    NEEDS_A_DISPLAY();
    MaskPicture picture;
    QVERIFY(picture.ready);
    picture.set(4, {{"offsetX", -0.125}});
    QCOMPARE(picture.reds(), (QList<int>{0, 255, 255, 255, 0, 0, 0, 0}));
    picture.set(4, {{"offsetX", 0.125}});
    QCOMPARE(picture.reds(), (QList<int>{0, 0, 0, 255, 0, 0, 0, 0}));
    picture.set(4, {{"offsetX", 0.0}, {"scaleX", 0.5}});
    QCOMPARE(picture.reds(), (QList<int>{0, 0, 0, 255, 0, 0, 0, 0}));
    // Upside down, the picture is the same and the mask must not be on the other side.
    picture.set(4, {{"scaleX", 1.0}, {"rotation", 180.0}});
    QCOMPARE(picture.reds(), (QList<int>{0, 0, 255, 255, 0, 0, 0, 0}));

    // The other one takes both along.
    picture.set(4, {{"rotation", 0.0}});
    picture.set(5, {{"offsetX", 0.125}});
    QCOMPARE(picture.reds(), (QList<int>{0, 0, 0, 255, 255, 0, 0, 0}));
    picture.set(5, {{"offsetX", 0.0}, {"rotation", 180.0}});
    QCOMPARE(picture.reds(), (QList<int>{0, 0, 0, 0, 255, 255, 0, 0}));
    // And both at once: the picture an eighth to the left, and then all of it two to the right.
    picture.set(4, {{"offsetX", -0.125}});
    picture.set(5, {{"offsetX", 0.25}, {"rotation", 0.0}});
    QCOMPARE(picture.reds(), (QList<int>{0, 0, 0, 255, 255, 255, 0, 0}));
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join(QLatin1Char('\n'))));
}

void TestCanvas::aMaskIsDrawnAsAnyPictureIs()
{
    // With its own transforms, blurs and masks, though it is not in sight.
    NEEDS_A_DISPLAY();
    MaskPicture picture;
    QVERIFY(picture.ready);
    NodeGraph &graph = picture.graph;
    picture.set(8, {{"gaussianEnabled", true}, {"gaussianAmount", 0.2}});
    QVERIFY(graph.link(7, 8, QStringLiteral("visual")));
    QVERIFY(graph.link(8, 6, QStringLiteral("mask")));
    const QList<int> soft = picture.reds();
    // As much gone on the one side of the edge as there is on the other.
    QVERIFY2(soft.at(3) < 250 && soft.at(4) > 5 && qAbs(soft.at(3) + soft.at(4) - 255) <= 8,
             qPrintable(QStringLiteral("%1 %2 %3").arg(soft.at(2)).arg(soft.at(3)).arg(soft.at(4))));

    const int moved = graph.addNode(QStringLiteral("transform"), 0, 0);
    picture.set(moved, {{"offsetX", 0.125}});
    QVERIFY(graph.link(7, moved, QStringLiteral("visual")));
    QVERIFY(graph.link(moved, 6, QStringLiteral("mask")));
    QCOMPARE(picture.reds(), (QList<int>{0, 0, 255, 255, 255, 0, 0, 0}));

    // Cut out of itself, turned around, it is only what the one has and the other has not.
    const int second = graph.addNode(QStringLiteral("mask"), 0, 0);
    picture.set(second, {{"invert", true}});
    QVERIFY(graph.link(moved, second, QStringLiteral("visual")));
    QVERIFY(graph.link(7, second, QStringLiteral("mask")));
    QVERIFY(graph.link(second, 6, QStringLiteral("mask")));
    QCOMPARE(picture.reds(), (QList<int>{0, 0, 0, 0, 255, 0, 0, 0}));
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join(QLatin1Char('\n'))));
}

void TestCanvas::aSeparationCanKeepTheColour()
{
    // A purple line eight pixels wide, to the right of the centre, with its colours pulled twelve
    // to either side: wider than the line, as it is for the rim of a spectrum in a loud moment.
    NEEDS_A_DISPLAY();
    NodeGraph graph;
    graph.resetNodes({NodeGraph::createNode(QStringLiteral("output"), 1),
                      NodeGraph::createNode(QStringLiteral("background"), 2),
                      NodeGraph::createNode(QStringLiteral("blur"), 3)},
                     {{2, 3, QStringLiteral("visual")}, {3, 1, QStringLiteral("visual")}});
    Node *line = graph.nodeById(2);
    line->setProperty("color", QColor(211, 63, 255));
    line->setProperty("posX", 0.75);
    line->setProperty("sizeW", 8.0 / 320.0);
    Node *blur = graph.nodeById(3);
    blur->setProperty("chromaSplitEnabled", true);
    blur->setProperty("chromaSplitAmount", 12.0 / 180.0);

    QQmlEngine engine;
    QQuickWindow window;
    window.setColor(Qt::black);
    window.resize(320, 180);
    const auto canvas = makeCanvas(engine, graph);
    QVERIFY(canvas);
    canvas->setProperty("canvasColor", QColor(Qt::black)); // seen through what is half solid
    canvas->setParentItem(window.contentItem());
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    // The red copy is towards the centre, and the blue one away from it.
    const auto looksLike = [&](double keep, QColor red, QColor middle, QColor blue) {
        blur->setProperty("chromaSplitKeep", keep);
        const QImage shot = window.grabWindow();
        const double scale = shot.width() / 320.0;
        const auto near = [&](int x, QColor want) {
            const QColor is = shot.pixelColor(qRound((x + 0.5) * scale), qRound(90.5 * scale));
            const bool same = qAbs(is.red() - want.red()) <= 2 && qAbs(is.green() - want.green()) <= 2
                           && qAbs(is.blue() - want.blue()) <= 2;
            if (!same)
                qInfo() << "keep" << keep << "at" << x << "is" << is.name() << "and not" << want.name();
            return same;
        };
        const bool first = near(227, red);
        const bool second = near(239, middle);
        return near(251, blue) && first && second;
    };
    // Without it nothing of the purple is left, not even where the line is.
    QVERIFY(looksLike(0.0, QColor(211, 0, 0), QColor(0, 63, 0), QColor(0, 0, 255)));
    // Halfway the line is three quarters itself, and the copies are still a red and a blue.
    QVERIFY(looksLike(0.5, QColor(211, 24, 96), QColor(158, 63, 191), QColor(79, 24, 255)));
    QVERIFY(looksLike(1.0, QColor(211, 63, 255), QColor(211, 63, 255), QColor(211, 63, 255)));
    // At half strength the copies are half as solid, and half the line is still in its place.
    blur->setProperty("chromaSplitStrength", 0.5);
    QVERIFY(looksLike(0.0, QColor(106, 0, 0), QColor(106, 63, 128), QColor(0, 0, 128)));
    blur->setProperty("chromaSplitStrength", 0.0);
    QVERIFY(looksLike(0.0, Qt::black, QColor(211, 63, 255), Qt::black));
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join(QLatin1Char('\n'))));
}

void TestCanvas::aSidewaysSeparationLeavesTheTopsAlone()
{
    // A block straight below the centre, where the radius is up and down, and one on either side
    // of it, which have to be each other's mirror image.
    NEEDS_A_DISPLAY();
    NodeGraph graph;
    graph.resetNodes({NodeGraph::createNode(QStringLiteral("output"), 1),
                      NodeGraph::createNode(QStringLiteral("background"), 2),
                      NodeGraph::createNode(QStringLiteral("blur"), 3)},
                     {{2, 3, QStringLiteral("visual")}, {3, 1, QStringLiteral("visual")}});
    Node *block = graph.nodeById(2);
    block->setProperty("color", QColor(211, 63, 255));
    block->setProperty("posY", 0.8); // its top is at 126 of 180
    block->setProperty("sizeH", 0.2);
    block->setProperty("sizeW", 0.25);
    Node *blur = graph.nodeById(3);
    blur->setProperty("chromaSplitEnabled", true);
    blur->setProperty("chromaSplitAmount", 12.0 / 180.0);

    QQmlEngine engine;
    QQuickWindow window;
    window.setColor(Qt::black);
    window.resize(320, 180);
    const auto canvas = makeCanvas(engine, graph);
    QVERIFY(canvas);
    canvas->setProperty("canvasColor", QColor(Qt::black)); // seen through what is half solid
    canvas->setParentItem(window.contentItem());
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    const auto at = [&](int x, int y) {
        const QImage shot = window.grabWindow();
        const double scale = shot.width() / 320.0;
        return shot.pixelColor(qRound((x + 0.5) * scale), qRound((y + 0.5) * scale));
    };

    const QColor own(211, 63, 255);
    QCOMPARE(at(160, 120), QColor(211, 0, 0)); // outward, there is red above the block
    blur->setProperty("chromaSplitDirection", QStringLiteral("sideways"));
    QCOMPARE(at(160, 120), QColor(Qt::black));
    QCOMPARE(at(160, 128), own);

    // Blue on the side that is away from the centre and red on the other, left and right.
    block->setProperty("posX", 0.75); // from 200 to 280
    QCOMPARE(at(194, 144), QColor(211, 0, 0));
    QCOMPARE(at(286, 144), QColor(0, 0, 255));
    QCOMPARE(at(240, 128), own);
    block->setProperty("posX", 0.25); // from 40 to 120
    QCOMPARE(at(125, 144), QColor(211, 0, 0));
    QCOMPARE(at(33, 144), QColor(0, 0, 255));
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join(QLatin1Char('\n'))));
}

void TestCanvas::aMaskedLayerStillBlends()
{
    // Particles write their blend mode themselves, but not into the texture that a mask needs.
    NEEDS_A_DISPLAY();
    MaskPicture picture;
    QVERIFY(picture.ready);
    picture.canvas->setProperty("canvasColor", QColor(100, 0, 0));
    picture.set(3, {{"color", QColor(80, 0, 0)}, {"blendMode", QStringLiteral("add")}});
    QCOMPARE(picture.reds(), (QList<int>{100, 100, 180, 180, 100, 100, 100, 100}));

    const int lights = picture.graph.addNode(QStringLiteral("particles"), 0, 0);
    picture.set(lights, {{"colorA", QColor(80, 0, 0)}, {"colorB", QColor(80, 0, 0)}, {"count", 400},
                         {"shape", QStringLiteral("disc")}, {"size", 0.2}, {"twinkle", 0.0},
                         {"defocus", 0.0}});
    QVERIFY(picture.graph.link(lights, 4, QStringLiteral("visual")));
    const QList<int> lit = picture.reds();
    for (int eighth = 0; eighth < 4; ++eighth)
        QVERIFY2(lit.at(eighth) > 150, qPrintable(QString::number(lit.at(eighth))));
    QCOMPARE(lit.mid(4), (QList<int>{100, 100, 100, 100}));
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join(QLatin1Char('\n'))));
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
    if (auto *text = qobject_cast<TextNode *>(node)) {
        text->setProperty("glitchEnabled", true);
        text->setProperty("sweepEnabled", true);
        // A moment with a streak, which glitches at 0.6 and not at the 0.3 that How often goes to.
        text->setProperty("glitchOften", 0.6);
        text->effectsTo(8.45);
    }
    if (auto *lyrics = qobject_cast<LyricsNode *>(node)) {
        lyrics->setProperty("lyrics", QStringLiteral("[00:00.00]Word\n[00:00.00]Wort"));
        lyrics->setProperty("alignment", QStringLiteral("left"));
        if (setting == QLatin1String("sizeH"))
            lyrics->setProperty("fontScale", 0.3); // so that two rows only just fit
        lyrics->showAt(2.0, 1.0);
    }
    if (auto *particles = qobject_cast<ParticlesNode *>(node)) {
        particles->setProperty("size", 0.05);
        particles->driftTo(1.0);
    }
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

void TestCanvas::deadBarsAreLeftOutWhereverTheyLand_data()
{
    QTest::addColumn<bool>("mirrored");
    QTest::addColumn<bool>("single");
    QTest::addColumn<bool>("bassInner");
    QTest::addColumn<QString>("orientation");
    for (const char *orientation : {"linear", "radial"}) {
        QTest::addRow("%s, not mirrored", orientation)
            << false << false << false << QString::fromLatin1(orientation);
        for (const bool single : {false, true}) {
            for (const bool bassInner : {false, true}) {
                QTest::addRow("%s, %s, bass %s", orientation, single ? "single" : "double",
                              bassInner ? "inner" : "outer")
                    << true << single << bassInner << QString::fromLatin1(orientation);
            }
        }
    }
}

void TestCanvas::deadBarsAreLeftOutWhereverTheyLand()
{
    QFETCH(bool, mirrored);
    QFETCH(bool, single);
    QFETCH(bool, bassInner);
    QFETCH(QString, orientation);

    NodeGraph graph;
    graphOf(graph, "spectrum");
    auto *spectrum = qobject_cast<SpectrumNode *>(graph.nodeById(3));
    QVERIFY(spectrum->setProperty("mirrorSpectrum", mirrored));
    QVERIFY(spectrum->setProperty("singleCentreBar", single));
    QVERIFY(spectrum->setProperty("bassInner", bassInner));
    QVERIFY(spectrum->setProperty("orientation", orientation));

    // The two lowest bands are dead, so a bar's own level says whether it is.
    SpectrumFrame frame;
    frame.bands = {0.1f, 0.2f, 0.6f, 0.7f, 0.8f};
    frame.activeFrom = 2;
    spectrum->takeFrame(frame);

    QQmlEngine engine;
    const auto canvas = makeCanvas(engine, graph);
    QVERIFY(canvas);
    QQuickItem *view = frameAt(canvas.get(), 0);
    QVERIFY(view);
    const QList<qreal> bars = spectrum->bands();
    for (int i = 0; i < bars.size(); ++i) {
        QVariant active;
        QVERIFY(QMetaObject::invokeMethod(view, "barActive", Q_RETURN_ARG(QVariant, active),
                                          Q_ARG(QVariant, i)));
        QVERIFY2(active.toBool() == (bars.at(i) > 0.5),
                 qPrintable(QStringLiteral("bar %1 of %2").arg(i).arg(bars.size())));
    }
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

void TestCanvas::anyOrderOfFramesGivesTheSameParticles()
{
    // Played up to, jumped to from either side, or drawn first of all by an export.
    NEEDS_A_DISPLAY();
    for (const char *motion : {"drift", "flight"}) {
        const QVariantMap settings{{"motion", QString::fromLatin1(motion)}, {"twinkle", 0.8},
                                   {"sway", 0.05}, {"speed", 0.1}, {"defocus", 0.03}, {"size", 0.03}};
        ParticlesPicture picture(settings);
        QVERIFY(picture.ready);
        for (int i = 0; i < 20; ++i)
            picture.at(i / 7.0);
        const QImage played = picture.at(47.0);
        QVERIFY(lightIn(played) > 50);
        picture.at(300.0);
        QCOMPARE(picture.at(47.0), played);
        QVERIFY(picture.at(47.5) != played);
        ParticlesPicture fresh(settings);
        QVERIFY(fresh.ready);
        QCOMPARE(fresh.at(47.0), played);
    }
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join(QLatin1Char('\n'))));
}

void TestCanvas::aLinkNeverMakesParticlesJump_data()
{
    QTest::addColumn<QString>("setting");
    const std::unique_ptr<Node> node(NodeGraph::createNode(QStringLiteral("particles")));
    const QStringList drivable = node->drivableSettings();
    for (const QString &setting : drivable)
        QTest::newRow(qPrintable(setting)) << setting;
}

void TestCanvas::aLinkNeverMakesParticlesJump()
{
    // A setting that gets multiplied by the time does what it should at the start of a track, and
    // throws everything about ten minutes in. So the same nudge is given at both.
    NEEDS_A_DISPLAY();
    QFETCH(QString, setting);
    for (const char *motion : {"drift", "flight"}) {
        // Large and soft, for a small step to change little.
        ParticlesPicture picture({{"motion", QString::fromLatin1(motion)}, {"size", 0.12}, {"count", 40},
                                  {"speed", 0.13}, {"twinkle", 0.3}, {"sway", 0.05}, {"defocus", 0.05},
                                  {"edgeFade", 0.1}, {"sizeW", 0.8}, {"sizeH", 0.7}});
        QVERIFY(picture.ready);
        const double rest = picture.node->property(qPrintable(setting)).toDouble();
        const double nudge = setting.endsWith(QLatin1String("otation")) ? 0.5 : 0.004;
        picture.node->setDriven(setting, rest + nudge);
        const auto changeAt = [&](double seconds) {
            picture.node->setLive(setting, rest);
            const QImage before = picture.at(seconds);
            picture.node->setLive(setting, rest + nudge);
            return lightMoved(before, picture.at(seconds)) / std::max(1.0, lightIn(before));
        };
        const double early = changeAt(0.5);
        const double late = changeAt(613.0);
        QVERIFY2(late < early * 2 + 0.03, qPrintable(QStringLiteral("%1: %2, and %3 at the start")
                                                         .arg(QLatin1String(motion)).arg(late).arg(early)));
        QVERIFY2(late < 0.2, qPrintable(QStringLiteral("%1: %2").arg(QLatin1String(motion)).arg(late)));
    }
}

void TestCanvas::particlesGoWhereTheyAreSent()
{
    NEEDS_A_DISPLAY();
    // One, all alike, a canvas height across in four seconds and a bit.
    ParticlesPicture picture({{"count", 1}, {"shape", QStringLiteral("disc")}, {"size", 0.1},
                              {"sizeVariation", 0.0}, {"depth", 0.0}, {"spread", 0.0}, {"speed", 0.1}});
    QVERIFY(picture.ready);
    const auto middleAt = [&picture](double seconds) {
        return QRectF(extentOf(picture.at(seconds))).center();
    };
    // Any moment it is in full view, for a second.
    for (const auto &[direction, across, down] : std::initializer_list<std::tuple<double, int, int>>{
             {0.0, 0, -1}, {90.0, 1, 0}, {180.0, 0, 1}, {270.0, -1, 0}, {45.0, 1, -1}}) {
        picture.node->setProperty("direction", direction);
        double start = 0.0;
        while (start < 60.0
               && (extentOf(picture.at(start)).size() != extentOf(picture.at(start + 1.0)).size()
                   || std::abs(middleAt(start + 1.0).x() - middleAt(start).x()) > 40
                   || std::abs(middleAt(start + 1.0).y() - middleAt(start).y()) > 40)) {
            start += 0.5;
        }
        QVERIFY(start < 60.0);
        const QPointF moved = middleAt(start + 1.0) - middleAt(start);
        const double far = std::hypot(moved.x(), moved.y());
        // 0.7 to 1.3 times the speed, and a little more for the way out of the box and back in.
        QVERIFY2(far > 11 && far < 28, qPrintable(QString::number(far)));
        const double straight = (moved.x() * across + moved.y() * down) / std::hypot(across, down);
        QVERIFY2(straight > far * 0.98, qPrintable(QStringLiteral("%1: %2, %3").arg(direction)
                                                       .arg(moved.x()).arg(moved.y())));
    }
}

void TestCanvas::particlesComeAndGoOutOfSight_data()
{
    QTest::addColumn<QString>("shape");
    QTest::addColumn<QString>("motion");
    QTest::addColumn<double>("stretch");
    for (const char *shape : {"glow", "disc", "star", "petal"})
        QTest::newRow(shape) << QString::fromLatin1(shape) << "drift" << 0.0;
    QTest::newRow("stretched") << "disc" << "drift" << 4.0;
    QTest::newRow("in flight") << "glow" << "flight" << 0.0;
}

void TestCanvas::particlesComeAndGoOutOfSight()
{
    // One that leaves on one side comes in on the other. Anything of it that could still be seen
    // would be gone from one frame to the next, however short that is. Moving and fading are not like
    // that: a quarter of the time, a quarter of the change.
    NEEDS_A_DISPLAY();
    QFETCH(QString, shape);
    QFETCH(QString, motion);
    QFETCH(double, stretch);
    ParticlesPicture picture({{"count", 3}, {"shape", shape}, {"motion", motion}, {"stretch", stretch},
                              {"size", 0.2}, {"sizeVariation", 0.0}, {"depth", 0.3}, {"defocus", 0.1},
                              {"direction", 30.0}, {"spread", 0.0}, {"speed", 0.5}, {"swaySpeed", 0.0}});
    QVERIFY(picture.ready);
    const auto mostIn = [&picture](double step) {
        QImage before = picture.at(100.0);
        double most = 0;
        for (int i = 1; i * step <= 4.0; ++i) {
            const QImage now = picture.at(100.0 + i * step);
            // By place: half of one gone on the left and half of one new on the right are as much light.
            most = std::max(most, lightMoved(before, now));
            before = now;
        }
        return most;
    };
    const double most = mostIn(1.0 / 50.0);
    const double mostInAQuarter = mostIn(1.0 / 200.0);
    QVERIFY(most > 5); // something did cross an edge
    QVERIFY2(mostInAQuarter < 0.4 * most,
             qPrintable(QStringLiteral("%1, and %2").arg(most).arg(mostInAQuarter)));
}

void TestCanvas::particlesAreTheSameAtEverySize_data()
{
    QTest::addColumn<double>("size");
    QTest::newRow("dust, under a pixel in the preview") << 0.004;
    QTest::newRow("lights") << 0.03;
}

void TestCanvas::particlesAreTheSameAtEverySize()
{
    NEEDS_A_DISPLAY();
    QFETCH(double, size);
    const QVariantMap settings{{"size", size}, {"count", 300}, {"defocus", 0.02}};
    ParticlesPicture small(settings, QSize(320, 180));
    ParticlesPicture large(settings, QSize(1280, 720));
    QVERIFY(small.ready && large.ready);
    const QImage preview = small.at(20.0);
    const QImage video = large.at(20.0);
    // As much light, for the area there is, and in the same places: seen from far enough away they
    // are one picture.
    const double inPreview = lightIn(preview) / (320 * 180);
    const double inVideo = lightIn(video) / (1280 * 720);
    QVERIFY(inVideo > 0.0005);
    QVERIFY2(std::abs(inPreview / inVideo - 1.0) < 0.2,
             qPrintable(QStringLiteral("%1 of it").arg(inPreview / inVideo)));
    const auto fromAfar = [](const QImage &image) {
        return image.scaled(40, 23, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    };
    QVERIFY(lightMoved(fromAfar(preview), fromAfar(video)) < 0.35 * lightIn(fromAfar(video)));
}

void TestCanvas::thereAreAsManyParticlesAsAskedFor()
{
    // Counted, small and far apart, up to the most there can be: the mesh holds no more.
    NEEDS_A_DISPLAY();
    const auto lightOf = [](int count) {
        ParticlesPicture picture({{"count", count}, {"shape", QStringLiteral("disc")}, {"size", 0.004},
                                  {"sizeVariation", 0.0}, {"depth", 0.0}, {"brightness", 0.05}},
                                 QSize(1280, 720));
        return picture.ready ? lightIn(picture.at(5.0)) : -1.0;
    };
    QCOMPARE(lightOf(0), 0.0);
    QCOMPARE(lightOf(-5), 0.0);
    const double hundred = lightOf(100);
    QVERIFY(hundred > 0);
    QVERIFY(std::abs(lightOf(1000) / hundred - 10.0) < 1.0);
    const double most = lightOf(10000);
    QVERIFY(std::abs(most / hundred - 100.0) < 15.0);
    QCOMPARE(lightOf(50000), most);
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join(QLatin1Char('\n'))));
}

void TestCanvas::particlesAddTheirOwnLight_data()
{
    QTest::addColumn<QString>("blendMode");
    QTest::newRow("add") << "add";
    QTest::newRow("screen") << "screen";
}

void TestCanvas::particlesAddTheirOwnLight()
{
    // Other layers go through a texture of the whole canvas for this. These write what would have
    // come out of it, so the two have to agree, and the texture has to be gone.
    NEEDS_A_DISPLAY();
    QFETCH(QString, blendMode);
    ParticlesPicture picture({{"blendMode", blendMode}, {"shape", QStringLiteral("disc")}, {"count", 1},
                              {"size", 0.6}, {"sizeVariation", 0.0}, {"depth", 0.0},
                              {"colorA", QColor(120, 60, 200)}, {"colorB", QColor(120, 60, 200)}});
    QVERIFY(picture.ready);
    picture.canvas->setProperty("canvasColor", QColor(50, 100, 30));
    QQuickItem *frame = frameAt(picture.canvas.get(), 0);
    QVERIFY(frame);
    QVERIFY(frame->property("blendsItself").toBool());
    // Wherever it is at some moment, its middle is what differs most from the canvas.
    const QImage itself = picture.at(1.0);
    QVERIFY(frame->setProperty("blendsItself", false));
    const QImage through = picture.at(1.0);
    int covered = 0;
    for (int y = 0; y < 180; ++y) {
        for (int x = 0; x < 320; ++x)
            covered += itself.pixelColor(x, y).blue() > 100;
    }
    QVERIFY(covered > 1000);
    QVERIFY2(largestDifference(itself, through) <= 3,
             qPrintable(QString::number(largestDifference(itself, through))));
}

void TestCanvas::particlesTakeAnyValue()
{
    // A link can take a setting past its slider, and a file can say anything.
    NEEDS_A_DISPLAY();
    ParticlesPicture picture({{"count", 50}});
    QVERIFY(picture.ready);
    const std::unique_ptr<Node> untouched(NodeGraph::createNode(QStringLiteral("particles")));
    const QImage before = picture.at(3.0);
    const QMetaObject *meta = picture.node->metaObject();
    for (int i = meta->indexOfProperty("shape"); i < meta->propertyCount(); ++i) {
        const QMetaProperty property = meta->property(i);
        if (!property.isWritable() || property.metaType() != QMetaType::fromType<double>())
            continue;
        const QVariant was = property.read(picture.node);
        for (const double value : {-3.0, 0.0, 1.0, 40.0}) {
            property.write(picture.node, value);
            // Not the whole canvas in one colour, which is what a division by nothing looks like.
            // One as large as the canvas does cover it.
            QVERIFY2(lightIn(picture.at(3.0)) < 0.97 * 320 * 180 || value > 0.0,
                     qPrintable(QStringLiteral("%1 = %2").arg(QLatin1String(property.name())).arg(value)));
        }
        property.write(picture.node, was);
        QCOMPARE(picture.at(3.0), before);
    }
    for (const char *name : {"shape", "motion", "blendMode"}) {
        picture.node->setProperty(name, QStringLiteral("nothing known"));
        QVERIFY(lightIn(picture.at(3.0)) > 0);
    }
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join(QLatin1Char('\n'))));
}

void TestCanvas::effectsThatAreOffCostNothing()
{
    // A text without either is drawn as it always was, and not by way of a texture.
    TextPicture picture(QStringLiteral("TITLE"));
    QVERIFY(picture.canvas);
    QQuickItem *frame = frameAt(picture.canvas.get(), 0);
    QVERIFY(frame);
    QVERIFY(!itemOf(frame, "TextEffects"));
    picture.turn(true, false);
    QVERIFY(itemOf(frame, "TextEffects"));
    QVERIFY(!itemOf(frame, "LyricsBlur")); // only the light glows
    picture.turn(false, true);
    QVERIFY(itemOf(frame, "TextEffects"));
    QVERIFY(itemOf(frame, "LyricsBlur"));
    picture.turn(false, false);
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join(QLatin1Char('\n'))));
}

void TestCanvas::anEffectAtRestChangesNothing_data()
{
    using Settings = QList<std::pair<QByteArray, QVariant>>;
    QTest::addColumn<Settings>("settings");
    QTest::newRow("as it comes") << Settings{};
    QTest::newRow("see-through") << Settings{{"color", QColor(255, 255, 255, 0xd0)}};
    QTest::newRow("a colour") << Settings{{"color", QColor(20, 60, 250)}};
    QTest::newRow("between two pixels") << Settings{{"posX", 0.50037}, {"posY", 0.49911}};
    QTest::newRow("right") << Settings{{"alignment", QStringLiteral("right")}, {"sizeW", 0.7}};
    QTest::newRow("left, two rows")
        << Settings{{"alignment", QStringLiteral("left")}, {"text", QStringLiteral("ONE\nTWO MORE")}};
    QTest::newRow("a low box") << Settings{{"sizeH", 0.02}};
    QTest::newRow("too long") << Settings{{"sizeW", 0.2}, {"text", QStringLiteral("DON'T LEAVE ME")}};
}

void TestCanvas::anEffectAtRestChangesNothing()
{
    // Most of the time neither is there to be seen. A text that got softer, or moved by half a
    // pixel, when its switch was turned on would show in all of that time.
    NEEDS_A_DISPLAY();
    using Settings = QList<std::pair<QByteArray, QVariant>>;
    QFETCH(Settings, settings);
    TextPicture picture(QStringLiteral("DON'T LEAVE"));
    QVERIFY(picture.ready);
    for (const auto &[name, value] : std::as_const(settings))
        QVERIFY(picture.node->setProperty(name.constData(), value));
    const QImage off = picture.at(TextPicture::whole);
    QVERIFY(!extentOf(off, 20).isEmpty());
    picture.turn(true, true);
    const int apart = largestDifference(picture.at(TextPicture::whole), off);
    QVERIFY2(apart <= TextPicture::asGoodAsNothing, qPrintable(QString::number(apart)));
    picture.turn(false, false);
    QTest::qWait(0);
    QCOMPARE(picture.at(TextPicture::whole), off); // and all of it can be had back

    // What it would look like if it had moved.
    picture.node->setProperty("posX", picture.node->property("posX").toDouble() + 0.5 / 640.0);
    QVERIFY(largestDifference(picture.at(TextPicture::whole), off) > 5 * TextPicture::asGoodAsNothing);
}

void TestCanvas::aGlitchTearsTheLine()
{
    NEEDS_A_DISPLAY();
    TextPicture picture(QStringLiteral("DON'T LEAVE"));
    QVERIFY(picture.ready);
    picture.node->setProperty("color", QColor(200, 200, 200));
    const QImage off = picture.at(TextPicture::torn);
    picture.turn(true, false);
    const QImage torn = picture.at(TextPicture::torn);
    QVERIFY(pixelsApart(torn, off) > 500);

    // Its colours come apart, and it never flashes.
    int coloured = 0;
    int brightest = 0;
    for (int y = 0; y < torn.height(); ++y) {
        for (int x = 0; x < torn.width(); ++x) {
            const QRgb p = torn.pixel(x, y);
            coloured += std::abs(qRed(p) - qBlue(p)) > 60;
            brightest = std::max({brightest, qRed(p), qGreen(p), qBlue(p)});
        }
    }
    QVERIFY(coloured > 100);
    QVERIFY2(brightest <= 203, qPrintable(QString::number(brightest)));

    picture.node->setProperty("glitchSplit", 0.0);
    const QImage plain = picture.at(TextPicture::torn);
    QVERIFY(pixelsApart(plain, off) > 500); // torn all the same
    for (int y = 0; y < plain.height(); ++y) {
        for (int x = 0; x < plain.width(); ++x)
            QVERIFY(qRed(plain.pixel(x, y)) == qBlue(plain.pixel(x, y)));
    }

    // Quiet, or not its turn.
    for (const char *setting : {"glitchAmount", "glitchOften"}) {
        const QVariant was = picture.node->property(setting);
        picture.node->setProperty(setting, 0.0);
        QVERIFY(largestDifference(picture.at(TextPicture::torn), off) <= TextPicture::asGoodAsNothing);
        picture.node->setProperty(setting, was);
    }
    // And a link that has the amount at 0 brings it on.
    picture.node->setProperty("glitchAmount", 0.0);
    picture.node->setDriven(QStringLiteral("glitchAmount"), 1.0);
    picture.node->setLive(QStringLiteral("glitchAmount"), 1.0);
    QVERIFY(pixelsApart(picture.at(TextPicture::torn), off) > 500);
}

void TestCanvas::aTornLineIsNotCutOff()
{
    // As violent as it gets, with the box no wider than the text. Every slice only moves, so
    // whatever was lit still is: a row of pixels has as much light in it as before.
    NEEDS_A_DISPLAY();
    TextPicture picture(QStringLiteral("HHHHHH"));
    QVERIFY(picture.ready);
    const auto light = [](const QImage &image) {
        QList<int> rows;
        for (int y = 0; y < image.height(); ++y) {
            int sum = 0;
            for (int x = 0; x < image.width(); ++x)
                sum += qGreen(image.pixel(x, y));
            rows << sum;
        }
        return rows;
    };
    const QImage off = picture.at(TextPicture::torn);
    picture.node->setProperty("sizeW", (extentOf(off).width() + 6) / 640.0);
    picture.node->setProperty("sizeH", 0.05);
    const QList<int> before = light(picture.at(TextPicture::torn));
    picture.turn(true, false);
    picture.node->setProperty("glitchAmount", 1.0);
    picture.node->setProperty("glitchOften", 1.0);
    for (int i = 0; i < 20; ++i) {
        const QList<int> now = light(picture.at(i / 20.0 + 0.01));
        for (int y = 0; y < now.size(); ++y)
            QVERIFY2(qAbs(now.at(y) - before.at(y)) <= 0.02 * before.at(y) + 20,
                     qPrintable(QStringLiteral("row %1: %2, was %3").arg(y).arg(now.at(y)).arg(before.at(y))));
    }
}

void TestCanvas::aStreakLightsWhereItIs_data()
{
    QTest::addColumn<QString>("alignment");
    for (const char *name : {"left", "center", "right"})
        QTest::newRow(name) << QString::fromLatin1(name);
}

void TestCanvas::aStreakLightsWhereItIs()
{
    // The box is as wide as the canvas and the text is not. The streak belongs to the text.
    NEEDS_A_DISPLAY();
    QFETCH(QString, alignment);
    TextPicture picture(QStringLiteral("HHHHHHHHHH"));
    QVERIFY(picture.ready);
    picture.node->setProperty("alignment", alignment);
    picture.node->setProperty("sweepColor", QColor(Qt::red));
    picture.node->setProperty("sweepGlow", 0.0);
    const QRect line = extentOf(picture.at(TextPicture::torn));
    picture.turn(false, true);

    // Where it is redder than it is anything else, from the left of the text to the right.
    const auto redAt = [&](double seconds) {
        const QImage image = picture.at(seconds);
        double sum = 0.0;
        double weight = 0.0;
        for (int y = line.top(); y <= line.bottom(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                const double red = qRed(image.pixel(x, y)) - qBlue(image.pixel(x, y));
                sum += red * x;
                weight += red;
            }
        }
        return weight > 500 ? (sum / weight - line.left()) / line.width() : -1.0;
    };
    const double early = redAt(0.25);
    const double middle = redAt(0.45);
    const double late = redAt(0.65);
    QVERIFY2(std::abs(middle - 0.5) < 0.05, qPrintable(QString::number(middle)));
    QVERIFY(early > 0.0 && early < middle - 0.15);
    QVERIFY(late < 1.0 && late > middle + 0.15);
    QCOMPARE(redAt(TextPicture::whole), -1.0);

    // Both ends of the line are as white as ever while it is in the middle.
    const QImage image = picture.at(0.45);
    for (const int x : {line.left() + 3, line.right() - 3})
        QVERIFY(qBlue(image.pixel(x, line.center().y())) > 250);

    // Light spills over the letters when it glows, and only there.
    picture.node->setProperty("sweepGlow", 1.0);
    const QImage glowing = picture.at(0.45);
    const QRect lit = extentOf(glowing, 8);
    QVERIFY(lit.top() < line.top() - 3 && lit.bottom() > line.bottom() + 3);
    QVERIFY(qAbs(lit.left() - line.left()) <= 2 && qAbs(lit.right() - line.right()) <= 2);
}

void TestCanvas::aStreakKeepsTheTextAsSeeThrough()
{
    // The streak in the colour of the text itself: then there is nothing to see of it. If it made
    // the letters more solid, the green behind them would show less.
    NEEDS_A_DISPLAY();
    TextPicture picture(QStringLiteral("HHHHHH"));
    QVERIFY(picture.ready);
    picture.canvas->setProperty("canvasColor", QColor(0, 160, 0));
    picture.node->setProperty("color", QColor(255, 0, 0, 0x80));
    picture.node->setProperty("sweepColor", QColor(255, 0, 0));
    picture.node->setProperty("sweepGlow", 0.0);
    const QImage off = picture.at(0.45);
    picture.turn(false, true);
    QVERIFY(largestDifference(picture.at(0.45), off) <= TextPicture::asGoodAsNothing);
}

void TestCanvas::effectsTakeAnyValue_data()
{
    using Settings = QList<std::pair<QByteArray, QVariant>>;
    QTest::addColumn<Settings>("settings");
    QTest::addColumn<bool>("writes");
    QTest::newRow("below") << Settings{{"glitchAmount", -1.0}, {"glitchOften", -1.0},
                                       {"glitchSplit", -1.0}, {"sweepWidth", -1.0}, {"sweepGlow", -1.0}}
                           << true;
    QTest::newRow("nothing") << Settings{{"glitchSplit", 0.0}, {"sweepWidth", 0.0},
                                         {"sweepEvery", 0.0}, {"sweepTakes", 0.0}}
                             << true;
    QTest::newRow("far above") << Settings{{"glitchAmount", 9.0}, {"glitchOften", 9.0},
                                           {"glitchSplit", 5.0}, {"sweepWidth", 50.0}, {"sweepGlow", 9.0}}
                               << true;
    QTest::newRow("no text") << Settings{{"text", QString()}} << false;
    QTest::newRow("tiny") << Settings{{"fontScale", 0.0}} << false;
    QTest::newRow("huge") << Settings{{"fontScale", 3.0}, {"text", QStringLiteral("H")}} << true;
}

void TestCanvas::effectsTakeAnyValue()
{
    // Typed, driven there by a link, or read from a file.
    NEEDS_A_DISPLAY();
    using Settings = QList<std::pair<QByteArray, QVariant>>;
    QFETCH(Settings, settings);
    QFETCH(bool, writes);
    TextPicture picture(QStringLiteral("HHHH"));
    QVERIFY(picture.ready);
    picture.turn(true, true);
    for (const auto &[name, value] : std::as_const(settings))
        QVERIFY(picture.node->setProperty(name.constData(), value));
    for (const double seconds : {0.05, TextPicture::torn, TextPicture::whole}) {
        const QImage image = picture.at(seconds);
        if (writes)
            QVERIFY(extentOf(image).width() > 20);
    }
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join(QLatin1Char('\n'))));
}

void TestCanvas::aSizeThatFollowsTheMusicKeepsItsTexture()
{
    // A texture of another size is another texture, and there would be a new one every frame.
    TextPicture picture(QStringLiteral("DON'T LEAVE"));
    QVERIFY(picture.canvas);
    picture.turn(true, true);
    const QQuickItem *effects = itemOf(frameAt(picture.canvas.get(), 0), "TextEffects");
    QVERIFY(effects);
    QSet<std::pair<int, int>> sizes;
    for (int i = 0; i <= 60; ++i) {
        picture.node->setLive(QStringLiteral("fontScale"), 0.12 + 0.012 * i / 60.0);
        const QRectF room = effects->property("room").toRectF();
        sizes.insert({int(room.width()), int(room.height())});
    }
    QVERIFY2(sizes.size() <= 3, qPrintable(QString::number(sizes.size())));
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

void TestCanvas::aLineIsSetLikeText_data()
{
    QTest::addColumn<QString>("alignment");
    for (const char *alignment : {"left", "center", "right"})
        QTest::newRow(alignment) << QString::fromLatin1(alignment);
}

void TestCanvas::aLineIsSetLikeText()
{
    // The same words, size and font as a Text node's come out in the same place.
    NEEDS_A_DISPLAY();
    QFETCH(QString, alignment);
    LyricsPicture picture(QStringLiteral("Some words"));
    QVERIFY(picture.ready);
    Node *text = picture.graph.nodeById(picture.graph.addNode(QStringLiteral("text"), 0, 0));
    text->setProperty("text", QStringLiteral("Some words"));
    // 18 px, because a Text node's size is a whole number of them.
    for (Node *node : {static_cast<Node *>(picture.node), text}) {
        for (const auto &[name, value] : std::initializer_list<std::pair<const char *, QVariant>>{
                 {"posX", 0.4}, {"posY", 0.6}, {"sizeW", 0.7}, {"sizeH", 0.3}, {"fontScale", 0.1},
                 {"fontWeight", 400}, {"alignment", alignment}}) {
            QVERIFY2(node->setProperty(name, value), name);
        }
    }
    const QRect lyrics = extentOf(picture.at());
    QVERIFY(lyrics.width() > 60);
    QVERIFY(picture.graph.link(text->nodeId(), 1, QStringLiteral("visual"))); // in its place
    const QRect plain = extentOf(picture.at());
    for (const int off : {lyrics.left() - plain.left(), lyrics.right() - plain.right(),
                          lyrics.top() - plain.top(), lyrics.bottom() - plain.bottom()}) {
        QVERIFY2(qAbs(off) <= 1, qPrintable(QStringLiteral("%1 px").arg(off)));
    }
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join(QLatin1Char('\n'))));
}

void TestCanvas::aLineFitsItsBox()
{
    NEEDS_A_DISPLAY();
    LyricsPicture picture(QStringLiteral("Quite a few more words than there is any room for in here"));
    QVERIFY(picture.ready);
    picture.node->setProperty("sizeW", 0.6); // from 64 to 256
    picture.node->setProperty("sizeH", 0.4);
    picture.node->setProperty("fontScale", 0.1);

    // Smaller until it is as wide as the box, and in one row.
    const QRect shrunk = extentOf(picture.at());
    QVERIFY2(shrunk.left() >= 63 && shrunk.right() <= 257, qPrintable(QString::number(shrunk.width())));
    QVERIFY(shrunk.width() > 185);
    QVERIFY(shrunk.height() < 14);

    // As large as it was asked for, in as many rows as that takes.
    picture.node->setProperty("tooLong", QStringLiteral("wrap"));
    const QRect wrapped = extentOf(picture.at());
    QVERIFY2(wrapped.left() >= 63 && wrapped.right() <= 257, qPrintable(QString::number(wrapped.width())));
    QVERIFY2(wrapped.height() > 45, qPrintable(QString::number(wrapped.height())));
    QVERIFY(qAbs(wrapped.center().y() - 90) <= 4);

    // A translation is a second row, and both have to be in the strip.
    picture.node->setProperty("tooLong", QStringLiteral("shrink"));
    picture.node->setProperty("lyrics", QStringLiteral("[00:00.00]Himmel\n[00:00.00]Heaven"));
    picture.node->setProperty("sizeH", 0.1); // from 81 to 99
    const QRect both = extentOf(picture.at());
    QVERIFY2(both.top() >= 80 && both.bottom() <= 99, qPrintable(QString::number(both.height())));
    QVERIFY(both.height() > 11);
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join(QLatin1Char('\n'))));
}

void TestCanvas::theLineIsTheSameAtEverySize_data()
{
    QTest::addColumn<QString>("tooLong");
    QTest::newRow("in one row") << QStringLiteral("shrink");
    QTest::newRow("in several") << QStringLiteral("wrap");
}

void TestCanvas::theLineIsTheSameAtEverySize()
{
    // A preview and a 4K export of it. Laid out by the pixel, the two would round the letters'
    // widths differently, and now and then break a line at another word.
    NEEDS_A_DISPLAY();
    QFETCH(QString, tooLong);
    const QString words = QStringLiteral("Words enough that some of them may have to go in another row");
    QList<QRect> extents;
    for (const int scale : {1, 4}) {
        LyricsPicture picture(words, QSize(320, 180) * scale);
        QVERIFY(picture.ready);
        picture.node->setProperty("sizeW", 0.5);
        picture.node->setProperty("fontScale", 0.093);
        picture.node->setProperty("tooLong", tooLong);
        const QRect extent = extentOf(picture.at());
        QVERIFY(!extent.isEmpty());
        extents << QRect(extent.topLeft() / scale, extent.bottomRight() / scale);
    }
    const QRect small = extents.constFirst();
    const QRect large = extents.constLast();
    for (const int off : {small.left() - large.left(), small.right() - large.right(),
                          small.top() - large.top(), small.bottom() - large.bottom()}) {
        QVERIFY2(qAbs(off) <= 1, qPrintable(QStringLiteral("%1 px").arg(off)));
    }
}

void TestCanvas::nothingIsDrawnBetweenLines()
{
    NEEDS_A_DISPLAY();
    LyricsPicture picture(QStringLiteral("Words"));
    QVERIFY(picture.ready);
    picture.node->setProperty("lyrics", QStringLiteral("[00:01.00]Words\n[00:03.00]\n[00:05.00]More"));
    QVERIFY(extentOf(picture.at(0.5), 0).isEmpty());
    QVERIFY(!extentOf(picture.at(2.0)).isEmpty());
    QVERIFY(extentOf(picture.at(4.0), 0).isEmpty());
    // Half on is half as bright.
    const QImage whole = picture.at(2.0);
    const QImage half = picture.at(1.1);
    int brightest = 0;
    for (int y = 0; y < half.height(); ++y) {
        for (int x = 0; x < half.width(); ++x)
            brightest = std::max(brightest, qGray(half.pixel(x, y)));
    }
    QVERIFY2(qAbs(brightest - 128) <= 3, qPrintable(QString::number(brightest)));
    QVERIFY(qAbs(extentOf(half, 30).width() - extentOf(whole).width()) <= 2);
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join(QLatin1Char('\n'))));
}

void TestCanvas::oneLineFollowsAnotherAtOnce()
{
    // With nothing between them there is no moment for the items of the last line to go away in.
    NEEDS_A_DISPLAY();
    QTest::failOnWarning(QRegularExpression(QStringLiteral(".")));
    for (const char *pieces : {"line", "words", "letters"}) {
        LyricsPicture picture(QStringLiteral("Words"));
        QVERIFY(picture.ready);
        picture.node->setProperty("lyrics", QStringLiteral("[00:01.00]A longer line than that\n[00:02.00]Short"
                                                           "\n[00:03.00]Again a long one"));
        picture.node->setProperty("lineGap", 0.0);
        picture.node->setProperty("inTime", 0.0);
        picture.node->setProperty("outTime", 0.0);
        picture.node->setProperty("inPieces", QString::fromLatin1(pieces));
        const QImage first = picture.at(1.99);
        const QImage second = picture.at(2.0);
        const QImage third = picture.at(3.0);
        QVERIFY(!extentOf(second).isEmpty());
        QVERIFY(extentOf(second).width() < extentOf(first).width() / 2);
        QVERIFY(extentOf(third).width() > extentOf(second).width() * 2);
        QCOMPARE(pixelsApart(picture.at(1.99), first), 0);
    }
}

void TestCanvas::aSizeThatFollowsTheMusicStartsNothingOver()
{
    // It is another size every frame, and making the letters anew every frame would show.
    LyricsPicture picture(QStringLiteral("Words"));
    QVERIFY(picture.canvas);
    picture.node->setProperty("inPieces", QStringLiteral("letters"));
    picture.node->showAt(2.0, 1.0);
    QQuickItem *frame = frameAt(picture.canvas.get(), 0);
    QVERIFY(frame);
    for (const char *tooLong : {"shrink", "wrap"}) {
        picture.node->setProperty("tooLong", QString::fromLatin1(tooLong));
        const QPointer<QQuickItem> letter = itemOf(itemOf(frame, "QQuickRepeater")->parentItem(), "QQuickText");
        QVERIFY(letter);
        const QString size = QStringLiteral("fontScale");
        for (const double now : {0.05, 0.06, 0.055}) {
            picture.node->setLive(size, now);
            QVERIFY(letter);
        }
    }
}

void TestCanvas::theGlowFadesWithItsLetter()
{
    // Half on is half way between nothing and all of it, everywhere: in the letters, in the glow
    // around them and in the shadow. Fading the letters over a glow that is whole would show the
    // glow through them, brightest where the letters should be.
    NEEDS_A_DISPLAY();
    LyricsPicture picture(QStringLiteral("Words"));
    QVERIFY(picture.ready);
    picture.canvas->setProperty("canvasColor", QColor(128, 128, 128)); // so that a shadow shows
    picture.node->setProperty("lyrics", QStringLiteral("[00:01.00]Words"));
    picture.node->setProperty("fontScale", 0.2);
    picture.node->setProperty("glowEnabled", true);
    picture.node->setProperty("glowColor", QColor(QStringLiteral("#4a63d8")));
    picture.node->setProperty("shadowEnabled", true);
    picture.node->setProperty("shadowColor", QColor(0, 0, 0, 200));
    picture.node->setProperty("shadowX", 0.03);
    picture.node->setProperty("shadowY", 0.03);
    const QImage none = picture.at(0.5);
    const QImage whole = picture.at(2.0);
    const QImage half = picture.at(1.1);
    QVERIFY(largestDifference(none, whole) > 100);

    int off = 0;
    bool glows = false;
    bool shades = false;
    for (int y = 0; y < half.height(); ++y) {
        for (int x = 0; x < half.width(); ++x) {
            const QRgb all = whole.pixel(x, y);
            const QRgb nil = none.pixel(x, y);
            const QRgb now = half.pixel(x, y);
            off = std::max({off, qAbs(qRed(now) - (qRed(all) + qRed(nil)) / 2),
                            qAbs(qGreen(now) - (qGreen(all) + qGreen(nil)) / 2),
                            qAbs(qBlue(now) - (qBlue(all) + qBlue(nil)) / 2)});
            glows = glows || qBlue(all) - qRed(all) > 60;
            shades = shades || qGray(all) < 80;
        }
    }
    QVERIFY(glows);
    QVERIFY(shades);
    QVERIFY2(off <= 6, qPrintable(QStringLiteral("%1 of 255").arg(off)));
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join(QLatin1Char('\n'))));
}

void TestCanvas::nothingIsCutOff_data()
{
    QTest::addColumn<QVariantMap>("settings");
    using Map = QVariantMap;
    QTest::newRow("a wide glow") << Map{{"glowSize", 0.05}, {"glowStrength", 6.0}};
    QTest::newRow("letters taller than the box") << Map{{"fontScale", 0.4}, {"sizeH", 0.05}};
    QTest::newRow("a shadow far away") << Map{{"glowEnabled", false}, {"shadowX", -0.3}, {"shadowY", 0.25}};
    QTest::newRow("a shadow far away, the other way")
        << Map{{"glowEnabled", false}, {"shadowX", 0.3}, {"shadowY", -0.25}};
    QTest::newRow("a line as wide as the box") << Map{{"sizeW", 0.4}, {"fontScale", 0.3}};
}

void TestCanvas::nothingIsCutOff()
{
    NEEDS_A_DISPLAY();
    QFETCH(QVariantMap, settings);
    LyricsPicture picture(QStringLiteral("Words"), QSize(640, 360));
    QVERIFY(picture.ready);
    for (const auto &[name, value] : std::initializer_list<std::pair<const char *, QVariant>>{
             {"color", QColor(Qt::transparent)}, // letters do have edges
             {"glowEnabled", true}, {"glowColor", QColor(Qt::white)}, {"glowSize", 0.03},
             {"shadowEnabled", true}, {"shadowColor", QColor(Qt::white)}, {"shadowSize", 0.03},
             {"fontScale", 0.15}}) {
        QVERIFY2(picture.node->setProperty(name, value), name);
    }
    for (auto it = settings.cbegin(); it != settings.cend(); ++it)
        QVERIFY2(picture.node->setProperty(qPrintable(it.key()), it.value()), qPrintable(it.key()));

    // A blurred edge fades to nothing. One that is cut has light right beside black.
    const QImage image = picture.at();
    QVERIFY(!extentOf(image).isEmpty());
    int step = 0;
    for (int y = 1; y < image.height(); ++y) {
        for (int x = 1; x < image.width(); ++x) {
            const int here = qGray(image.pixel(x, y));
            for (const int there : {qGray(image.pixel(x - 1, y)), qGray(image.pixel(x, y - 1))}) {
                if (here == 0 || there == 0)
                    step = std::max(step, qAbs(here - there));
            }
        }
    }
    QVERIFY2(step <= 5, qPrintable(QString::number(step)));
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join(QLatin1Char('\n'))));
}

void TestCanvas::offCostsNothing()
{
    // Each blurred copy is two passes over textures of its own.
    LyricsPicture picture(QStringLiteral("Words"));
    QVERIFY(picture.canvas);
    QQuickItem *frame = frameAt(picture.canvas.get(), 0);
    QVERIFY(frame);
    QVERIFY(!itemOf(frame, "LyricsBlur"));
    picture.node->setProperty("shadowEnabled", true);
    QVERIFY(itemOf(frame, "LyricsBlur"));
    picture.node->setProperty("shadowEnabled", false);
    picture.node->setProperty("glowEnabled", true);
    QVERIFY(itemOf(frame, "LyricsBlur"));
}

void TestCanvas::picturesInALineKeepTheirColours()
{
    NEEDS_A_DISPLAY();
    LyricsPicture picture(QStringLiteral("\U0001F34E")); // a red apple
    QVERIFY(picture.ready);
    picture.node->setProperty("lyrics", QStringLiteral("[00:01.00]\U0001F34E"));
    picture.node->setProperty("fontScale", 0.5);
    picture.node->setProperty("color", QColor(Qt::white));
    const auto red = [](const QImage &image) {
        int most = 0;
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x)
                most = std::max(most, qRed(image.pixel(x, y)) - qBlue(image.pixel(x, y)));
        }
        return most;
    };
    Node *text = picture.graph.nodeById(picture.graph.addNode(QStringLiteral("text"), 0, 0));
    text->setProperty("text", QStringLiteral("\U0001F34E"));
    text->setProperty("fontScale", 0.5);
    const QImage lyrics = picture.at(2.0);
    const int half = red(picture.at(1.1));
    QVERIFY(picture.graph.link(text->nodeId(), 1, QStringLiteral("visual")));
    const int plain = red(picture.at(2.0));
    if (plain < 60)
        QSKIP("no font with coloured pictures here");
    QVERIFY2(qAbs(red(lyrics) - plain) <= 12, qPrintable(QString::number(red(lyrics))));
    QVERIFY2(qAbs(half - plain / 2) <= 12, qPrintable(QString::number(half))); // and fades like the rest
}

void TestCanvas::piecesLandWhereTheLineWould_data()
{
    QTest::addColumn<QString>("line");
    QTest::addColumn<QVariantMap>("settings");
    using Map = QVariantMap;
    const auto row = [](const char *name, const char *line, const Map &settings) {
        QTest::newRow(name) << QString::fromUtf8(line) << settings;
    };
    row("letters that are kerned", "AVATAR To Te Wa. Yo, LTAV", {});
    row("two rows", "Lights come on/Es wird hell", {});
    row("wrapped", "Words enough that some of them have to go in another row",
        {{"tooLong", "wrap"}, {"sizeW", 0.5}});
    row("wrapped, to the right", "Words enough that some of them have to go in another row",
        {{"tooLong", "wrap"}, {"sizeW", 0.5}, {"alignment", "right"}});
    row("made smaller", "Words enough that this line has to be made a good deal smaller", {{"sizeW", 0.5}});
    row("spaced and slanted", "Spaced out", {{"letterSpacing", 0.2}, {"italic", true}, {"alignment", "left"}});
    row("Japanese", "夜の海に灯りがともる", {});
    // A row can end in the middle of a word, where there are no spaces or where there is no room.
    row("wrapped between two letters", "夜の海に灯りがともる夜の海",
        {{"tooLong", "wrap"}, {"sizeW", 0.3}});
    row("a word longer than a row", "An uncharacteristically long one",
        {{"tooLong", "wrap"}, {"sizeW", 0.3}});
    row("a word longer than a row, to the right", "An uncharacteristically long one",
        {{"tooLong", "wrap"}, {"sizeW", 0.3}, {"alignment", "right"}});
    row("two scripts, wrapped", "Tonight 夜の海に灯りがともる we go",
        {{"tooLong", "wrap"}, {"sizeW", 0.4}});
    row("two scripts", "Tonight 夜の海 we go/Heute Nacht \U0001F30A am Meer", {});
    row("from right to left", "أضواء على البحر", {});
}

void TestCanvas::piecesLandWhereTheLineWould()
{
    // Or a line would jump the moment it was all there, or as it began to go.
    NEEDS_A_DISPLAY();
    QFETCH(QString, line);
    QFETCH(QVariantMap, settings);
    LyricsPicture picture(line, QSize(640, 360));
    QVERIFY(picture.ready);
    picture.node->setProperty("fontScale", 0.08);
    picture.node->setProperty("sizeH", 0.5);
    for (auto it = settings.cbegin(); it != settings.cend(); ++it)
        QVERIFY2(picture.node->setProperty(qPrintable(it.key()), it.value()), qPrintable(it.key()));

    const QImage whole = picture.at();
    QVERIFY(!extentOf(whole).isEmpty());
    for (const char *pieces : {"words", "letters"}) {
        picture.node->setProperty("inPieces", QString::fromLatin1(pieces));
        const QImage split = picture.at();
        QVERIFY(picture.node->pieces().size() > 1 || !line.contains(u' '));
        // Qt fills a single pixel here and there of a curve differently wherever it is drawn. A
        // tenth of a pixel to the side would be hundreds.
        const int apart = pixelsApart(split, whole);
        QVERIFY2(apart <= 5, qPrintable(QStringLiteral("%1: %2 pixels").arg(QLatin1String(pieces)).arg(apart)));
    }
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join(QLatin1Char('\n'))));
}

void TestCanvas::everyWayOfComingOnMovesThePicture_data()
{
    QTest::addColumn<QString>("way");
    QTest::addColumn<QString>("setting");
    QTest::addColumn<QVariant>("value");
    for (const char *way : {"in", "out"}) {
        const auto row = [way](const char *setting, const QVariant &value) {
            QTest::addRow("%s%s %s", way, setting, qPrintable(value.toString()))
                << QString::fromLatin1(way) << QString::fromLatin1(setting) << value;
        };
        row("Pieces", "line");
        row("Pieces", "letters");
        row("Overlap", 0.0);
        row("Order", "backward");
        row("Order", "middle");
        row("Order", "random");
        row("Fade", false);
        row("SlideX", 0.1);
        row("SlideY", -0.1);
        row("Zoom", 0.2);
        row("Zoom", 3.0);
        row("Turn", 60.0);
        row("Blur", 0.03);
        row("Movement", "soft");
        row("Movement", "overshoot");
    }
}

void TestCanvas::everyWayOfComingOnMovesThePicture()
{
    NEEDS_A_DISPLAY();
    QFETCH(QString, way);
    QFETCH(QString, setting);
    QFETCH(QVariant, value);
    LyricsPicture picture(QStringLiteral("Words"));
    QVERIFY(picture.ready);
    picture.node->setProperty("lyrics", QStringLiteral("[00:01.00]So we go on\n[00:09.00]"));
    picture.node->setProperty("fontScale", 0.15);
    picture.node->setProperty("shadowEnabled", true);
    for (const char *side : {"in", "out"}) {
        picture.node->setProperty(QByteArray(side) + "Time", 1.0);
        picture.node->setProperty(QByteArray(side) + "Pieces", QStringLiteral("words"));
    }
    const double during = way == QLatin1String("in") ? 1.4 : 8.6;
    const QImage before = picture.at(during);
    const QImage there = picture.at(5.0);
    QCOMPARE(picture.at(during), before); // or a difference would mean nothing

    QVERIFY(picture.node->setProperty(qPrintable(way + setting), value));
    QVERIFY(largestDifference(picture.at(during), before) > 20);
    QVERIFY(!extentOf(picture.at(during), 30).isEmpty()); // moved, not gone
    // And once it is there, it is there: nothing of it is left on a line that is not moving.
    QVERIFY2(largestDifference(picture.at(5.0), there) <= 2,
             qPrintable(QString::number(largestDifference(picture.at(5.0), there))));
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join(QLatin1Char('\n'))));
}

void TestCanvas::aLineThatMovesIsNotCutOff_data()
{
    QTest::addColumn<double>("x");
    QTest::addColumn<double>("y");
    QTest::newRow("from the right") << 0.5 << 0.0;
    QTest::newRow("from the left") << -0.5 << 0.0;
    QTest::newRow("from below") << 0.0 << 0.8;
    QTest::newRow("from above") << 0.0 << -0.8;
    QTest::newRow("from the corner") << 0.5 << -0.8;
}

void TestCanvas::aLineThatMovesIsNotCutOff()
{
    // Half way in, the picture is the one of a line that is there, moved by half as much.
    NEEDS_A_DISPLAY();
    QFETCH(double, x);
    QFETCH(double, y);
    LyricsPicture picture(QStringLiteral("Words"));
    QVERIFY(picture.ready);
    picture.node->setProperty("lyrics", QStringLiteral("[00:01.00]Words"));
    picture.node->setProperty("sizeW", 0.3);
    picture.node->setProperty("sizeH", 0.1);
    picture.node->setProperty("inTime", 1.0);
    picture.node->setProperty("inFade", false);
    picture.node->setProperty("shadowEnabled", true);
    picture.node->setProperty("shadowColor", QColor(Qt::white));
    picture.node->setProperty("shadowSize", 0.03);
    const QImage there = picture.at(3.0);
    const QRect extent = extentOf(there, 0);

    picture.node->setProperty("inSlideX", x);
    picture.node->setProperty("inSlideY", y);
    QVERIFY(extentOf(picture.at(1.0), 0).isEmpty()); // not begun, and it does not fade
    const QImage half = picture.at(1.5);
    const QPoint moved(qRound(x * 160), qRound(y * 90));
    QCOMPARE(extentOf(half, 0), extent.translated(moved));
    QVERIFY(largestDifference(half.copy(extent.translated(moved)), there.copy(extent)) <= 2);
}

void TestCanvas::whatIsFarAwayTakesNoRoom()
{
    // Everything a line can reach is in one texture. A graphics card has a largest one, often no
    // more than four times as wide as a 4K video, and draws nothing at all beyond that.
    LyricsPicture picture(QStringLiteral("Words enough to fill the width of the box, or nearly so"), QSize(640, 360));
    QVERIFY(picture.canvas);
    const std::pair<const char *, double> settings[] = {
        {"inZoom", 5.0}, {"inSlideX", -3.0}, {"inSlideY", -3.0}, {"outSlideX", 3.0}, {"outSlideY", 3.0},
        {"outBlur", 0.5}};
    for (const auto &[name, value] : settings)
        picture.node->setProperty(name, value);
    picture.node->showAt(2.0, 1.0);
    const QRectF room = frameAt(picture.canvas.get(), 0)->property("room").toRectF();
    QVERIFY2(room.width() >= 3 * 640 - 64 && room.width() <= 3 * 640 + 64, qPrintable(QString::number(room.width())));
    QVERIFY2(room.height() <= 3 * 360 + 64, qPrintable(QString::number(room.height())));
}

void TestCanvas::aLineTurnsAndGrowsAboutItsOwnMiddle_data()
{
    QTest::addColumn<QString>("alignment");
    QTest::addColumn<QString>("tooLong");
    for (const char *alignment : {"left", "center", "right"}) {
        for (const char *tooLong : {"shrink", "wrap"})
            QTest::addRow("%s, %s", alignment, tooLong) << QString::fromLatin1(alignment)
                                                        << QString::fromLatin1(tooLong);
    }
}

void TestCanvas::aLineTurnsAndGrowsAboutItsOwnMiddle()
{
    NEEDS_A_DISPLAY();
    QFETCH(QString, alignment);
    QFETCH(QString, tooLong);
    LyricsPicture picture(QStringLiteral("Words"), QSize(640, 360));
    QVERIFY(picture.ready);
    picture.node->setProperty("lyrics", QStringLiteral("[00:01.00]HHHHHH"));
    picture.node->setProperty("alignment", alignment);
    picture.node->setProperty("tooLong", tooLong);
    picture.node->setProperty("sizeW", 0.6);
    picture.node->setProperty("inTime", 1.0);
    picture.node->setProperty("inFade", false);
    const QRect there = extentOf(picture.at(3.0));
    QVERIFY(there.width() > 60);

    picture.node->setProperty("inZoom", 3.0); // twice the size half way
    const QRect grown = extentOf(picture.at(1.5));
    QVERIFY2(qAbs(grown.width() - 2 * there.width()) <= 3, qPrintable(QString::number(grown.width())));
    QVERIFY(qAbs(grown.height() - 2 * there.height()) <= 3);
    QVERIFY((grown.center() - there.center()).manhattanLength() <= 3);

    picture.node->setProperty("inZoom", 1.0);
    picture.node->setProperty("inTurn", 180.0); // on its side half way
    const QRect turned = extentOf(picture.at(1.5));
    QVERIFY2(qAbs(turned.height() - there.width()) <= 3, qPrintable(QString::number(turned.height())));
    QVERIFY(qAbs(turned.width() - there.height()) <= 3);
    QVERIFY((turned.center() - there.center()).manhattanLength() <= 3);
}

void TestCanvas::aWordInTwoRowsMovesAsOne()
{
    NEEDS_A_DISPLAY();
    LyricsPicture picture(QStringLiteral("Words"), QSize(640, 360));
    QVERIFY(picture.ready);
    // The long word goes first, and the short one is not there until it has arrived.
    picture.node->setProperty("lyrics", QStringLiteral("[00:01.00]H HHHHHHHHHHHHHH"));
    picture.node->setProperty("tooLong", QStringLiteral("wrap"));
    picture.node->setProperty("sizeW", 0.3);
    picture.node->setProperty("posY", 0.5);
    picture.node->setProperty("inTime", 2.0);
    picture.node->setProperty("inPieces", QStringLiteral("words"));
    picture.node->setProperty("inOrder", QStringLiteral("backward"));
    picture.node->setProperty("inOverlap", 0.0);
    picture.node->setProperty("inFade", false);
    const QRect there = extentOf(picture.at(2.0));
    QVERIFY2(there.height() > 25, "two rows of it");

    picture.node->setProperty("inZoom", 3.0); // twice the size half way
    const QRect grown = extentOf(picture.at(1.5));
    QVERIFY2(qAbs(grown.width() - 2 * there.width()) <= 3, qPrintable(QString::number(grown.width())));
    QVERIFY2(qAbs(grown.height() - 2 * there.height()) <= 3, qPrintable(QString::number(grown.height())));
    QVERIFY((grown.center() - there.center()).manhattanLength() <= 3);

    // And is all there on the way.
    picture.node->setProperty("inZoom", 1.0);
    picture.node->setProperty("inTurn", 180.0);
    const QRect turned = extentOf(picture.at(1.5));
    QVERIFY2(qAbs(turned.height() - there.width()) <= 3, qPrintable(QString::number(turned.height())));
    QVERIFY((turned.center() - there.center()).manhattanLength() <= 3);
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
    QTest::newRow("mask") << QStringLiteral("mask") << QStringLiteral("layerEffects");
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
