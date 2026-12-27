#pragma once

#include "NodePorts.h"

#include <RemixSettings.h>
#include <SpectrumAnalyzer.h>

#include <QColor>
#include <QHash>
#include <QList>
#include <QObject>
#include <QQmlEngine>
#include <QQmlPropertyMap>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QVector3D>

namespace mv {

class NodeGraph;

/// Base class for everything in the node graph.
///
/// Properties are declared with Q_PROPERTY(... MEMBER ...) on purpose: it gives
/// QML two-way bindings and lets Snapshot.cpp serialize by walking the meta-object,
/// so adding a property here costs no serialization code and no panel plumbing.
///
/// They all share one `changed` NOTIFY signal. QML re-evaluates the affected
/// bindings on it, and the slight over-invalidation is far cheaper than
/// hand-writing a signal per property.
///
/// ------------------------------------------------------------------------
/// An AUDIO EDGE SELECTS A SOURCE. IT DOES NOT CARRY NUMBERS.
/// ------------------------------------------------------------------------
///
/// This is the one thing about the graph that is not guessable from its shape. A
/// SeparatorNode physically needs PCM to run an FFT over, not its input's band
/// values -- so its audio input names WHICH audio to analyse, and
/// AudioSourceNode::audioRoot() walks that chain back to the AudioNode holding
/// the samples. A separator never reads its immediate input's bands.
///
/// Two corollaries:
///
///   - Chained separators do NOT cascade. Two in series produce two independent
///     analyses of the same PCM, each with its own band count and smoothing.
///     That is allowed -- forbidding it would be a special case in an otherwise
///     uniform type system -- but it is not a two-stage filter, and nobody
///     should expect the second to refine the first.
///
///   - The AudioNode is itself just an analyzer, with bandCount 1 over the full
///     range. "One bar = overall volume" therefore falls out of the type system
///     rather than needing a node of its own.
///
/// ------------------------------------------------------------------------
/// A SETTING AND ITS LIVE VALUE ARE TWO THINGS.
/// ------------------------------------------------------------------------
///
/// The property is what the creator set. `live` is what to draw this frame, and the
/// two differ while a Drive moves the setting with the music. The canvas reads
/// `node.live.scale`; the inspector and the save file use `node.scale`.
///
/// Writing the moving value into the property would have been less code, and wrong
/// three ways: it would mark the project modified sixty times a second, save
/// whatever the beat happened to be at, and fight the slider under the creator's
/// hand.
class Node : public QObject
{
    Q_OBJECT

    Q_PROPERTY(QString typeId READ typeId CONSTANT)
    Q_PROPERTY(int nodeId READ nodeId NOTIFY nodeIdChanged)

    Q_PROPERTY(QString name MEMBER m_name NOTIFY changed)

    /// Position in graph space. MEMBER so the drag handler writes it directly and
    /// Snapshot.cpp's meta-walk persists it with no extra code -- the same bargain
    /// the rest of the property set already makes.
    Q_PROPERTY(qreal graphX MEMBER m_graphX NOTIFY changed)
    Q_PROPERTY(qreal graphY MEMBER m_graphY NOTIFY changed)

    /// What to draw this frame, one key per drivable setting. Read-only to QML by
    /// convention and never saved. See the header comment.
    Q_PROPERTY(QQmlPropertyMap *live READ live CONSTANT STORED false)

public:
    explicit Node(QObject *parent = nullptr);

    virtual QString typeId() const = 0;

    /// This type's port table entry. Never null: a type with no spec cannot be
    /// constructed, and tst_graph pins that the two lists agree.
    const NodeTypeSpec &spec() const;

    int nodeId() const { return m_nodeId; }

    QString name() const { return m_name; }
    void setName(const QString &n) { m_name = n; Q_EMIT changed(); }

    /// True when this node has a delegate in VisualizerCanvas. Derived from the
    /// port table rather than overridden per class -- the table is the one place
    /// that decides, because the flatten and the editor read it too.
    bool isVisual() const { return spec().visual; }

    int inputCount() const;
    Node *input(int port) const;
    Node *input(const QString &portName) const;
    /// Index of `portName` among this type's inputs, or -1.
    int portIndex(const QString &portName) const;

    /// nodeId of whatever feeds `portName`, or 0 if nothing does.
    Q_INVOKABLE int sourceId(const QString &portName) const;

    /// Made on first use, holding every drivable setting at its current value. After
    /// that an undriven key follows its setting, so the canvas can read `live`
    /// without asking whether anything is driving it.
    QQmlPropertyMap *live();

    /// The settings a Drive may move: every decimal one this type adds to Node. Worked
    /// out from the property's type, so a setting added later is on the list without
    /// anyone remembering to put it there.
    ///
    /// Empty for an audio source, whose decimals are all about the analysis. A
    /// separator driven by itself would be a loop, and changing its window every
    /// frame would keep clearing its smoothing. With sources never being targets,
    /// drives cannot form a loop at all.
    ///
    /// And without `wiggleSpeed`. How far a wiggle has got is its speed times the time, so
    /// two minutes in, a small change of speed is a jump to somewhere else altogether.
    /// Adding it up frame by frame would not jump, but then a moment's picture would depend
    /// on how the playhead got there.
    QStringList drivableSettings() const;

    // The graph calls these for its drives; nothing else should.
    bool isDriven(const QString &setting) const { return m_driven.contains(setting); }
    /// Hands `setting`'s live value over to setLive(). Called again when `loudest` is
    /// edited, for whoever needs to know how far the setting can go.
    void setDriven(const QString &setting, qreal loudest);
    void clearDriven(const QString &setting);
    /// The far end of a driven setting's travel, or the setting itself if undriven.
    qreal loudestOf(const QString &setting) const;
    /// Ignored unless `setting` is driven. Emits no `changed`: this is not an edit.
    void setLive(const QString &setting, qreal value);

Q_SIGNALS:
    void changed();
    void nodeIdChanged();
    /// A setting was handed to a drive or taken back, or its loudest value moved. Apart
    /// from `changed` because the graph passes that one on as an edit.
    void drivenChanged();

protected:
    QString m_name;
    qreal m_graphX = 0.0;
    qreal m_graphY = 0.0;

private:
    // Only the graph may rewire. In memory an input is a SLOT, so "one input, one
    // source" is structurally impossible to violate -- there is nowhere to put a
    // second source, the deletion cascade is one pass nulling matching pointers,
    // and the flatten is a pointer walk with no lookups. QML and the inspector
    // cannot reach these at all, so they cannot construct an illegal state.
    //
    // On disk it is a flat edge list keyed by port NAME instead, which is
    // readable, diffable, and survives the port table being reordered.
    friend class NodeGraph;
    void setNodeId(int id);
    void setInput(int port, Node *source);

    /// Sized from spec().inputs, lazily: spec() is virtual and so cannot be read
    /// from this constructor.
    QVector<Node *> &slots_() const;

    /// Copies every undriven setting to `live`.
    void refreshLive();

    mutable QVector<Node *> m_inputs;
    int m_nodeId = 0;

    QQmlPropertyMap *m_live = nullptr;
    QHash<QString, qreal> m_driven; ///< setting -> its loudest value
};

/// A node with a place on the canvas, which can therefore wander about it: anything drawn,
/// and a Transform, whose place is that of everything upstream.
///
/// The three amounts are ordinary settings, so each can be linked to the music and grow on a
/// hit. `wiggle` is the motion itself, the same whatever the amounts are, and the canvas
/// multiplies the two. It depends on the time in the track and nothing else; Wiggle.h has why.
class PlacedNode : public Node
{
    Q_OBJECT

    /// The furthest it goes from where it was put, as a fraction of canvas width / height.
    Q_PROPERTY(qreal wiggleX MEMBER m_wiggleX NOTIFY changed)
    Q_PROPERTY(qreal wiggleY MEMBER m_wiggleY NOTIFY changed)
    /// The furthest it turns, in degrees.
    Q_PROPERTY(qreal wiggleRotation MEMBER m_wiggleRotation NOTIFY changed)
    /// New directions a second. The one decimal setting of the picture that cannot be linked
    /// to the music: see drivableSettings().
    Q_PROPERTY(qreal wiggleSpeed MEMBER m_wiggleSpeed NOTIFY changed)
    /// Which random motion. Layers with the same one, at the same speed, move together.
    Q_PROPERTY(int wiggleSeed MEMBER m_wiggleSeed NOTIFY changed)

    /// Where the motion is this frame, each part within -1..1: across, down, round.
    Q_PROPERTY(QVector3D wiggle READ wiggle NOTIFY wiggled STORED false)

public:
    explicit PlacedNode(QObject *parent = nullptr);

    QVector3D wiggle() const { return m_wiggle; }
    /// Moves on to `seconds` into the track. Once a frame, after the drives.
    void wiggleTo(double seconds);

Q_SIGNALS:
    /// Apart from `changed`, because this is not an edit.
    void wiggled();

private:
    qreal m_wiggleX = 0.0;
    qreal m_wiggleY = 0.0;
    qreal m_wiggleRotation = 0.0;
    qreal m_wiggleSpeed = 0.5;
    int m_wiggleSeed = 0;
    QVector3D m_wiggle;
};

/// A node that draws. Placement, compositing and visibility live here rather than
/// on Node, because a separator has no position and an output has no opacity --
/// and when they did, the inspector showed seven dead controls for them.
class VisualNode : public PlacedNode
{
    Q_OBJECT

    Q_PROPERTY(bool layerVisible MEMBER m_layerVisible NOTIFY changed)
    Q_PROPERTY(qreal layerOpacity MEMBER m_layerOpacity NOTIFY changed)
    Q_PROPERTY(QString blendMode MEMBER m_blendMode NOTIFY changed)

    // Geometry is normalized to the canvas (0..1) so a project renders the same
    // at 1280x720 preview and 3840x2160 export.
    Q_PROPERTY(qreal posX MEMBER m_posX NOTIFY changed)
    Q_PROPERTY(qreal posY MEMBER m_posY NOTIFY changed)
    Q_PROPERTY(qreal sizeW MEMBER m_sizeW NOTIFY changed)
    Q_PROPERTY(qreal sizeH MEMBER m_sizeH NOTIFY changed)
    Q_PROPERTY(qreal layerRotation MEMBER m_layerRotation NOTIFY changed)

public:
    explicit VisualNode(QObject *parent = nullptr);

    bool layerVisible() const { return m_layerVisible; }
    qreal layerOpacity() const { return m_layerOpacity; }

protected:
    bool m_layerVisible = true;
    qreal m_layerOpacity = 1.0;
    QString m_blendMode = QStringLiteral("normal");
    qreal m_posX = 0.5;
    qreal m_posY = 0.5;
    qreal m_sizeW = 1.0;
    qreal m_sizeH = 1.0;
    qreal m_layerRotation = 0.0;
};

/// A node that owns a SpectrumAnalyzer and produces a frame each tick.
///
/// SpectrumEngine schedules one analysis per live source, so the FFT cost scales
/// with the number of sources rather than with the number of things drawing them.
class AudioSourceNode : public Node
{
    Q_OBJECT

    Q_PROPERTY(QList<qreal> bands READ bands NOTIFY bandsChanged)
    /// How loud this source is, 0..1: the average of its bands. What a Drive follows.
    Q_PROPERTY(qreal level READ level NOTIFY bandsChanged)

public:
    explicit AudioSourceNode(QObject *parent = nullptr);

    /// Analyzer settings for this node. Each source gets its own analyzer, so
    /// band counts and smoothing are genuinely per-node.
    virtual SpectrumParams analysisParams() const = 0;

    /// Receive this frame's analysis. Called on the GUI thread.
    virtual void applyFrame(const SpectrumFrame &frame);

    const SpectrumFrame &frame() const { return m_frame; }
    const QList<qreal> &bands() const { return m_bands; }

    /// Bands below the lowest frequency the window can resolve are left out. They all
    /// repeat the first real one, so on a narrow bass range they would outvote it.
    qreal level() const;

    /// Walk the audio-input chain to the node that owns the PCM.
    ///
    /// Nullptr means "not plugged into anything", which is how the engine knows
    /// to skip this source entirely. An AudioNode is its own root.
    const Node *audioRoot() const;

Q_SIGNALS:
    void bandsChanged();

protected:
    SpectrumFrame m_frame;
    QList<qreal> m_bands;
};

/// The track itself, as a one-band analysis over the full frequency range.
///
/// Deliberately exposes only the `level` every source has and NOT bass/mid/treble: with
/// a single band the centre frequency lands in exactly one of those three buckets and
/// the other two read 0.0, which would be a trap rather than an API.
///
/// What is done to the track is set here as well. A project has exactly one of these and it
/// stands for the track, so whatever changes the sound changes it for everything wired after
/// it, for the speakers and for the export. The node only holds the numbers: AudioEngine is
/// given remix() and does the work.
class AudioNode : public AudioSourceNode
{
    Q_OBJECT

    /// 1.25 is a quarter faster, and a quarter shorter.
    Q_PROPERTY(qreal speed MEMBER m_speed NOTIFY changed)
    /// Off, the pitch goes with the speed, as on a record.
    Q_PROPERTY(bool keepPitch MEMBER m_keepPitch NOTIFY changed)
    /// In semitones, on top of what the speed does to it.
    Q_PROPERTY(qreal pitch MEMBER m_pitch NOTIFY changed)

    // --- Equalizer, in decibels -------------------------------------------
    Q_PROPERTY(qreal eqBass MEMBER m_eqBass NOTIFY changed)
    Q_PROPERTY(qreal eqLowMids MEMBER m_eqLowMids NOTIFY changed)
    Q_PROPERTY(qreal eqMids MEMBER m_eqMids NOTIFY changed)
    Q_PROPERTY(qreal eqHighMids MEMBER m_eqHighMids NOTIFY changed)
    Q_PROPERTY(qreal eqTreble MEMBER m_eqTreble NOTIFY changed)

    /// How much higher the music sounds than the original, in semitones: what the speed does to
    /// it and what `pitch` does, together.
    Q_PROPERTY(qreal semitones READ semitones NOTIFY changed)
    /// Whether any of this makes a difference to the sound.
    Q_PROPERTY(bool remixed READ isRemixed NOTIFY changed)

public:
    explicit AudioNode(QObject *parent = nullptr);

    QString typeId() const override { return QStringLiteral("audio"); }

    SpectrumParams analysisParams() const override;

    /// The settings above, held to what the sound can be made from. A file can say anything.
    RemixSettings remix() const;
    qreal semitones() const { return remix().semitones(); }
    bool isRemixed() const { return !remix().isNeutral(); }

private:
    qreal m_speed = 1.0;
    bool m_keepPitch = false;
    qreal m_pitch = 0.0;
    qreal m_eqBass = 0.0;
    qreal m_eqLowMids = 0.0;
    qreal m_eqMids = 0.0;
    qreal m_eqHighMids = 0.0;
    qreal m_eqTreble = 0.0;
};

/// Conditions the audio into the numbers the spectrum nodes actually draw.
///
/// This exists as its own node because "what the spectrum really is" and "what
/// looks good" are different problems. A faithful FFT readout jitters every
/// frame, slopes off steeply toward the treble, and never sits still. All of the
/// shaping that fixes that lives here, in one place, shared by every spectrum
/// node wired to it -- which also means the FFT runs once per separator rather
/// than once per spectrum.
///
/// It draws nothing; VisualizerCanvas has no delegate for it.
class SeparatorNode : public AudioSourceNode
{
    Q_OBJECT

    // --- Resolution --------------------------------------------------------
    Q_PROPERTY(int bandCount MEMBER m_bandCount NOTIFY changed)
    /// Analysis window length. Longer resolves closely spaced partials but
    /// responds more slowly. Rounded up to a power of two internally.
    Q_PROPERTY(qreal windowMs MEMBER m_windowMs NOTIFY changed)
    Q_PROPERTY(qreal minHz MEMBER m_minHz NOTIFY changed)
    Q_PROPERTY(qreal maxHz MEMBER m_maxHz NOTIFY changed)
    /// 0 = logarithmic band spacing, 1 = linear. Linear over a narrow low range
    /// resolves a bass line's harmonics into separate spikes.
    Q_PROPERTY(qreal hzLinearFactor MEMBER m_hzLinearFactor NOTIFY changed)
    /// Overlapping windows averaged per frame. A single FFT is a high-variance
    /// estimate and the floor between partials looks like grass; averaging
    /// several cuts that noise and leaves clean peaks.
    Q_PROPERTY(int averageCount MEMBER m_averageCount NOTIFY changed)

    // --- Conditioning ------------------------------------------------------
    /// "rms" averages the bins in a band, "peak" takes the loudest. Peak follows
    /// individual partials and is the main cause of frame-to-frame jitter.
    Q_PROPERTY(QString bandMeasure MEMBER m_bandMeasure NOTIFY changed)
    /// "db" maps a floor..ceiling window onto 0..1; "linear" uses raw magnitude
    /// times linearGain. Linear leaves a flat floor with sharp peaks on it,
    /// which is the classic spectrum-analyser look; dB lifts everything and
    /// reads as one continuous mound.
    Q_PROPERTY(QString amplitudeMode MEMBER m_amplitudeMode NOTIFY changed)
    Q_PROPERTY(qreal linearGain MEMBER m_linearGain NOTIFY changed)
    /// Linear mode: black level subtracted after the gain, then rescaled. Quiet
    /// passages still carry rumble in every band; without this the display never
    /// rests at the baseline.
    Q_PROPERTY(qreal linearFloor MEMBER m_linearFloor NOTIFY changed)
    /// Gain at the bottom of the frequency range, ramping to 1.0 at the top.
    /// Bass dominates any mix; pulling the bottom down spreads the picture
    /// across the whole width instead of piling it up at the low end.
    Q_PROPERTY(qreal lowFreqMagnitude MEMBER m_lowFreqMagnitude NOTIFY changed)
    /// Lifts the treble to compensate music's natural roll-off, so the outer
    /// bars stay active instead of sitting on the floor.
    Q_PROPERTY(qreal tiltDbPerOctave MEMBER m_tiltDbPerOctave NOTIFY changed)
    /// Per-band auto-gain, 0..1. Each band is referenced to its own slow-moving
    /// AVERAGE level, so quiet bands stay as animated as loud ones.
    Q_PROPERTY(qreal bandNormalization MEMBER m_bandNormalization NOTIFY changed)
    Q_PROPERTY(qreal normalizationTau MEMBER m_normalizationTau NOTIFY changed)
    Q_PROPERTY(qreal floorDb MEMBER m_floorDb NOTIFY changed)
    Q_PROPERTY(qreal ceilingDb MEMBER m_ceilingDb NOTIFY changed)
    /// Soft gate width above the floor; larger means emptier gaps between hits.
    Q_PROPERTY(qreal gateDb MEMBER m_gateDb NOTIFY changed)
    /// "linear", "log" or "power"
    Q_PROPERTY(QString scalingCurve MEMBER m_scalingCurve NOTIFY changed)
    Q_PROPERTY(qreal gamma MEMBER m_gamma NOTIFY changed)

    // --- Motion ------------------------------------------------------------
    /// "attackDecay" rises fast and falls slow; "symmetric" uses one constant
    /// both ways, which avoids every bar falling at an identical mechanical rate.
    /// "weighted" takes the same two times as attackDecay and gives the bars mass.
    Q_PROPERTY(QString smoothingMode MEMBER m_smoothingMode NOTIFY changed)
    Q_PROPERTY(qreal smoothMs MEMBER m_smoothMs NOTIFY changed)
    Q_PROPERTY(qreal attackMs MEMBER m_attackMs NOTIFY changed)
    Q_PROPERTY(qreal decayMs MEMBER m_decayMs NOTIFY changed)
    /// Blends each band toward its neighbours, 0..1. Turns a comb of unrelated
    /// spikes into a single contour.
    Q_PROPERTY(qreal spatialSmoothing MEMBER m_spatialSmoothing NOTIFY changed)
    /// Pulls down whatever stands beside a taller band, 0..1, so notes read as towers.
    Q_PROPERTY(qreal peakFocus MEMBER m_peakFocus NOTIFY changed)
    /// Minimum drawn level, so idle bars stay visible.
    Q_PROPERTY(qreal floorLevel MEMBER m_floorLevel NOTIFY changed)

    // --- Live data ---------------------------------------------------------
    Q_PROPERTY(qreal bass READ bass NOTIFY bandsChanged)
    Q_PROPERTY(qreal mid READ mid NOTIFY bandsChanged)
    Q_PROPERTY(qreal treble READ treble NOTIFY bandsChanged)

public:
    explicit SeparatorNode(QObject *parent = nullptr);

    QString typeId() const override { return QStringLiteral("separator"); }

    SpectrumParams analysisParams() const override;
    void applyFrame(const SpectrumFrame &frame) override;

    qreal bass() const { return m_bass; }
    qreal mid() const { return m_mid; }
    qreal treble() const { return m_treble; }

private:
    int m_bandCount = 48;
    qreal m_windowMs = 85.0;
    qreal m_minHz = 40.0;
    qreal m_maxHz = 14000.0;
    qreal m_hzLinearFactor = 0.0;
    int m_averageCount = 1;

    QString m_bandMeasure = QStringLiteral("rms");
    QString m_amplitudeMode = QStringLiteral("db");
    qreal m_linearGain = 30.0;
    qreal m_linearFloor = 0.0;
    qreal m_lowFreqMagnitude = 1.0;
    qreal m_tiltDbPerOctave = 0.0;
    qreal m_bandNormalization = 0.7;
    qreal m_normalizationTau = 3.0;
    qreal m_floorDb = -78.0;
    qreal m_ceilingDb = -4.0;
    qreal m_gateDb = 8.0;
    QString m_scalingCurve = QStringLiteral("power");
    qreal m_gamma = 3.0;

    QString m_smoothingMode = QStringLiteral("attackDecay");
    qreal m_smoothMs = 60.0;
    qreal m_attackMs = 5.0;
    qreal m_decayMs = 220.0;
    qreal m_spatialSmoothing = 0.15;
    qreal m_peakFocus = 0.0;
    qreal m_floorLevel = 0.0;

    qreal m_bass = 0.0;
    qreal m_mid = 0.0;
    qreal m_treble = 0.0;
};

/// Frequency-reactive EQ bars: the primary visualizer type.
///
/// Carries only how the bars LOOK. Everything about how the audio is turned into
/// numbers lives on the separator wired to its audio input.
class SpectrumNode : public VisualNode
{
    Q_OBJECT

    // --- Shape -------------------------------------------------------------
    /// "bars", or "curve": one filled outline running smoothly through where the tops of
    /// the bars would be. A curve has no use for barWidthRatio, cornerRadius or barsMatchArc.
    /// Or "fluid": bars with round tops, joined by round valleys to a ground that swells
    /// with them. The rounding follows from the width, so of those three it has only that.
    Q_PROPERTY(QString shape MEMBER m_shape NOTIFY changed)
    Q_PROPERTY(qreal barWidthRatio MEMBER m_barWidthRatio NOTIFY changed)
    /// Fluid only: how far the ground follows the bars up, 0..1. At 0 it is flat.
    Q_PROPERTY(qreal melt MEMBER m_melt NOTIFY changed)
    Q_PROPERTY(qreal cornerRadius MEMBER m_cornerRadius NOTIFY changed)
    Q_PROPERTY(qreal minHeight MEMBER m_minHeight NOTIFY changed)
    Q_PROPERTY(qreal maxHeight MEMBER m_maxHeight NOTIFY changed)

    // --- Placement ---------------------------------------------------------
    /// "linear" or "radial".
    Q_PROPERTY(QString orientation MEMBER m_orientation NOTIFY changed)
    /// Two-sided bars: each one grows both ways from its base line rather than
    /// only into the layer. Works in either orientation -- linear grows up and
    /// down from the centre line, radial grows out and in from the inner ring.
    /// This is a VERTICAL mirror; to mirror the frequency axis use
    /// `mirrorSpectrum`.
    Q_PROPERTY(bool mirrorBars MEMBER m_mirrorBars NOTIFY changed)
    /// Reflects the FREQUENCY axis: the band order is repeated back on itself so
    /// the spectrum reads symmetrically. This is the symmetric skyline look, and
    /// is independent of `orientation`.
    Q_PROPERTY(bool mirrorSpectrum MEMBER m_mirrorSpectrum NOTIFY changed)
    /// Which end of the mirrored spectrum meets in the centre: false puts the
    /// lowest band at both outer edges (treble meeting in the middle), true
    /// flips it. Only meaningful with `mirrorSpectrum`.
    Q_PROPERTY(bool bassInner MEMBER m_bassInner NOTIFY changed)
    /// Radial only: hole size as a fraction of the layer's smaller dimension.
    Q_PROPERTY(qreal innerRadius MEMBER m_innerRadius NOTIFY changed)
    /// Linear only: bends the base line into a circular arc subtending
    /// `|arc| * 180` degrees. 0 is a straight line, positive bows the middle up
    /// (a dome), negative bows it down (a bowl).
    Q_PROPERTY(qreal arc MEMBER m_arc NOTIFY changed)
    /// Bars taper to fill their angular slot at every radius instead of staying
    /// constant-width, so an arced spectrum has no wedge gaps. Only meaningful
    /// with `arc`.
    Q_PROPERTY(bool barsMatchArc MEMBER m_barsMatchArc NOTIFY changed)
    /// Bars that match the arc have square corners, whatever `cornerRadius` says, unless this
    /// is on. Then their tops are round, and where a bar touches a shorter one the inside
    /// corner is too. Only meaningful with `barsMatchArc`.
    Q_PROPERTY(bool roundCorners MEMBER m_roundCorners NOTIFY changed)
    Q_PROPERTY(bool growUpward MEMBER m_growUpward NOTIFY changed)

    // --- Colour ------------------------------------------------------------
    /// "solid", "gradient" or "spectrum" (hue swept across the bars)
    Q_PROPERTY(QString colorMode MEMBER m_colorMode NOTIFY changed)
    Q_PROPERTY(QColor colorA MEMBER m_colorA NOTIFY changed)
    Q_PROPERTY(QColor colorB MEMBER m_colorB NOTIFY changed)
    /// Extra brightness applied in proportion to a bar's level, 0 = off.
    Q_PROPERTY(qreal reactiveBrightness MEMBER m_reactiveBrightness NOTIFY changed)

    // --- Live data, copied from the separator each frame --------------------
    /// Already reflected when `mirrorSpectrum` is set, so the view just draws it.
    Q_PROPERTY(QList<qreal> bands READ bands NOTIFY bandsChanged)
    Q_PROPERTY(int barCount READ barCount NOTIFY bandsChanged)
    /// Bars at each outer edge that carry no distinct content and should not be
    /// drawn. They come from bands below the analysis window's lowest resolvable
    /// frequency, which all collapse onto the same bin; drawn, they merge into
    /// one wide slab.
    Q_PROPERTY(int inactiveEdgeBars READ inactiveEdgeBars NOTIFY bandsChanged)
    Q_PROPERTY(qreal bass READ bass NOTIFY bandsChanged)
    Q_PROPERTY(qreal mid READ mid NOTIFY bandsChanged)
    Q_PROPERTY(qreal treble READ treble NOTIFY bandsChanged)

public:
    explicit SpectrumNode(QObject *parent = nullptr);

    QString typeId() const override { return QStringLiteral("spectrum"); }

    const QList<qreal> &bands() const { return m_bands; }
    int barCount() const { return int(m_bands.size()); }
    int inactiveEdgeBars() const { return m_inactiveEdgeBars; }
    qreal bass() const { return m_bass; }
    qreal mid() const { return m_mid; }
    qreal treble() const { return m_treble; }

    bool mirrorSpectrum() const { return m_mirrorSpectrum; }

    /// Take a separator's frame, applying spectrum mirroring if enabled.
    void takeFrame(const SpectrumFrame &frame);

    /// Drop to nothing, for an unconnected audio input. Wiring is explicit and
    /// visible now, so an unconnected spectrum draws nothing rather than quietly
    /// borrowing whichever separator happened to come first.
    void clearFrame();

Q_SIGNALS:
    void bandsChanged();

private:
    int m_inactiveEdgeBars = 0;
    bool m_mirrorSpectrum = false;
    bool m_bassInner = false;
    QString m_shape = QStringLiteral("bars");
    qreal m_barWidthRatio = 0.65;
    qreal m_melt = 0.35;
    qreal m_cornerRadius = 2.0;
    qreal m_minHeight = 0.005;
    qreal m_maxHeight = 0.8;

    QString m_orientation = QStringLiteral("linear");
    bool m_mirrorBars = false;
    qreal m_innerRadius = 0.35;
    qreal m_arc = 0.0;
    bool m_barsMatchArc = false;
    bool m_roundCorners = false;
    bool m_growUpward = true;

    QString m_colorMode = QStringLiteral("gradient");
    QColor m_colorA = QColor(QStringLiteral("#4cc9f0"));
    QColor m_colorB = QColor(QStringLiteral("#f72585"));
    qreal m_reactiveBrightness = 0.0;

    QList<qreal> m_bands;
    qreal m_bass = 0.0;
    qreal m_mid = 0.0;
    qreal m_treble = 0.0;
};

/// Flat colour behind everything else. A picture is an ImageNode's job.
class BackgroundNode : public VisualNode
{
    Q_OBJECT

    Q_PROPERTY(QColor color MEMBER m_color NOTIFY changed)

public:
    explicit BackgroundNode(QObject *parent = nullptr);
    QString typeId() const override { return QStringLiteral("background"); }

private:
    QColor m_color = QColor(QStringLiteral("#0b0b12"));
};

/// Static text, e.g. the track title.
class TextNode : public VisualNode
{
    Q_OBJECT

    Q_PROPERTY(QString text MEMBER m_text NOTIFY changed)
    Q_PROPERTY(QString fontFamily MEMBER m_fontFamily NOTIFY changed)
    /// Point size as a fraction of canvas height, so text scales with resolution.
    Q_PROPERTY(qreal fontScale MEMBER m_fontScale NOTIFY changed)
    Q_PROPERTY(bool bold MEMBER m_bold NOTIFY changed)
    Q_PROPERTY(QColor color MEMBER m_color NOTIFY changed)
    /// "left", "center" or "right"
    Q_PROPERTY(QString alignment MEMBER m_alignment NOTIFY changed)

public:
    explicit TextNode(QObject *parent = nullptr);
    QString typeId() const override { return QStringLiteral("text"); }

private:
    QString m_text = QStringLiteral("Track title");
    QString m_fontFamily = QStringLiteral("Segoe UI");
    qreal m_fontScale = 0.06;
    bool m_bold = true;
    QColor m_color = QColor(QStringLiteral("#ffffff"));
    QString m_alignment = QStringLiteral("center");
};

/// A still picture loaded from disk.
///
/// The crop is normalized to the SOURCE image rather than given in pixels, so the
/// node needs to know nothing about the file's dimensions and a project survives
/// the image being replaced with one of a different size.
class ImageNode : public VisualNode
{
    Q_OBJECT

    /// A file:// URL string. Stored absolute, exactly as the file dialog hands it
    /// over; the inspector shows a missing-file state rather than moving it.
    Q_PROPERTY(QString source MEMBER m_source NOTIFY changed)
    /// "stretch", "fit" or "crop" -- how the (cropped) image meets its box.
    Q_PROPERTY(QString fillMode MEMBER m_fillMode NOTIFY changed)

    /// The crop rectangle, normalized to the source image. 0,0,1,1 is uncropped.
    Q_PROPERTY(qreal cropX MEMBER m_cropX NOTIFY changed)
    Q_PROPERTY(qreal cropY MEMBER m_cropY NOTIFY changed)
    Q_PROPERTY(qreal cropW MEMBER m_cropW NOTIFY changed)
    Q_PROPERTY(qreal cropH MEMBER m_cropH NOTIFY changed)

    /// The largest the whole source gets on screen, as a fraction of the canvas: what to
    /// decode it at. Equal to size over crop until one of those is driven, and then taken
    /// at whichever end of the drive is bigger, so that the file is read once and not once
    /// a frame.
    Q_PROPERTY(qreal decodeW READ decodeW NOTIFY decodeChanged)
    Q_PROPERTY(qreal decodeH READ decodeH NOTIFY decodeChanged)

public:
    explicit ImageNode(QObject *parent = nullptr);
    QString typeId() const override { return QStringLiteral("image"); }

    qreal decodeW() const { return decodeSize("sizeW", "cropW"); }
    qreal decodeH() const { return decodeSize("sizeH", "cropH"); }

Q_SIGNALS:
    void decodeChanged();

private:
    qreal decodeSize(const char *size, const char *crop) const;

    QString m_source;
    QString m_fillMode = QStringLiteral("crop");
    qreal m_cropX = 0.0;
    qreal m_cropY = 0.0;
    qreal m_cropW = 1.0;
    qreal m_cropH = 1.0;
};

/// Stacks two visual subgraphs: `background` behind, `foreground` in front.
///
/// This is the node that makes the graph a graph rather than a chain -- until it
/// existed, every visual type had at most one visual input and the flatten could
/// only ever produce a straight line.
///
/// It has no properties and is deliberately NOT a VisualNode: it draws nothing,
/// so it must not enter the draw list and must not show the placement section.
/// The compositing is done entirely by port ORDER, which RenderList::flatten
/// already walks -- hence no code here at all.
class MergeNode : public Node
{
    Q_OBJECT

public:
    explicit MergeNode(QObject *parent = nullptr);
    QString typeId() const override { return QStringLiteral("merge"); }
};

/// Moves, scales and rotates its entire upstream subgraph as one unit.
///
/// WHY THIS NEEDS NO OFFSCREEN BUFFER. A visual edge carries no pixels:
/// compositing is Qt Quick's scene graph drawing a flat, z-ordered list of items
/// that all share the canvas coordinate space. Every transform here is affine and
/// expressed about a canvas-relative pivot, and applying one accumulated affine
/// transform to each member of a group is mathematically identical to applying it
/// once to the group. So the flat draw list survives intact; each entry just
/// carries the list of transform nodes enclosing it (RenderList::Entry).
///
/// That equivalence is exact for transform ONLY. It would not hold for a group
/// opacity or a group blend mode -- two overlapping half-transparent layers
/// composited separately do not look like the pair composited then faded -- which
/// is why this node has neither, and why adding them later would mean a real
/// render target rather than another property.
///
/// Not a VisualNode: it has no box of its own and must show no placement section.
class TransformNode : public PlacedNode
{
    Q_OBJECT

    /// Translation as a fraction of canvas width / height, so it survives a
    /// change of export resolution like every other geometry property here.
    Q_PROPERTY(qreal offsetX MEMBER m_offsetX NOTIFY changed)
    Q_PROPERTY(qreal offsetY MEMBER m_offsetY NOTIFY changed)
    /// Both axes at once, on top of scaleX and scaleY. Its own property so that an even
    /// pulse is one link to the music and not two that have to be kept matching.
    Q_PROPERTY(qreal scale MEMBER m_scale NOTIFY changed)
    Q_PROPERTY(qreal scaleX MEMBER m_scaleX NOTIFY changed)
    Q_PROPERTY(qreal scaleY MEMBER m_scaleY NOTIFY changed)
    /// Degrees about the pivot, clockwise.
    Q_PROPERTY(qreal rotation MEMBER m_rotation NOTIFY changed)
    /// The point the scale and rotation happen about, as a fraction of the
    /// canvas -- not of the group's bounding box, which no node knows.
    Q_PROPERTY(qreal pivotX MEMBER m_pivotX NOTIFY changed)
    Q_PROPERTY(qreal pivotY MEMBER m_pivotY NOTIFY changed)

public:
    explicit TransformNode(QObject *parent = nullptr);
    QString typeId() const override { return QStringLiteral("transform"); }

private:
    qreal m_offsetX = 0.0;
    qreal m_offsetY = 0.0;
    qreal m_scale = 1.0;
    qreal m_scaleX = 1.0;
    qreal m_scaleY = 1.0;
    qreal m_rotation = 0.0;
    qreal m_pivotX = 0.5;
    qreal m_pivotY = 0.5;
};

/// Softens, smears and colour-fringes its entire upstream subgraph.
///
/// Three effects, each independently switchable: a Gaussian blur, a chroma-only
/// blur (Cb/Cr softened, luma left sharp) and a radial RGB separation. An
/// optional circle mask scales how much of each a pixel gets, and inverting it
/// makes the frame edges smear while the middle stays sharp -- which is the look
/// this node exists for.
///
/// PER-LAYER, NOT PER-GROUP -- and unlike TransformNode, that is an
/// approximation rather than an identity. The enclosing-stack mechanism is the
/// same one TransformNode uses (RenderList::Entry), but the argument that
/// justifies it there does not carry over: an affine map distributes over a
/// group, a convolution does not. Two overlapping upstream layers therefore give
/// `blur(A) over blur(B)` rather than `blur(A over B)`, and a flat Background
/// upstream stays effectively sharp because blurring a constant colour returns
/// it unchanged. TransformNode's header names group blend and group opacity as
/// the cases that would need a real render target; blur is a third, and it buys
/// its way out of one by accepting that difference. Stack two layers that must
/// smear together under a single Merge and blur is the wrong tool -- blur each
/// arm instead.
///
/// Every amount is a fraction of the CANVAS HEIGHT, never a pixel count, for the
/// same reason every other geometry property here is normalized: a project has
/// to look identical at 640x360 preview and at 4K export.
///
/// Not a VisualNode: it draws nothing, has no box of its own, and must show no
/// placement section.
class BlurNode : public Node
{
    Q_OBJECT

    /// Plain Gaussian softening. Radius as a fraction of canvas height.
    Q_PROPERTY(bool gaussianEnabled MEMBER m_gaussianEnabled NOTIFY changed)
    Q_PROPERTY(qreal gaussianAmount MEMBER m_gaussianAmount NOTIFY changed)
    /// Blurs Cb/Cr only, leaving luma sharp -- edges stay crisp while the colour
    /// bleeds across them.
    Q_PROPERTY(bool chromaBlurEnabled MEMBER m_chromaBlurEnabled NOTIFY changed)
    Q_PROPERTY(qreal chromaBlurAmount MEMBER m_chromaBlurAmount NOTIFY changed)
    /// Chromatic aberration: R and B pulled apart radially from the mask centre.
    Q_PROPERTY(bool chromaSplitEnabled MEMBER m_chromaSplitEnabled NOTIFY changed)
    Q_PROPERTY(qreal chromaSplitAmount MEMBER m_chromaSplitAmount NOTIFY changed)
    /// 0 is three sharp copies, one per colour. Above it each colour is also blurred along
    /// the radius, by this share of the separation: at 1 they run into each other.
    Q_PROPERTY(qreal chromaSplitSmear MEMBER m_chromaSplitSmear NOTIFY changed)

    /// The circle that scales how much effect each pixel gets. Centre and radius
    /// are fractions of the canvas; softness is a fraction of the radius.
    Q_PROPERTY(bool maskEnabled MEMBER m_maskEnabled NOTIFY changed)
    Q_PROPERTY(qreal maskX MEMBER m_maskX NOTIFY changed)
    Q_PROPERTY(qreal maskY MEMBER m_maskY NOTIFY changed)
    Q_PROPERTY(qreal maskRadius MEMBER m_maskRadius NOTIFY changed)
    Q_PROPERTY(qreal maskSoftness MEMBER m_maskSoftness NOTIFY changed)
    /// Off: inside the circle is blurred. On: outside it is.
    Q_PROPERTY(bool maskInvert MEMBER m_maskInvert NOTIFY changed)

public:
    explicit BlurNode(QObject *parent = nullptr);
    QString typeId() const override { return QStringLiteral("blur"); }

private:
    bool m_gaussianEnabled = false;
    qreal m_gaussianAmount = 0.02;
    bool m_chromaBlurEnabled = false;
    qreal m_chromaBlurAmount = 0.05;
    bool m_chromaSplitEnabled = false;
    qreal m_chromaSplitAmount = 0.01;
    qreal m_chromaSplitSmear = 0.0;

    bool m_maskEnabled = false;
    qreal m_maskX = 0.5;
    qreal m_maskY = 0.5;
    qreal m_maskRadius = 0.3;
    qreal m_maskSoftness = 0.5;
    bool m_maskInvert = false;
};

/// The root of the render. Exactly one exists and it cannot be deleted.
///
/// Walking its visual input backwards produces the draw order, which is the whole
/// reason layering needs no array index any more. It is NOT a VisualNode, so it
/// never enters the render list itself.
class OutputNode : public Node
{
    Q_OBJECT

public:
    explicit OutputNode(QObject *parent = nullptr);
    QString typeId() const override { return QStringLiteral("output"); }
};

} // namespace mv
