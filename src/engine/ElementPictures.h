#pragma once

#include <QColor>
#include <QHash>
#include <QImage>
#include <QObject>
#include <QRect>
#include <QSize>
#include <QVariantList>
#include <QVector>

#include <memory>

class QQuickImageProvider;

namespace mv {

class Node;
class NodeGraph;
class Project;
class RenderList;

/// The pictures on the cards of the graph: each node's part of the finished picture, alone.
///
/// Nothing here draws an element. The preview has drawn each of them already, with every
/// blur, transform and blend it has, so the editor copies them from there, small, all in one
/// sheet (gui/stage/PictureTaker.qml) and hands the sheet to store(). What a card shows is
/// put together from those copies, and QML shows it with
///
///     Image { source: elementPictures.sourceOf(node.nodeId) }
///
/// Copies in ordinary memory and not textures, because the graph can be in another window
/// than the canvas, and one window cannot use another's textures.
///
/// The putting together happens when an Image asks, on the thread it loads on. A project of
/// thirty nodes is a few million pixels twice a second, and the main thread has the bars to
/// move.
class ElementPictures : public QObject
{
    Q_OBJECT

    /// Up by one whenever some card has another picture, for QML to depend on.
    Q_PROPERTY(int revision READ revision NOTIFY changed)
    /// Is there any card in view that shows a picture? If not, nothing need be copied.
    Q_PROPERTY(bool wanted READ isWanted NOTIFY wantedChanged)

public:
    ElementPictures(NodeGraph *graph, Project *project, QObject *parent = nullptr);
    ~ElementPictures() override;

    int revision() const { return m_revision; }
    bool isWanted() const { return !m_wanted.isEmpty(); }

    /// The card of this node came into view, or went out of it. Counted: when cards are
    /// rebuilt, the new one is there before the old one has gone.
    Q_INVOKABLE void want(int nodeId, bool on);

    /// The elements to copy for the cards in view, as [{ loose, row }]: a row of the graph's
    /// renderList, or with `loose` of its looseList.
    Q_INVOKABLE QVariantList cells() const;
    /// How large to copy each, when there are `count`. As large as a card can use, until the
    /// sheet would be more than about two million pixels.
    Q_INVOKABLE QSize cellSize(int count) const;
    /// How large the sheet is then, and where on it copy `index` has its corner.
    Q_INVOKABLE QSize sheetSize(int count) const;
    Q_INVOKABLE QPoint cellPlace(int index, int count) const;
    /// What a row means changes when the graph is rewired, and a sheet arrives a frame or two
    /// after it was asked for. store() takes only one that was asked for under this number.
    Q_INVOKABLE int ticket() const { return m_ticket; }
    /// Take in the copies of `cells`, in that order. `moving` while a track is playing, when
    /// the cards should not zoom in and out along with the music. True if any card looks
    /// different now.
    Q_INVOKABLE bool store(const QImage &sheet, const QVariantList &cells, int ticket,
                           bool moving);

    /// What an Image shows this node's picture with, or "" while there is none.
    Q_INVOKABLE QString sourceOf(int nodeId) const;
    /// Is this node nowhere in the finished picture, being hidden or not connected?
    Q_INVOKABLE bool isAbsent(int nodeId) const;

    /// Which squares of a strip of `count` have something in them within reach of the middle,
    /// the last one first. See pictures::hits().
    Q_INVOKABLE QList<int> hits(const QImage &strip, int count) const;

    /// What serves "image://elements/...". Belongs to the engine it is added to, and outlives
    /// this without harm.
    QQuickImageProvider *makeProvider() const;

    /// The size every card's picture has. Twice what the largest card shows at 100% zoom.
    static constexpr QSize kCardPicture{256, 144};

Q_SIGNALS:
    void changed();
    /// Cards came into view or went out of it. Never from inside want(): cards come and go
    /// while the graph is between two states, with lists of what is drawn that still have
    /// nodes in them that were deleted, and whoever hears this is going to read those.
    void wantedChanged();

private:
    friend class ElementProvider;

    /// What one card shows.
    struct Card
    {
        QVector<QImage> layers; // back to front
        QRect drawn;            // where there is something in them
        QRect box;              // the part of them that is shown
        QColor ground;          // under them; not valid for none
        bool absent = false;
        int stamp = 0;          // another one whenever it looks different
    };
    /// Every card, as the provider sees them: read on another thread, so behind a lock.
    struct Shelf;

    /// One element, off the last sheet that had it.
    struct Copy
    {
        QImage image;
        /// pictures::drawnBox() of it. Kept, because in a long chain nearly every card shows
        /// the same few elements, and to go through all their pixels for each of the cards
        /// took longer than four frames.
        QRect drawn;
    };
    /// The copies one card is put together from.
    struct Needs
    {
        QVector<std::pair<bool, int>> cells;
        bool absent = false;
    };
    Needs needsOf(const Node *node) const;

    void rewired();
    /// Once the graph is whole again: tell of what has changed since.
    void settleSoon();
    void settle();
    /// Bring every card in view up to date with the copies there are.
    bool refresh(bool moving);

    NodeGraph *m_graph;
    Project *m_project;
    QHash<int, int> m_wanted;
    QHash<std::pair<bool, int>, Copy> m_copies;
    std::shared_ptr<Shelf> m_shelf;
    bool m_settling = false;
    bool m_wantedChanged = false;
    int m_ticket = 0;
    int m_revision = 0;
    int m_stamps = 0;
};

namespace pictures {

/// The box around what can be seen in a copy of an element, or a null one.
///
/// Seen means 8% opaque, or 8% bright: an element with the `add` or `screen` blend is light
/// without any opacity.
QRect drawnBox(const QImage &element);

/// What a card shows of a canvas of this size, to have `drawn` in the middle with a little
/// room around it. In the shape of a card, and never so close that a small thing looks large.
QRect framed(const QRect &drawn, QSize canvas);

/// The box to go on with while a track is playing: out at once, back in only when most of it
/// has become empty.
QRect steadyBox(const QRect &last, const QRect &now);

/// `box` of these elements on top of each other, the first one lowest, in `size`.
QImage compose(const QVector<QImage> &layers, const QColor &ground, const QRect &box,
               QSize size);

/// Which of `count` parts of a strip, side by side and equally wide, have something drawn
/// within 4 px of their middle (when the strip is 9 px high), from the last to the first:
/// front to back.
QList<int> hits(const QImage &strip, int count);

} // namespace pictures

} // namespace mv
