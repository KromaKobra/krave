#include "Node.h"
#include "RenderList.h"
#include "Wiggle.h"

#include <QMetaProperty>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>

namespace mv {

namespace {

/// Only for its constructor. The map's public one is deprecated from Qt 6.11, and the
/// create() that replaces it is not in 6.8, the oldest Qt Krave builds with.
class LiveValues : public QQmlPropertyMap
{
public:
    explicit LiveValues(QObject *parent)
        : QQmlPropertyMap(this, parent)
    {
    }
};

} // namespace

// ---------------------------------------------------------------------- Node

Node::Node(QObject *parent)
    : QObject(parent)
{
}

const NodeTypeSpec &Node::spec() const
{
    // Every concrete subclass has a table entry, and tst_graph pins that the two
    // lists agree. The fallback exists so a missing entry degrades to a
    // port-less node rather than dereferencing null.
    static const NodeTypeSpec unknown;
    const NodeTypeSpec *found = nodeTypeSpec(typeId());
    return found ? *found : unknown;
}

QVector<Node *> &Node::slots_() const
{
    const int n = spec().inputs.size();
    if (m_inputs.size() != n)
        m_inputs.resize(n);
    return m_inputs;
}

int Node::inputCount() const
{
    return int(slots_().size());
}

Node *Node::input(int port) const
{
    const QVector<Node *> &in = slots_();
    if (port < 0 || port >= in.size())
        return nullptr;
    return in.at(port);
}

int Node::portIndex(const QString &portName) const
{
    const QVector<PortSpec> &ports = spec().inputs;
    for (int i = 0; i < ports.size(); ++i) {
        if (ports.at(i).name == portName)
            return i;
    }
    return -1;
}

Node *Node::input(const QString &portName) const
{
    return input(portIndex(portName));
}

int Node::sourceId(const QString &portName) const
{
    const Node *source = input(portName);
    return source ? source->nodeId() : 0;
}

void Node::setNodeId(int id)
{
    if (m_nodeId == id)
        return;
    m_nodeId = id;
    Q_EMIT nodeIdChanged();
}

void Node::setInput(int port, Node *source)
{
    QVector<Node *> &in = slots_();
    if (port < 0 || port >= in.size())
        return;
    in[port] = source;
}

QStringList Node::drivableSettings() const
{
    QStringList settings;
    if (qobject_cast<const AudioSourceNode *>(this))
        return settings;

    // From past Node's own properties, which leaves out graphX and graphY: where a card
    // sits in the editor is not part of the picture.
    const QMetaObject *meta = metaObject();
    for (int i = Node::staticMetaObject.propertyCount(); i < meta->propertyCount(); ++i) {
        const QMetaProperty property = meta->property(i);
        if (property.isWritable() && property.isStored()
            && property.metaType() == QMetaType::fromType<double>()) {
            const QString name = QString::fromLatin1(property.name());
            if (canBeDriven(name))
                settings.append(name);
        }
    }
    return settings;
}

bool Node::canBeDriven(const QString &) const
{
    return true;
}

QQmlPropertyMap *Node::live()
{
    // Not in the constructor, where metaObject() is still Node's and has no settings.
    if (!m_live) {
        m_live = new LiveValues(this);
        QVariantHash values;
        for (const QString &setting : drivableSettings())
            values.insert(setting, property(setting.toLatin1().constData()));
        m_live->insert(values);
        connect(this, &Node::changed, this, &Node::refreshLive);
    }
    return m_live;
}

void Node::refreshLive()
{
    // All of them, because one `changed` serves every property. The map notifies only for
    // the ones that differ.
    const QStringList settings = m_live->keys();
    for (const QString &setting : settings) {
        if (!isDriven(setting))
            m_live->insert(setting, property(setting.toLatin1().constData()));
    }
}

void Node::setDriven(const QString &setting, qreal loudest)
{
    m_driven.insert(setting, loudest);
    Q_EMIT drivenChanged();
}

void Node::clearDriven(const QString &setting)
{
    if (!m_driven.remove(setting))
        return;
    live()->insert(setting, property(setting.toLatin1().constData()));
    Q_EMIT drivenChanged();
}

qreal Node::loudestOf(const QString &setting) const
{
    const auto driven = m_driven.constFind(setting);
    return driven != m_driven.constEnd() ? *driven
                                         : property(setting.toLatin1().constData()).toReal();
}

void Node::setLive(const QString &setting, qreal value)
{
    if (isDriven(setting))
        live()->insert(setting, value);
}

// ---------------------------------------------------------------- PlacedNode

PlacedNode::PlacedNode(QObject *parent)
    : Node(parent)
{
}

void PlacedNode::wiggleTo(double seconds)
{
    const QVector3D next = wiggleAt(seconds, m_wiggleSpeed, m_wiggleSeed);
    if (m_wiggle == next)
        return;
    m_wiggle = next;
    Q_EMIT wiggled();
}

bool PlacedNode::canBeDriven(const QString &setting) const
{
    return setting != QLatin1String("wiggleSpeed");
}

// ---------------------------------------------------------------- VisualNode

VisualNode::VisualNode(QObject *parent)
    : PlacedNode(parent)
{
}

// ----------------------------------------------------------- AudioSourceNode

AudioSourceNode::AudioSourceNode(QObject *parent)
    : Node(parent)
{
}

void AudioSourceNode::applyFrame(const SpectrumFrame &frame)
{
    m_frame = frame;

    const int n = frame.bands.size();
    if (m_bands.size() != n)
        m_bands.resize(n);
    for (int i = 0; i < n; ++i)
        m_bands[i] = qreal(frame.bands[i]);

    Q_EMIT bandsChanged();
}

qreal AudioSourceNode::level() const
{
    qreal sum = 0.0;
    int counted = 0;
    for (int i = std::max(0, m_frame.activeFrom); i < m_bands.size(); ++i) {
        sum += m_bands.at(i);
        ++counted;
    }
    return counted ? sum / counted : 0.0;
}

const Node *AudioSourceNode::audioRoot() const
{
    // The chain cannot be cyclic if it was built through NodeGraph::link, but a
    // hand-edited file bypasses that entirely -- and an unguarded walk over
    // A->B->A never returns.
    QSet<const Node *> seen;
    const Node *n = this;
    while (n) {
        if (seen.contains(n)) {
            qWarning("mv: cycle in the audio chain at node %d", n->nodeId());
            return nullptr;
        }
        seen.insert(n);

        const Node *next = n->input(QStringLiteral("audio"));
        if (!next)
            break;
        n = next;
    }

    // Only an AudioNode actually holds PCM. A separator whose chain ends at
    // another separator with nothing plugged in has no samples to analyse.
    return qobject_cast<const AudioNode *>(n) ? n : nullptr;
}

// ----------------------------------------------------------------- AudioNode

AudioNode::AudioNode(QObject *parent)
    : AudioSourceNode(parent)
{
    m_name = tr("Audio");
    m_bands.assign(1, 0.0);
}

SpectrumParams AudioNode::analysisParams() const
{
    // One band over everything audible: this node is the track's overall level,
    // and anything wanting a real band layout wires a separator in after it.
    SpectrumParams p;
    p.bandCount = 1;
    p.minHz = 20.0;
    p.maxHz = 20000.0;
    p.amplitude = AmplitudeMode::Decibel;
    p.attackTau = 0.01;
    p.decayTau = 0.15;
    p.bandNormalization = 0.0;
    return p;
}

RemixSettings AudioNode::remix() const
{
    RemixSettings s;
    s.speed = m_speed;
    s.keepPitch = m_keepPitch;
    s.pitch = m_pitch;
    s.gains = {m_eqBass, m_eqLowMids, m_eqMids, m_eqHighMids, m_eqTreble};
    return s.limited();
}

// ------------------------------------------------------------- SeparatorNode

SeparatorNode::SeparatorNode(QObject *parent)
    : AudioSourceNode(parent)
{
    m_name = tr("Separator");
    m_bands.assign(m_bandCount, 0.0);
}

SpectrumParams SeparatorNode::analysisParams() const
{
    SpectrumParams p;
    // Window length is authored in milliseconds because that is what sets
    // frequency resolution, and it is not rounded to a power of two -- the
    // analyzer zero-pads instead. 48 kHz is assumed here only to convert the
    // duration; the band layout uses the real rate.
    p.windowSamples = int(std::lround(m_windowMs * 0.001 * 48000.0));
    p.bandCount = std::max(1, m_bandCount);
    p.minHz = m_minHz;
    p.maxHz = m_maxHz;
    p.hzLinearFactor = m_hzLinearFactor;
    p.averageCount = m_averageCount;
    p.measure = (m_bandMeasure == QLatin1String("peak")) ? BandMeasure::Peak
                                                         : BandMeasure::Rms;
    p.amplitude = (m_amplitudeMode == QLatin1String("linear")) ? AmplitudeMode::Linear
                                                               : AmplitudeMode::Decibel;
    p.linearGain = m_linearGain;
    p.linearFloor = m_linearFloor;
    p.lowFreqMagnitude = m_lowFreqMagnitude;
    if (m_smoothingMode == QLatin1String("symmetric"))
        p.smoothing = SmoothingMode::Symmetric;
    else if (m_smoothingMode == QLatin1String("weighted"))
        p.smoothing = SmoothingMode::Weighted;
    else
        p.smoothing = SmoothingMode::AttackDecay;
    p.smoothTau = std::max(0.0, m_smoothMs) / 1000.0;
    p.tiltDbPerOctave = m_tiltDbPerOctave;
    p.bandNormalization = m_bandNormalization;
    p.normalizationTau = m_normalizationTau;
    p.floorDb = m_floorDb;
    p.ceilingDb = m_ceilingDb;
    p.gateDb = m_gateDb;

    if (m_scalingCurve == QLatin1String("log"))
        p.curve = ScalingCurve::Logarithmic;
    else if (m_scalingCurve == QLatin1String("linear"))
        p.curve = ScalingCurve::Linear;
    else
        p.curve = ScalingCurve::Power;

    p.gamma = m_gamma;
    p.attackTau = std::max(0.0, m_attackMs) / 1000.0;
    p.decayTau = std::max(0.0, m_decayMs) / 1000.0;
    p.spatialSmoothing = m_spatialSmoothing;
    p.peakFocus = m_peakFocus;
    p.floorLevel = m_floorLevel;
    p.standIn = m_standInHeight;
    p.standInMinHz = m_standInMinHz;
    p.standInMaxHz = m_standInMaxHz;
    p.standInWidth = m_standInWidth;
    p.shapePillars = m_shapePillars;
    p.pillarWidth = m_pillarWidth;
    return p;
}

void SeparatorNode::applyFrame(const SpectrumFrame &frame)
{
    AudioSourceNode::applyFrame(frame);
    m_bass = qreal(frame.bass);
    m_mid = qreal(frame.mid);
    m_treble = qreal(frame.treble);
}

// -------------------------------------------------------------- SpectrumNode

SpectrumNode::SpectrumNode(QObject *parent)
    : VisualNode(parent)
{
    m_name = tr("Spectrum");
    m_sizeH = 0.5;
    m_posY = 0.75;
}

void SpectrumNode::takeFrame(const SpectrumFrame &frame)
{
    const int n = frame.bands.size();
    m_inactiveEdgeBars = frame.activeFrom;

    if (m_mirrorSpectrum) {
        // The band order is repeated back on itself, exactly symmetric.
        //
        // Default: lowest band at both outer edges, highest meeting in the
        // centre. With `bassInner` the order flips -- the lowest band lands in
        // the centre and the highest sits at the edges.
        //
        // `last` is the bar that mirrors bar 0. With a single centre bar the halves share
        // the one in the middle, so it comes one sooner. On a ring they share bar 0 as well:
        // `last` is then once round, bar 0 again, and not a bar of its own.
        // `barActive` in BarLayerView.qml finds a bar's band the same way.
        const bool single = m_singleCentreBar && n > 0;
        const int last = 2 * n - (single ? 2 : 1);
        const int total = single && m_orientation == QLatin1String("radial")
            ? std::max(1, last) : last + 1;
        if (m_bands.size() != total)
            m_bands.resize(total);
        for (int i = 0; i < total; ++i) {
            const int fromEdge = std::min(i, last - i);
            m_bands[i] = qreal(frame.bands[m_bassInner ? n - 1 - fromEdge : fromEdge]);
        }
    } else {
        if (m_bands.size() != n)
            m_bands.resize(n);
        for (int i = 0; i < n; ++i)
            m_bands[i] = qreal(frame.bands[i]);
    }

    m_bass = qreal(frame.bass);
    m_mid = qreal(frame.mid);
    m_treble = qreal(frame.treble);

    Q_EMIT bandsChanged();
}

void SpectrumNode::clearFrame()
{
    if (m_bands.isEmpty() && m_inactiveEdgeBars == 0 && m_bass == 0.0 && m_mid == 0.0
        && m_treble == 0.0) {
        return;
    }

    m_bands.clear();
    m_inactiveEdgeBars = 0;
    m_bass = 0.0;
    m_mid = 0.0;
    m_treble = 0.0;
    Q_EMIT bandsChanged();
}

// ------------------------------------------------------------ BackgroundNode

BackgroundNode::BackgroundNode(QObject *parent)
    : VisualNode(parent)
{
    m_name = tr("Background");
}

// ------------------------------------------------------------------ TextNode

TextNode::TextNode(QObject *parent)
    : VisualNode(parent)
{
    m_name = tr("Text");
    m_posY = 0.25;
}

void TextNode::setBold(bool bold)
{
    m_fontWeight = bold ? 700 : 400;
    Q_EMIT changed();
}

void TextNode::effectsTo(double seconds)
{
    if (!m_glitchEnabled && !m_sweepEnabled)
        return;
    Tear tear = tearAt(seconds);
    const double streak = sweepAt(seconds, m_sweepEvery, m_sweepTakes);
    if (tear.chance == m_tear.chance && tear.slices == m_tear.slices && streak == m_streak)
        return;
    m_tear = std::move(tear);
    m_streak = streak;
    Q_EMIT effectsMoved();
}

bool TextNode::canBeDriven(const QString &setting) const
{
    return setting != QLatin1String("sweepEvery") && setting != QLatin1String("sweepTakes")
        && VisualNode::canBeDriven(setting);
}

// ---------------------------------------------------------------- LyricsNode

namespace {

// A word that is none of these is one a later version knows. The first of each is what a new
// node has.

LyricUnit unitOf(const QString &name)
{
    return name == QLatin1String("words")     ? LyricUnit::Words
         : name == QLatin1String("letters") ? LyricUnit::Letters
                                              : LyricUnit::Line;
}

LyricOrder orderOf(const QString &name)
{
    return name == QLatin1String("backward") ? LyricOrder::Backward
         : name == QLatin1String("middle")   ? LyricOrder::Middle
         : name == QLatin1String("random")   ? LyricOrder::Random
                                             : LyricOrder::Forward;
}

LyricMovement movementOf(const QString &name)
{
    return name == QLatin1String("soft")        ? LyricMovement::Soft
         : name == QLatin1String("overshoot") ? LyricMovement::Overshoot
                                                : LyricMovement::Even;
}

} // namespace

LyricsNode::LyricsNode(QObject *parent)
    : VisualNode(parent)
{
    m_name = tr("Lyrics");
    // A strip along the top, where nightcore videos have them.
    m_posY = 0.043;
    m_sizeW = 0.9;
    m_sizeH = 0.087;
}

QString LyricsNode::readFile(const QUrl &file)
{
    const LyricsFile read = loadLyricsFile(file.toLocalFile());
    if (read.error.isEmpty()) {
        m_lyrics = read.text;
        Q_EMIT changed();
    }
    return read.error;
}

const Lyrics &LyricsNode::read() const
{
    if (m_readFrom != m_lyrics) {
        m_read = readLyrics(m_lyrics);
        m_readFrom = m_lyrics;
    }
    return m_read;
}

qreal LyricsNode::firstTime() const
{
    const Lyrics &words = read();
    return words.lines.isEmpty() ? 0.0 : words.lines.first().start;
}

qreal LyricsNode::lastTime() const
{
    const Lyrics &words = read();
    return words.lines.isEmpty() ? 0.0 : std::max(words.lines.last().start, words.lines.last().end);
}

void LyricsNode::showAt(double seconds, double speed)
{
    const QVector<LyricLine> &lines = read().lines;
    // When a moment of the song is heard.
    const auto heardAt = [this, speed](double song) { return (song + m_delay) / speed; };

    // The last line to have started, if it is not over.
    const auto next = std::upper_bound(lines.cbegin(), lines.cend(), seconds,
                                       [&](double now, const LyricLine &line) {
                                           return now < heardAt(line.start);
                                       });
    QString line;
    quint32 which = 0;
    bool leaving = false;
    double gone = 1.0; // of the time it takes to come on, or to go off
    if (next != lines.cbegin()) {
        const LyricLine &last = *std::prev(next);
        const double start = heardAt(last.start);
        double end = heardAt(last.end >= 0.0 ? last.end : last.start + m_longestLine);
        if (next != lines.cend())
            end = std::min(end, heardAt(next->start) - m_lineGap);

        if (seconds < end) {
            line = last.text;
            which = quint32(std::prev(next) - lines.cbegin());
            double in = std::max(0.0, m_inTime);
            double out = std::max(0.0, m_outTime);
            if (in + out > end - start) {
                const double share = (end - start) / (in + out);
                in *= share;
                out *= share;
            }
            leaving = seconds > end - out;
            if (leaving)
                gone = 1.0 - (end - seconds) / out;
            else if (seconds - start < in)
                gone = (seconds - start) / in;
        }
    }

    if (m_capitals == QLatin1String("upper"))
        line = line.toUpper();
    else if (m_capitals == QLatin1String("lower"))
        line = line.toLower();

    const LyricUnit unit = unitOf(leaving ? m_outPieces : m_inPieces);
    const bool other = m_line != line || m_unit != unit;
    if (other) {
        m_line = line;
        m_unit = unit;
        m_pieces.clear();
        const QVector<LyricPiece> pieces = line.isEmpty() ? QVector<LyricPiece>()
                                                          : splitLine(line, unit);
        for (const LyricPiece &piece : pieces) {
            m_pieces << QVariantMap{{QStringLiteral("text"), piece.text},
                                    {QStringLiteral("at"), piece.at}};
        }
    }

    // Everybody takes `each` of the time, and starts when the one before is far enough on.
    const QVector<int> order = pieceOrder(int(m_pieces.size()),
                                          orderOf(leaving ? m_outOrder : m_inOrder), which);
    const LyricMovement movement = movementOf(leaving ? m_outMovement : m_inMovement);
    const double apart = 1.0 - std::clamp(leaving ? m_outOverlap : m_inOverlap, 0.0, 1.0);
    const int places = order.isEmpty() ? 0 : 1 + *std::max_element(order.cbegin(), order.cend());
    const double each = 1.0 / (1.0 + std::max(0, places - 1) * apart);
    QList<qreal> amounts;
    amounts.reserve(order.size());
    for (const int place : order) {
        // The last one ends when the time does, and not a rounding error later.
        const double own = gone >= 1.0
            ? 1.0 : std::clamp((gone - place * each * apart) / each, 0.0, 1.0);
        // Going off is coming on backwards: slow to leave what it was slow to reach.
        amounts << settle(leaving ? 1.0 - own : own, movement);
    }

    // The line first, so that nobody is ever told of amounts for pieces there are none of.
    if (other)
        Q_EMIT lineChanged();
    if (m_leaving != leaving || m_amounts != amounts) {
        m_leaving = leaving;
        m_amounts = amounts;
        Q_EMIT moved();
    }
}

bool LyricsNode::canBeDriven(const QString &setting) const
{
    static const QRegularExpression ofTime(
        QStringLiteral("^(delay|longestLine|lineGap|(in|out)[A-Z].*)$"));
    return !ofTime.match(setting).hasMatch() && VisualNode::canBeDriven(setting);
}

// ------------------------------------------------------------- ParticlesNode

ParticlesNode::ParticlesNode(QObject *parent)
    : VisualNode(parent)
{
    m_name = tr("Particles");
    // They are lights, more often than not.
    m_blendMode = QStringLiteral("add");
}

void ParticlesNode::driftTo(double seconds)
{
    const qreal travel = seconds * m_speed;
    const qreal swayTurns = seconds * m_swaySpeed;
    const qreal twinkleTurns = seconds * m_twinkleSpeed;
    if (m_travel == travel && m_swayTurns == swayTurns && m_twinkleTurns == twinkleTurns)
        return;
    m_travel = travel;
    m_swayTurns = swayTurns;
    m_twinkleTurns = twinkleTurns;
    Q_EMIT drifted();
}

bool ParticlesNode::canBeDriven(const QString &setting) const
{
    static const QSet<QString> ofTime{
        QStringLiteral("speed"),     QStringLiteral("direction"),    QStringLiteral("spread"),
        QStringLiteral("swaySpeed"), QStringLiteral("twinkleSpeed"), QStringLiteral("depth")};
    return !ofTime.contains(setting) && VisualNode::canBeDriven(setting);
}

// ----------------------------------------------------------------- ImageNode

ImageNode::ImageNode(QObject *parent)
    : VisualNode(parent)
{
    m_name = tr("Image");
    connect(this, &Node::changed, this, &ImageNode::decodeChanged);
    connect(this, &Node::drivenChanged, this, &ImageNode::decodeChanged);
}

qreal ImageNode::decodeSize(const char *size, const char *crop) const
{
    const qreal largest = std::max(property(size).toReal(),
                                   loudestOf(QString::fromLatin1(size)));
    const qreal tightest = std::min(property(crop).toReal(),
                                    loudestOf(QString::fromLatin1(crop)));
    // The same floor ImageLayerView puts under the crop it draws.
    return largest / std::max(tightest, 0.01);
}

// ----------------------------------------------------------------- MergeNode

MergeNode::MergeNode(QObject *parent)
    : Node(parent)
{
    m_name = tr("Merge");
}

// ------------------------------------------------------------- TransformNode

TransformNode::TransformNode(QObject *parent)
    : PlacedNode(parent)
{
    m_name = tr("Transform");
}

// ------------------------------------------------------------------ BlurNode

BlurNode::BlurNode(QObject *parent)
    : Node(parent)
{
    m_name = tr("Blur");
}

// ------------------------------------------------------------------ MaskNode

MaskNode::MaskNode(QObject *parent)
    : Node(parent)
    , m_matte(new RenderList(this))
{
    m_name = tr("Mask");
}

// ---------------------------------------------------------------- OutputNode

OutputNode::OutputNode(QObject *parent)
    : Node(parent)
{
    m_name = tr("Output");
}

} // namespace mv
