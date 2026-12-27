#include "ElementPictures.h"
#include "NodeGraph.h"
#include "Project.h"
#include "RenderList.h"

#include <QElapsedTimer>
#include <QPainter>
#include <QQuickImageProvider>
#include <QSignalSpy>
#include <QTest>

#include <limits>
#include <memory>

using namespace mv;

namespace {

/// A copy of an element as the canvas gives it: nothing but `what` in it.
QImage element(QSize size, const QRect &what, QRgb premultiplied)
{
    QImage image(size, QImage::Format_ARGB32_Premultiplied);
    image.fill(0);
    for (int y = what.top(); y <= what.bottom(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x = what.left(); x <= what.right(); ++x)
            line[x] = premultiplied;
    }
    return image;
}

constexpr QSize kCell(480, 270);
constexpr QSize kCard(256, 144);
const QRgb kRed = qRgba(255, 0, 0, 255);
/// What an element with the `add` blend comes out as: colour, and no opacity.
const QRgb kLight = qRgba(200, 0, 0, 0);

/// The size of what is solid in a picture.
QSize solidSize(const QImage &image)
{
    QRect box;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            if (qAlpha(image.pixel(x, y)) > 128)
                box |= QRect(x, y, 1, 1);
        }
    }
    return box.size();
}

/// An Output, an Audio, and a text under a background that both reach the Output.
struct Fixture
{
    NodeGraph graph;
    Project project;
    ElementPictures pictures{&graph, &project};
    int output = 1, audio = 2, back = 0, text = 0, merge = 0;

    Fixture()
    {
        project.setGraph(&graph);
        graph.resetNodes({NodeGraph::createNode(QStringLiteral("output"), 1),
                          NodeGraph::createNode(QStringLiteral("audio"), 2)},
                         {});
        back = graph.addNode(QStringLiteral("background"), 0, 0);
        text = graph.addNode(QStringLiteral("text"), 0, 0);
        merge = graph.addNode(QStringLiteral("merge"), 0, 0);
        graph.link(back, merge, QStringLiteral("background"));
        graph.link(text, merge, QStringLiteral("foreground"));
        graph.link(merge, 1, QStringLiteral("visual"));
    }

    /// Take the sheet that is asked for, every element a solid square of its own.
    bool take(QRgb colour = kRed, int ticket = -1)
    {
        const QVariantList cells = pictures.cells();
        const int count = int(cells.size());
        QImage sheet(pictures.sheetSize(count), QImage::Format_ARGB32_Premultiplied);
        sheet.fill(0);
        QPainter painter(&sheet);
        for (int i = 0; i < count; ++i)
            painter.fillRect(QRect(pictures.cellPlace(i, count) + QPoint(40, 40), QSize(60, 60)),
                             QColor::fromRgba(colour));
        painter.end();
        return pictures.store(sheet, cells, ticket < 0 ? pictures.ticket() : ticket, false);
    }

    QImage card(int id)
    {
        const std::unique_ptr<QQuickImageProvider> provider(pictures.makeProvider());
        QSize size;
        return provider->requestImage(pictures.sourceOf(id).section(QLatin1Char('/'), 3), &size, {});
    }
};

QVariantMap cell(bool loose, int row)
{
    return {{QStringLiteral("loose"), loose}, {QStringLiteral("row"), row}};
}

} // namespace

/// The pictures on the cards: which elements they need, and how they are put together. How
/// the elements are copied off the canvas is in tst_ui.
class TestPictures : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void theBoxHoldsWhatIsDrawn();
    void aCardZoomsInOnWhatIsDrawn();
    void aCardStaysInsideTheCanvas();
    void aTallPictureIsNotSquashed();
    void addedLightDoesNotOverflow();
    void theBoxIsSteadyWhilePlaying();
    void onlyCardsInViewAreCopied();
    void nobodyIsToldWhileTheGraphIsHalfWay();
    void aSheetNeverGrowsPastItsLimit();
    void eachCardShowsItsOwnElements();
    void aSheetIsCutCleanlyOnAnyScreen_data();
    void aSheetIsCutCleanlyOnAnyScreen();
    void theOutputShowsTheWholePicture();
    void aHiddenNodeIsAbsentAndStillHasAPicture();
    void whatAMaskCutsWithIsNotAbsent();
    void aNodeThatLostItsInputsLosesItsPicture();
    void aSheetFromBeforeARewireIsDropped();
    void theSamePictureIsNotANewOne();
    void manyCardsOfOneElementAreAsQuickAsOne();
    void whatIsUnderThePointerFrontToBack();
};

void TestPictures::theBoxHoldsWhatIsDrawn()
{
    const QRect where(100, 50, 30, 20);
    QCOMPARE(pictures::drawnBox(element(kCell, where, kRed)), where);
    QCOMPARE(pictures::drawnBox(element(kCell, where, kLight)), where);
    QCOMPARE(pictures::drawnBox(element(kCell, where, qRgba(0, 0, 0, 255))), where);
    // The far end of a glow is not something anybody sees.
    QVERIFY(pictures::drawnBox(element(kCell, where, qRgba(19, 10, 0, 19))).isNull());
    QVERIFY(pictures::drawnBox(element(kCell, {}, 0)).isNull());
}

void TestPictures::aCardZoomsInOnWhatIsDrawn()
{
    const QRect small(300, 40, 20, 20);
    const QImage dot = element(kCell, small, kRed);
    const QImage card = pictures::compose({dot}, {}, pictures::framed(small, kCell), kCard);
    QCOMPARE(card.size(), kCard);
    const QSize seen = solidSize(card);
    QVERIFY2(seen.height() > kCard.height() / 4, qPrintable(QString::number(seen.height())));
    // Not blown up to the size of the card, though: it is a small thing and should look it.
    QVERIFY2(seen.height() < kCard.height() * 3 / 4, qPrintable(QString::number(seen.height())));
    QVERIFY(qAbs(seen.width() - seen.height()) <= 2);

    const QRect all(QPoint(0, 0), kCell);
    const QImage full = pictures::compose({element(kCell, all, kRed)}, {},
                                          pictures::framed(all, kCell), kCard);
    const QSize whole = solidSize(full);
    QVERIFY(whole.width() > kCard.width() * 0.85);
    QVERIFY(whole.height() > kCard.height() * 0.85);
}

void TestPictures::aCardStaysInsideTheCanvas()
{
    // What is out there is always empty, and showing it makes everything else smaller.
    const QRect canvas(QPoint(0, 0), kCell);
    QCOMPARE(pictures::framed(canvas, kCell), canvas);
    QCOMPARE(pictures::framed({}, kCell), canvas);
    const QRect alongTheBottom(0, 200, 480, 70);
    QCOMPARE(pictures::framed(alongTheBottom, kCell), canvas);
    const QRect inTheCorner(440, 240, 40, 30);
    const QRect shown = pictures::framed(inTheCorner, kCell);
    QVERIFY(shown.contains(inTheCorner));
    QVERIFY(canvas.contains(shown));
    QVERIFY(shown.width() < 100);
    // A tall one is too narrow for a card, and in the middle of it.
    const QRect tall = pictures::framed(QRect(0, 0, 270, 480), QSize(270, 480));
    QCOMPARE(tall.height(), 480);
    QVERIFY(qAbs(tall.center().x() - 135) <= 1);
}

void TestPictures::aTallPictureIsNotSquashed()
{
    constexpr QSize tall(270, 480);
    const QRect square(60, 200, 120, 120);
    const QImage card = pictures::compose({element(tall, square, kRed)}, {},
                                          pictures::framed(square, tall), kCard);
    const QSize seen = solidSize(card);
    QVERIFY2(qAbs(seen.width() - seen.height()) <= 2,
             qPrintable(QStringLiteral("%1 x %2").arg(seen.width()).arg(seen.height())));

    NodeGraph graph;
    Project project;
    project.setGraph(&graph);
    const ElementPictures pictures(&graph, &project);
    QCOMPARE(pictures.cellSize(1), QSize(480, 270));
    project.setProperty("canvasWidth", 1080);
    project.setProperty("canvasHeight", 1920);
    QCOMPARE(pictures.cellSize(1), QSize(270, 480));
}

void TestPictures::addedLightDoesNotOverflow()
{
    const QRect all(QPoint(0, 0), kCell);
    const QImage light = element(kCell, all, kLight);
    const QRgb twice = pictures::compose({light, light}, {}, all, kCard).pixel(100, 70);
    QCOMPARE(qRed(twice), 255);
    QCOMPARE(qGreen(twice), 0);
    QCOMPARE(qBlue(twice), 0);
    // It has to be seen on a card, where there is nothing under it to make brighter.
    QCOMPARE(qAlpha(twice), 255);

    const QRgb onBlue = pictures::compose({light}, Qt::blue, all, kCard).pixel(100, 70);
    QCOMPARE(onBlue, qRgba(200, 0, 255, 255));
}

void TestPictures::theBoxIsSteadyWhilePlaying()
{
    // The bars go up and down twice a second. Zooming in and out with them would hide just
    // that, and would be hard to look at.
    const QRect loud(0, 100, 400, 170);
    const QRect quieter(0, 170, 400, 100);
    const QRect louder(0, 60, 400, 210);
    const QRect silent(0, 260, 400, 10);
    QCOMPARE(pictures::steadyBox({}, loud), loud);
    QCOMPARE(pictures::steadyBox(loud, quieter), loud);
    QCOMPARE(pictures::steadyBox(loud, louder), louder);
    QCOMPARE(pictures::steadyBox(loud, silent), silent);
    // Something else altogether, not the same thing grown.
    const QRect elsewhere(420, 0, 40, 40);
    QCOMPARE(pictures::steadyBox(QRect(0, 200, 60, 60), elsewhere), elsewhere);
}

void TestPictures::onlyCardsInViewAreCopied()
{
    Fixture f;
    const QSignalSpy wanted(&f.pictures, &ElementPictures::wantedChanged);
    QVERIFY(!f.pictures.isWanted());
    QCOMPARE(f.pictures.cells(), QVariantList());

    f.pictures.want(f.text, true);
    QVERIFY(f.pictures.isWanted());
    QCOMPARE(f.pictures.cells(), (QVariantList{cell(false, 1)}));
    f.pictures.want(f.merge, true);
    QCOMPARE(f.pictures.cells(), (QVariantList{cell(false, 0), cell(false, 1)}));
    QTRY_COMPARE(wanted.count(), 1); // once for all that come into view together

    // A rebuilt card says it is there before the one it replaces says it has gone.
    f.pictures.want(f.text, true);
    f.pictures.want(f.text, false);
    f.pictures.want(f.merge, false);
    QCOMPARE(f.pictures.cells(), (QVariantList{cell(false, 1)}));
    f.pictures.want(f.text, false);
    QVERIFY(!f.pictures.isWanted());
    QCOMPARE(f.pictures.cells(), QVariantList());

    // Drawn from its settings, not from the canvas.
    f.pictures.want(f.audio, true);
    QCOMPARE(f.pictures.cells(), QVariantList());
}

void TestPictures::nobodyIsToldWhileTheGraphIsHalfWay()
{
    // Cards are rebuilt in the middle of a project being replaced, when the old nodes have been
    // deleted and the lists of what is drawn still have them. Whoever hears of a card then and
    // looks at a list reads freed memory. A crash, once: the canvas for loose elements did.
    Fixture f;
    f.graph.unlink(f.merge, QStringLiteral("foreground"));
    bool halfWay = false;
    connect(&f.graph, &NodeGraph::modelAboutToBeReset, &f.graph, [&] { halfWay = true; });
    connect(&f.graph, &NodeGraph::modelReset, &f.graph, [&] {
        f.pictures.want(f.text, false);
        f.pictures.want(f.output, true);
    });
    connect(&f.graph, &NodeGraph::graphChanged, &f.graph, [&] { halfWay = false; });
    f.pictures.want(f.text, true);
    int told = 0;
    int tooEarly = 0;
    connect(&f.pictures, &ElementPictures::wantedChanged, &f.graph, [&] {
        ++told;
        tooEarly += halfWay;
    });
    connect(&f.pictures, &ElementPictures::changed, &f.graph, [&] { tooEarly += halfWay; });

    f.project.newProject();
    QVERIFY(!halfWay);
    QTRY_VERIFY(told > 0);
    QCOMPARE(tooEarly, 0);
}

void TestPictures::aSheetNeverGrowsPastItsLimit()
{
    Fixture f;
    for (int count : {1, 9, 16, 17, 64, RenderList::kMaxDrawCalls}) {
        const QSize sheet = f.pictures.sheetSize(count);
        const int pixels = sheet.width() * sheet.height();
        QVERIFY2(pixels <= 2'800'000, qPrintable(QStringLiteral("%1: %2").arg(count).arg(pixels)));
        QVERIFY(sheet.width() <= 4096 && sheet.height() <= 4096);
    }
}

void TestPictures::eachCardShowsItsOwnElements()
{
    Fixture f;
    const QSignalSpy changed(&f.pictures, &ElementPictures::changed);
    f.pictures.want(f.back, true);
    f.pictures.want(f.merge, true);
    QCOMPARE(f.pictures.sourceOf(f.back), QString());

    // The background red and the text blue.
    const QSize cell = f.pictures.cellSize(2);
    QImage sheet(f.pictures.sheetSize(2), QImage::Format_RGBA8888_Premultiplied);
    sheet.fill(Qt::transparent);
    QPainter painter(&sheet);
    painter.fillRect(QRect(f.pictures.cellPlace(0, 2), cell), Qt::red);
    painter.fillRect(QRect(f.pictures.cellPlace(1, 2)
                               + QPoint(cell.width() / 2 - 20, cell.height() / 2 - 20),
                           QSize(40, 40)),
                     Qt::blue);
    painter.end();
    QVERIFY(f.pictures.store(sheet, f.pictures.cells(), f.pictures.ticket(), false));
    QCOMPARE(changed.count(), 1);
    QCOMPARE(f.pictures.sourceOf(f.text), QString()); // nobody asked

    const QPoint middle(kCard.width() / 2, kCard.height() / 2);
    QCOMPARE(f.card(f.back).pixelColor(middle), QColor(Qt::red));
    QCOMPARE(f.card(f.merge).pixelColor(middle), QColor(Qt::blue));
    QCOMPARE(f.card(f.merge).pixelColor(middle - QPoint(80, 0)), QColor(Qt::red));
    QVERIFY(!f.pictures.isAbsent(f.back));
}

void TestPictures::aSheetIsCutCleanlyOnAnyScreen_data()
{
    QTest::addColumn<qreal>("scale");
    for (const qreal scale : {1.0, 1.1, 1.25, 1.5, 1.75, 2.0})
        QTest::addRow("%d%%", qRound(scale * 100)) << scale;
}

void TestPictures::aSheetIsCutCleanlyOnAnyScreen()
{
    // A copied sheet comes in pixels of the screen, and as a whole number of them. So at 125% a
    // copy can start in the middle of one, and the pixel is half its neighbour's.
    QFETCH(qreal, scale);
    Fixture f;
    // Seven, so that there is one beside, above and below another.
    QList<int> fills{f.back};
    int below = f.merge;
    for (int i = 0; i < 6; ++i) {
        fills.append(f.graph.addNode(QStringLiteral("background"), 0, 0));
        const int merge = f.graph.addNode(QStringLiteral("merge"), 0, 0);
        QVERIFY(f.graph.link(below, merge, QStringLiteral("background")));
        QVERIFY(f.graph.link(fills.last(), merge, QStringLiteral("foreground")));
        below = merge;
    }
    QVERIFY(f.graph.link(below, f.output, QStringLiteral("visual")));
    for (int id : std::as_const(fills))
        f.pictures.want(id, true);
    const int count = int(f.pictures.cells().size());
    QCOMPARE(count, 7);

    // Every other one is full to its edges and the rest are empty.
    const QSize whole = f.pictures.sheetSize(count);
    QImage sheet(qRound(whole.width() * scale), qRound(whole.height() * scale),
                 QImage::Format_ARGB32_Premultiplied);
    sheet.fill(0);
    QPainter painter(&sheet);
    painter.scale(qreal(sheet.width()) / whole.width(), qreal(sheet.height()) / whole.height());
    painter.setRenderHint(QPainter::Antialiasing);
    for (int i = 0; i < count; i += 2)
        painter.fillRect(QRectF(f.pictures.cellPlace(i, count), f.pictures.cellSize(count)),
                         QColor(Qt::red));
    painter.end();
    QVERIFY(f.pictures.store(sheet, f.pictures.cells(), f.pictures.ticket(), false));

    for (int i = 0; i < count; ++i) {
        const QImage card = f.card(fills[i]);
        for (int y = 0; y < card.height(); ++y) {
            for (int x = 0; x < card.width(); ++x) {
                const QColor pixel = card.pixelColor(x, y);
                QVERIFY2(i % 2 ? pixel.alpha() == 0 : pixel.alpha() > 250 && pixel.red() > 250,
                         qPrintable(QStringLiteral("card %1 at %2, %3: %4").arg(i).arg(x).arg(y)
                                        .arg(pixel.name(QColor::HexArgb))));
            }
        }
    }
}

void TestPictures::theOutputShowsTheWholePicture()
{
    Fixture f;
    f.project.setProperty("canvasColor", QColor(Qt::green));
    f.pictures.want(f.output, true);
    QVERIFY(f.take());
    const QImage card = f.card(f.output);
    // The canvas's own colour round the elements, and no zooming in on them.
    QCOMPARE(card.pixelColor(kCard.width() - 4, kCard.height() - 4), QColor(Qt::green));
    QCOMPARE(card.pixelColor(70 * kCard.width() / 480, 70 * kCard.height() / 270),
             QColor(Qt::red));

    const QString before = f.pictures.sourceOf(f.output);
    f.project.setProperty("canvasColor", QColor(Qt::blue));
    QVERIFY(f.take());
    QVERIFY(f.pictures.sourceOf(f.output) != before);
}

void TestPictures::aHiddenNodeIsAbsentAndStillHasAPicture()
{
    Fixture f;
    f.pictures.want(f.text, true);
    f.pictures.want(f.merge, true);
    QVERIFY(f.take());
    QVERIFY(!f.pictures.isAbsent(f.text));

    f.graph.nodeById(f.text)->setProperty("layerVisible", false);
    // Still copied, for its own card, and no longer a part of the Merge's.
    QCOMPARE(f.pictures.cells(), (QVariantList{cell(false, 0), cell(false, 1)}));
    QVERIFY(f.take());
    QVERIFY(f.pictures.isAbsent(f.text));
    QVERIFY(!f.pictures.sourceOf(f.text).isEmpty());
    QVERIFY(!f.pictures.isAbsent(f.merge));

    // Taken out of the picture altogether, which is the other list.
    f.graph.nodeById(f.text)->setProperty("layerVisible", true);
    f.graph.unlink(f.merge, QStringLiteral("foreground"));
    QCOMPARE(f.pictures.cells(), (QVariantList{cell(false, 0), cell(true, 0)}));
    f.take();
    QVERIFY(f.pictures.isAbsent(f.text));
    QVERIFY(!f.pictures.sourceOf(f.text).isEmpty());
}

void TestPictures::whatAMaskCutsWithIsNotAbsent()
{
    // It is not seen in the picture, but pale is for what has no part in it.
    Fixture f;
    const int mask = f.graph.addNode(QStringLiteral("mask"), 0, 0);
    const int shape = f.graph.addNode(QStringLiteral("spectrum"), 0, 0);
    f.graph.link(f.text, mask, QStringLiteral("visual"));
    f.graph.link(mask, f.merge, QStringLiteral("foreground"));
    f.pictures.want(shape, true);
    f.take();
    QVERIFY(f.pictures.isAbsent(shape));

    f.graph.link(shape, mask, QStringLiteral("mask"));
    QCOMPARE(f.pictures.cells(), (QVariantList{cell(true, 0)}));
    QVERIFY(f.take());
    QVERIFY(!f.pictures.isAbsent(shape));
    QVERIFY(!f.pictures.sourceOf(shape).isEmpty());
}

void TestPictures::aNodeThatLostItsInputsLosesItsPicture()
{
    Fixture f;
    f.pictures.want(f.merge, true);
    QVERIFY(f.take());
    const QSignalSpy changed(&f.pictures, &ElementPictures::changed);
    f.graph.unlink(f.merge, QStringLiteral("foreground"));
    f.graph.unlink(f.merge, QStringLiteral("background"));
    // Nothing is left to copy, so nobody is going to bring a sheet.
    QCOMPARE(f.pictures.cells(), QVariantList());
    QTRY_VERIFY(changed.count() > 0);
    QCOMPARE(f.pictures.sourceOf(f.merge), QString());
}

void TestPictures::aSheetFromBeforeARewireIsDropped()
{
    Fixture f;
    f.pictures.want(f.text, true);
    const int before = f.pictures.ticket();
    f.graph.unlink(f.merge, QStringLiteral("background")); // the text is row 0 now
    QVERIFY(f.pictures.ticket() != before);
    QVERIFY(!f.take(kRed, before));
    QCOMPARE(f.pictures.sourceOf(f.text), QString());
    QVERIFY(f.take());
    QVERIFY(!f.pictures.sourceOf(f.text).isEmpty());
}

void TestPictures::theSamePictureIsNotANewOne()
{
    Fixture f;
    f.pictures.want(f.text, true);
    QVERIFY(f.take());
    const QString source = f.pictures.sourceOf(f.text);
    const QSignalSpy changed(&f.pictures, &ElementPictures::changed);
    QVERIFY(!f.take());
    QCOMPARE(f.pictures.sourceOf(f.text), source);
    QCOMPARE(changed.count(), 0);
    QVERIFY(f.take(qRgba(0, 0, 255, 255)));
    QVERIFY(f.pictures.sourceOf(f.text) != source);
    QCOMPARE(changed.count(), 1);
}

void TestPictures::manyCardsOfOneElementAreAsQuickAsOne()
{
    // A sheet arrives on the main thread twice a second while the bars are moving. In a long
    // chain nearly every card shows the same few elements, and looking through all their
    // pixels again for each of the cards once made every sheet a stutter.
    Fixture f;
    QList<int> chain{f.text};
    for (int i = 0; i < 20; ++i) {
        chain.append(f.graph.addNode(QStringLiteral("transform"), 0, 0));
        QVERIFY(f.graph.link(chain[i], chain[i + 1], QStringLiteral("visual")));
    }
    QVERIFY(f.graph.link(chain.last(), f.merge, QStringLiteral("foreground")));
    const auto quickest = [&f] {
        qint64 best = std::numeric_limits<qint64>::max();
        for (int i = 0; i < 8; ++i) {
            QElapsedTimer timer;
            timer.start();
            f.take(qRgba(255, 0, 10 * i, 255));
            best = std::min(best, timer.nsecsElapsed());
        }
        return best;
    };
    f.pictures.want(f.text, true);
    const qint64 one = quickest();
    for (int id : chain.mid(1))
        f.pictures.want(id, true);
    const qint64 all = quickest();
    QVERIFY(!f.pictures.sourceOf(chain.last()).isEmpty());
    QVERIFY2(all < one * 4, qPrintable(QStringLiteral("%1 µs against %2 µs").arg(all / 1000)
                                           .arg(one / 1000)));
}

void TestPictures::whatIsUnderThePointerFrontToBack()
{
    // Back to front: right under the pointer, 4 px off, 6 px off, light alone, nothing.
    QImage strip(9 * 5, 9, QImage::Format_ARGB32_Premultiplied);
    strip.fill(0);
    strip.setPixel(4, 4, kRed);
    strip.setPixel(9 + 8, 4, kRed);
    strip.setPixel(18 + 0, 0, kRed);
    strip.setPixel(27 + 4, 4, kLight);
    QCOMPARE(pictures::hits(strip, 5), (QList<int>{3, 1, 0}));

    // With room between them, at 150%: a line that is one copy's own, and nothing in the next.
    QImage apart(20 * 2, 14, QImage::Format_ARGB32_Premultiplied);
    apart.fill(0);
    for (int y = 0; y < apart.height(); ++y)
        apart.setPixel(16, y, kRed);
    QCOMPARE(pictures::hits(apart, 2), (QList<int>{0}));
    QCOMPARE(pictures::hits({}, 0), QList<int>());
}

QTEST_MAIN(TestPictures)
#include "tst_pictures.moc"
