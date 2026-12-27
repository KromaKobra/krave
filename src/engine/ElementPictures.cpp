#include "ElementPictures.h"

#include "NodeGraph.h"
#include "Project.h"
#include "RenderList.h"

#include <QMutex>
#include <QQuickImageProvider>
#include <QSet>

#include <algorithm>
#include <cmath>
#include <utility>

namespace mv {

namespace {

/// Below this, of 255, an element is not there. See pictures::drawnBox.
constexpr int kSeen = 20;

/// Between two copies on a sheet. On a screen at 125% a copy can end in the middle of a pixel,
/// and side by side the next one would have the other half of it.
constexpr int kGap = 2;

int columnsFor(int count)
{
    return std::max(1, int(std::ceil(std::sqrt(count))));
}

/// How much of an element a premultiplied pixel is: its opacity, or its light.
int strength(QRgb pixel)
{
    return std::max({qAlpha(pixel), qRed(pixel), qGreen(pixel), qBlue(pixel)});
}

QImage readable(const QImage &image)
{
    return image.format() == QImage::Format_ARGB32_Premultiplied
        ? image : image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

} // namespace

// ------------------------------------------------------------------- pictures

QRect pictures::drawnBox(const QImage &element)
{
    const QImage image = readable(element);
    const int width = image.width();
    const auto line = [&image](int y) {
        return reinterpret_cast<const QRgb *>(image.constScanLine(y));
    };
    // Most of most elements is nothing at all, and that is seen without taking it apart. Loops
    // and not algorithms with a lambda, because a debug build calls that for every pixel.
    const auto emptyLine = [&](int y) {
        const QRgb *pixels = line(y);
        for (int x = 0; x < width; ++x) {
            if (pixels[x] && strength(pixels[x]) >= kSeen)
                return false;
        }
        return true;
    };

    int top = 0;
    while (top < image.height() && emptyLine(top))
        ++top;
    if (top == image.height())
        return {};
    int bottom = image.height() - 1;
    while (emptyLine(bottom))
        --bottom;

    int left = width;
    int right = -1;
    for (int y = top; y <= bottom; ++y) {
        const QRgb *pixels = line(y);
        for (int x = 0; x < left; ++x) {
            if (pixels[x] && strength(pixels[x]) >= kSeen)
                left = x;
        }
        for (int x = width - 1; x > right; --x) {
            if (pixels[x] && strength(pixels[x]) >= kSeen)
                right = x;
        }
    }
    return {QPoint(left, top), QPoint(right, bottom)};
}

QRect pictures::framed(const QRect &drawn, QSize canvas)
{
    const qreal shape = qreal(ElementPictures::kCardPicture.width())
        / ElementPictures::kCardPicture.height();
    const QRectF box = drawn.isEmpty() ? QRectF(QPointF(0, 0), canvas) : QRectF(drawn);
    constexpr qreal room = 1.12;
    constexpr qreal closest = 1.0 / 8.0;
    // Room up to the edge of the canvas and no further.
    const auto wide = [](qreal drawn, qreal all) {
        return std::min(std::max(drawn * room, all * closest), std::max(drawn, all));
    };
    qreal width = wide(box.width(), canvas.width());
    qreal height = wide(box.height(), canvas.height());
    width = std::max(width, height * shape);
    height = width / shape;
    // A canvas in the shape of a card can be a pixel off it once it is copied. That pixel would
    // be an empty line along an edge.
    const auto fitted = [](qreal length, qreal all) {
        return length > all && length < all + 2 ? all : length;
    };
    width = fitted(width, canvas.width());
    height = fitted(height, canvas.height());
    // In the middle, unless that would show what is past an edge. When it has to be shown,
    // because the canvas is of another shape, as much of it on both sides.
    const auto start = [](qreal middle, qreal length, qreal all) {
        return length >= all ? (all - length) / 2
                             : std::clamp(middle - length / 2, 0.0, all - length);
    };
    return QRectF(start(box.center().x(), width, canvas.width()),
                  start(box.center().y(), height, canvas.height()), width, height)
        .toRect();
}

QRect pictures::steadyBox(const QRect &last, const QRect &now)
{
    if (last.isEmpty() || now.isEmpty())
        return now;
    const QRect both = last | now;
    const auto area = [](const QRect &r) { return qreal(r.width()) * r.height(); };
    return area(now) < area(both) * 0.35 ? now : both;
}

QImage pictures::compose(const QVector<QImage> &layers, const QColor &ground, const QRect &box,
                         QSize size)
{
    QImage out(size, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);

    if (ground.isValid()) {
        // The canvas and not all of the card, which can be of another shape.
        const QSize canvas = layers.isEmpty() ? box.size() : layers.first().size();
        const QRect visible = QRect(QPoint(0, 0), canvas) & box;
        const qreal scale = qreal(size.width()) / box.width();
        const QRect area = QRectF((visible.x() - box.x()) * scale, (visible.y() - box.y()) * scale,
                                  visible.width() * scale, visible.height() * scale)
                               .toRect() & out.rect();
        const QRgb colour = qPremultiply(ground.rgba());
        for (int y = area.top(); y <= area.bottom(); ++y) {
            auto *line = reinterpret_cast<QRgb *>(out.scanLine(y));
            std::fill(line + area.left(), line + area.right() + 1, colour);
        }
    }

    // Not QPainter, which takes for granted that no colour is above its alpha. The light of
    // an `add` element is, and its sum would run over into the next channel.
    for (const QImage &layer : layers) {
        const QImage part = readable(layer.copy(box).scaled(size, Qt::IgnoreAspectRatio,
                                                            Qt::SmoothTransformation));
        for (int y = 0; y < size.height(); ++y) {
            const auto *from = reinterpret_cast<const QRgb *>(part.constScanLine(y));
            auto *to = reinterpret_cast<QRgb *>(out.scanLine(y));
            for (int x = 0; x < size.width(); ++x) {
                const QRgb s = from[x];
                if (!s)
                    continue;
                const QRgb d = to[x];
                const int through = 255 - qAlpha(s);
                const auto over = [through](int above, int below) {
                    return std::min(255, above + (below * through + 127) / 255);
                };
                to[x] = qRgba(over(qRed(s), qRed(d)), over(qGreen(s), qGreen(d)),
                              over(qBlue(s), qBlue(d)), over(qAlpha(s), qAlpha(d)));
            }
        }
    }

    // Light with nothing behind it adds to nothing. On a card it has to be something to see.
    for (int y = 0; y < size.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(out.scanLine(y));
        for (int x = 0; x < size.width(); ++x)
            line[x] = qRgba(qRed(line[x]), qGreen(line[x]), qBlue(line[x]), strength(line[x]));
    }
    return out;
}

QList<int> pictures::hits(const QImage &strip, int count)
{
    QList<int> found;
    if (strip.isNull() || count <= 0)
        return found;
    const QImage image = readable(strip);
    const qreal width = qreal(image.width()) / count;
    // Half a pixel more than four, so that four whole pixels away counts.
    const qreal reach = image.height() * 4.5 / 9;
    for (int square = count - 1; square >= 0; --square) {
        bool hit = false;
        for (int y = 0; y < image.height() && !hit; ++y) {
            const auto *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
            for (int x = int(width * square); x < int(width * (square + 1)) && !hit; ++x) {
                hit = strength(line[x]) >= kSeen
                    && std::hypot(x + 0.5 - width * (square + 0.5), y + 0.5 - image.height() / 2.0)
                        <= reach;
            }
        }
        if (hit)
            found.append(square);
    }
    return found;
}

// -------------------------------------------------------------- the provider

struct ElementPictures::Shelf
{
    QMutex mutex;
    QHash<int, Card> cards;
};

/// "image://elements/<node>/<stamp>". The stamp is only there to make it another address when
/// it is another picture.
class ElementProvider : public QQuickImageProvider
{
public:
    explicit ElementProvider(std::shared_ptr<ElementPictures::Shelf> shelf)
        : QQuickImageProvider(QQuickImageProvider::Image)
        , m_shelf(std::move(shelf))
    {
    }

    QImage requestImage(const QString &id, QSize *size, const QSize &) override
    {
        const QImage image = cardOf(id.section(QLatin1Char('/'), 0, 0).toInt());
        if (size)
            *size = image.size();
        return image;
    }

private:
    QImage cardOf(int nodeId) const
    {
        ElementPictures::Card card;
        {
            const QMutexLocker lock(&m_shelf->mutex);
            card = m_shelf->cards.value(nodeId);
        }
        // Deleted since it was asked for. Empty and not null, which QML would warn about.
        return pictures::compose(card.layers, card.ground, card.box,
                                 ElementPictures::kCardPicture);
    }

    std::shared_ptr<ElementPictures::Shelf> m_shelf;
};

// ----------------------------------------------------------- ElementPictures

ElementPictures::ElementPictures(NodeGraph *graph, Project *project, QObject *parent)
    : QObject(parent)
    , m_graph(graph)
    , m_project(project)
    , m_shelf(std::make_shared<Shelf>())
{
    connect(graph->renderList(), &RenderList::revisionChanged, this, &ElementPictures::rewired);
    connect(graph->looseList(), &RenderList::revisionChanged, this, &ElementPictures::rewired);
}

ElementPictures::~ElementPictures() = default;

QQuickImageProvider *ElementPictures::makeProvider() const
{
    return new ElementProvider(m_shelf);
}

void ElementPictures::want(int nodeId, bool on)
{
    int &cards = m_wanted[nodeId];
    const int before = cards;
    cards = std::max(0, cards + (on ? 1 : -1));
    const int now = cards;
    if (now == 0)
        m_wanted.remove(nodeId);
    if ((before > 0) != (now > 0)) {
        m_wantedChanged = true;
        settleSoon();
    }
}

void ElementPictures::settleSoon()
{
    if (m_settling)
        return;
    m_settling = true;
    QMetaObject::invokeMethod(this, &ElementPictures::settle, Qt::QueuedConnection);
}

void ElementPictures::settle()
{
    m_settling = false;
    {
        const QMutexLocker lock(&m_shelf->mutex);
        for (auto it = m_shelf->cards.begin(); it != m_shelf->cards.end();)
            it = m_graph->nodeById(it.key()) ? std::next(it) : m_shelf->cards.erase(it);
    }
    // For the ones that have nothing to show any more. The rest wait for the next sheet.
    refresh(false);
    if (std::exchange(m_wantedChanged, false))
        Q_EMIT wantedChanged();
}

ElementPictures::Needs ElementPictures::needsOf(const Node *node) const
{
    Needs needs;
    // Audio and separators have a drawing of their own instead.
    if (!node || qobject_cast<const AudioSourceNode *>(node))
        return needs;

    const RenderList *finished = m_graph->renderList();
    const QList<int> rows = finished->rowsOf(node->nodeId());
    for (int row : rows) {
        if (finished->nodeAt(row)->property("layerVisible").toBool())
            needs.cells.append({false, row});
    }
    if (!needs.cells.isEmpty() || qobject_cast<const OutputNode *>(node))
        return needs;

    // Pale, for a card that has no part in the picture. What a mask cuts with has one.
    needs.absent = !finished->cutsWith(node);
    for (int row : rows)
        needs.cells.append({false, row});
    if (needs.cells.isEmpty()) {
        for (int row : m_graph->looseList()->rowsOf(node->nodeId()))
            needs.cells.append({true, row});
    }
    return needs;
}

QVariantList ElementPictures::cells() const
{
    QSet<std::pair<bool, int>> needed;
    for (auto it = m_wanted.cbegin(); it != m_wanted.cend(); ++it) {
        for (const auto &cell : needsOf(m_graph->nodeById(it.key())).cells)
            needed.insert(cell);
    }
    QVector<std::pair<bool, int>> sorted(needed.cbegin(), needed.cend());
    std::sort(sorted.begin(), sorted.end());

    QVariantList result;
    result.reserve(sorted.size());
    for (const auto &cell : std::as_const(sorted))
        result.append(QVariantMap{{QStringLiteral("loose"), cell.first},
                                  {QStringLiteral("row"), cell.second}});
    return result;
}

QSize ElementPictures::cellSize(int count) const
{
    constexpr qreal largest = 480 * 270;
    const qreal area = std::min(largest, largest * 16 / std::max(1, count));
    const qreal shape = qreal(std::max(1, m_project->canvasWidth()))
        / std::max(1, m_project->canvasHeight());
    return QSizeF(std::sqrt(area * shape), std::sqrt(area / shape))
        .toSize().expandedTo(QSize(1, 1));
}

QSize ElementPictures::sheetSize(int count) const
{
    const int across = columnsFor(count);
    const int down = (std::max(1, count) + across - 1) / across;
    const QSize cell = cellSize(count);
    return {across * (cell.width() + kGap), down * (cell.height() + kGap)};
}

QPoint ElementPictures::cellPlace(int index, int count) const
{
    const int across = columnsFor(count);
    const QSize cell = cellSize(count);
    return {index % across * (cell.width() + kGap), index / across * (cell.height() + kGap)};
}

void ElementPictures::rewired()
{
    // One of the two lists is rebuilt and the other may not be yet. Enough to know that no
    // copy is of what it says any more.
    ++m_ticket;
    m_copies.clear();
    settleSoon();
}

bool ElementPictures::store(const QImage &sheet, const QVariantList &cells, int ticket,
                            bool moving)
{
    if (ticket != m_ticket)
        return false;
    if (!sheet.isNull() && !cells.isEmpty()) {
        const QImage image = readable(sheet);
        const int count = int(cells.size());
        // It comes in pixels of the screen. Only those that are a copy's alone are taken, and
        // as many of each copy, wherever on the sheet it is: cards are compared by size.
        const QSize whole = sheetSize(count);
        const auto pixels = [](int length, int of, int in) {
            return std::max(1, length * in / of - (in % of ? 1 : 0));
        };
        const auto firstPixel = [](int place, int of, int in) {
            return (place * in + of - 1) / of;
        };
        const QSize size(pixels(cellSize(count).width(), whole.width(), image.width()),
                         pixels(cellSize(count).height(), whole.height(), image.height()));
        for (int i = 0; i < count; ++i) {
            const QVariantMap cell = cells.at(i).toMap();
            const QPoint place = cellPlace(i, count);
            const QImage element = image.copy(
                QRect(QPoint(firstPixel(place.x(), whole.width(), image.width()),
                             firstPixel(place.y(), whole.height(), image.height())), size));
            Copy &copy = m_copies[{cell.value(QStringLiteral("loose")).toBool(),
                                   cell.value(QStringLiteral("row")).toInt()}];
            // The old one if it is the same, which the cards then see at a glance.
            if (copy.image != element)
                copy = {element, pictures::drawnBox(element)};
        }
    }
    return refresh(moving);
}

bool ElementPictures::refresh(bool moving)
{
    bool any = false;
    QMutexLocker lock(&m_shelf->mutex);
    for (auto it = m_wanted.cbegin(); it != m_wanted.cend(); ++it) {
        const Node *node = m_graph->nodeById(it.key());
        if (!node || qobject_cast<const AudioSourceNode *>(node))
            continue;
        const Needs needs = needsOf(node);
        Card next;
        next.absent = needs.absent;
        for (const auto &cell : needs.cells) {
            const auto copy = m_copies.constFind(cell);
            if (copy != m_copies.cend()) {
                next.layers.append(copy->image);
                next.drawn |= copy->drawn;
            }
        }
        if (next.layers.size() < needs.cells.size())
            continue; // still to be copied; it keeps the picture it has

        const auto known = m_shelf->cards.constFind(it.key());
        const Card last = known == m_shelf->cards.cend() ? Card() : *known;
        const bool whole = qobject_cast<const OutputNode *>(node) != nullptr;
        if (whole)
            next.ground = m_project->canvasColor();
        if (last.stamp != 0 && last.layers == next.layers && last.absent == next.absent
            && last.ground == next.ground)
            continue;

        const QSize canvas = next.layers.isEmpty() ? cellSize(1) : next.layers.first().size();
        if (whole)
            next.drawn = QRect(QPoint(0, 0), canvas);
        if (moving && !last.layers.isEmpty() && last.layers.first().size() == canvas)
            next.drawn = pictures::steadyBox(last.drawn, next.drawn);
        next.box = pictures::framed(next.drawn, canvas);
        next.stamp = ++m_stamps;
        m_shelf->cards.insert(it.key(), next);
        any = true;
    }
    lock.unlock(); // whoever hears of it is going to ask
    if (any) {
        ++m_revision;
        Q_EMIT changed();
    }
    return any;
}

QString ElementPictures::sourceOf(int nodeId) const
{
    const QMutexLocker lock(&m_shelf->mutex);
    const auto card = m_shelf->cards.constFind(nodeId);
    if (card == m_shelf->cards.cend() || (card->layers.isEmpty() && !card->ground.isValid()))
        return {};
    return QStringLiteral("image://elements/%1/%2").arg(nodeId).arg(card->stamp);
}

bool ElementPictures::isAbsent(int nodeId) const
{
    const QMutexLocker lock(&m_shelf->mutex);
    return m_shelf->cards.value(nodeId).absent;
}

QList<int> ElementPictures::hits(const QImage &strip, int count) const
{
    return pictures::hits(strip, count);
}

} // namespace mv
