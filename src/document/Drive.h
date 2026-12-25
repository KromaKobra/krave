#pragma once

#include <QObject>
#include <QString>

namespace mv {

/// One setting following the volume of one audio source. On screen it is a "link"; that
/// name was taken here, where NodeGraph::link() plugs in a wire.
///
/// It holds what the creator chose and nothing that moves: the smoothing belongs to
/// whichever run is playing (DriveRunner), and the moving value to the target's
/// Node::live. So the preview and an export can both follow one Drive without
/// disturbing each other.
///
/// Both ends are explicit. The setting itself is where it rests when the source is
/// quiet, and `loudest` where it goes when it is loud. An "amount times volume" would
/// have needed one number fewer, but music is hardly ever at zero, so the picture would
/// have sat permanently part of the way out.
///
/// NodeGraph makes and removes these, since a drive only makes sense while both of its
/// nodes exist.
class Drive : public QObject
{
    Q_OBJECT

    Q_PROPERTY(int sourceId READ sourceId NOTIFY sourceChanged)
    Q_PROPERTY(int targetId READ targetId CONSTANT)
    /// Which of the target's settings. Not `property`, which would hide
    /// QObject::property().
    Q_PROPERTY(QString setting READ setting CONSTANT)

    /// Where the setting goes when the source is loud. May be the smaller of the two, to
    /// shrink on hits.
    Q_PROPERTY(qreal loudest MEMBER m_loudest NOTIFY changed)
    /// The volumes, 0..1, that count as quiet and as loud.
    Q_PROPERTY(qreal quietAt MEMBER m_quietAt NOTIFY changed)
    Q_PROPERTY(qreal loudAt MEMBER m_loudAt NOTIFY changed)
    /// Smoothing on the way up and on the way down, on top of the source's own. Time
    /// constants, so a link feels the same at every frame rate.
    Q_PROPERTY(qreal riseMs MEMBER m_riseMs NOTIFY changed)
    Q_PROPERTY(qreal fallMs MEMBER m_fallMs NOTIFY changed)

public:
    Drive(int sourceId, int targetId, const QString &setting, qreal loudest,
          QObject *parent = nullptr);

    int sourceId() const { return m_sourceId; }
    int targetId() const { return m_targetId; }
    QString setting() const { return m_setting; }
    qreal loudest() const { return m_loudest; }
    qreal quietAt() const { return m_quietAt; }
    qreal loudAt() const { return m_loudAt; }
    qreal riseMs() const { return m_riseMs; }
    qreal fallMs() const { return m_fallMs; }

    /// How far from quiet to loud `volume` is, 0..1. A range with no width is a switch:
    /// quiet below it, loud from it up. So is one that is back to front, which the
    /// inspector cannot make but a hand-edited file can.
    qreal amountFor(qreal volume) const;

Q_SIGNALS:
    void sourceChanged();
    void changed();

private:
    friend class NodeGraph;
    void setSourceId(int id);

    int m_sourceId = 0;
    int m_targetId = 0;
    QString m_setting;
    qreal m_loudest = 0.0;
    qreal m_quietAt = 0.0;
    qreal m_loudAt = 1.0;
    qreal m_riseMs = 0.0;
    qreal m_fallMs = 0.0;
};

} // namespace mv
