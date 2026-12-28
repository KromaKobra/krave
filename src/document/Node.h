#pragma once

#include "Lyrics.h"
#include "NodePorts.h"
#include "TextEffects.h"

#include <RemixSettings.h>
#include <SpectrumAnalyzer.h>

#include <QColor>
#include <QHash>
#include <QList>
#include <QObject>
#include <QQmlEngine>
#include <QQmlPropertyMap>
#include <QSizeF>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVariantList>
#include <QVector>
#include <QVector3D>

namespace mv {

class NodeGraph;
class RenderList;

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
    /// And without whatever canBeDriven() turns down.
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
    /// May a Drive move this decimal setting? Yes, but for the few that the time in the track is
    /// reckoned with, like a speed. What such a setting does depends on all the time before, so
    /// a small change of it two minutes in is a jump to somewhere else. Adding it up frame by
    /// frame would not jump, but then a moment's picture would depend on how the playhead got
    /// there.
    virtual bool canBeDriven(const QString &setting) const;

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

protected:
    /// Not `wiggleSpeed`: how far a wiggle has got is that times the time.
    bool canBeDriven(const QString &setting) const override;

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
    /// Draws every note pillarWidth wide, a share of the row, instead of as wide as the
    /// window smears it. The top of each stays where it is.
    Q_PROPERTY(bool shapePillars MEMBER m_shapePillars NOTIFY changed)
    Q_PROPERTY(qreal pillarWidth MEMBER m_pillarWidth NOTIFY changed)
    /// Minimum drawn level, so idle bars stay visible.
    Q_PROPERTY(qreal floorLevel MEMBER m_floorLevel NOTIFY changed)

    // --- While there is nothing in the range --------------------------------
    /// How tall the bands get from another part of the music while their own is empty, 0..1
    /// of full height. Whatever is wired or linked to this one gets it too. 0 is off.
    Q_PROPERTY(qreal standInHeight MEMBER m_standInHeight NOTIFY changed)
    Q_PROPERTY(qreal standInMinHz MEMBER m_standInMinHz NOTIFY changed)
    Q_PROPERTY(qreal standInMaxHz MEMBER m_standInMaxHz NOTIFY changed)
    /// pillarWidth, for the notes that stand in.
    Q_PROPERTY(qreal standInWidth MEMBER m_standInWidth NOTIFY changed)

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
    bool m_shapePillars = false;
    qreal m_pillarWidth = 0.12;
    qreal m_floorLevel = 0.0;

    qreal m_standInHeight = 0.0;
    qreal m_standInMinHz = 150.0;
    qreal m_standInMaxHz = 2000.0;
    qreal m_standInWidth = 2.0 / 9.0;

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
    /// The band in the centre is drawn once. Otherwise either half brings its own, and two bars
    /// side by side that are always level look like one twice as wide. The same goes for where
    /// a radial spectrum closes. Off, as it was before there was a choice: a bar less makes all
    /// the others a little wider. Only meaningful with `mirrorSpectrum`.
    Q_PROPERTY(bool singleCentreBar MEMBER m_singleCentreBar NOTIFY changed)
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
    bool m_singleCentreBar = false;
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

/// Text that stays the same, e.g. the track title.
///
/// Its words do, for the length of a song. A glitch and a sweep of light are there to keep them
/// from being the one dead thing in a picture that moves. Where both are this frame comes from
/// the time in the track, as a wiggle does, and TextEffects.h has how.
class TextNode : public VisualNode
{
    Q_OBJECT

    Q_PROPERTY(QString text MEMBER m_text NOTIFY changed)
    /// By name, and so only as good as the fonts of the computer it is opened on. Empty is
    /// whatever font the desktop uses.
    Q_PROPERTY(QString fontFamily MEMBER m_fontFamily NOTIFY changed)
    /// 100 to 900; 400 is regular and 700 is bold. One the font does not have is drawn in the
    /// nearest it has.
    Q_PROPERTY(int fontWeight MEMBER m_fontWeight NOTIFY changed)
    Q_PROPERTY(bool italic MEMBER m_italic NOTIFY changed)
    /// What a project had before there were weights. Still here so that one is read as it was
    /// meant, and not saved, because fontWeight says it.
    Q_PROPERTY(bool bold READ bold WRITE setBold NOTIFY changed STORED false)
    /// Point size as a fraction of canvas height, so text scales with resolution.
    Q_PROPERTY(qreal fontScale MEMBER m_fontScale NOTIFY changed)
    Q_PROPERTY(QColor color MEMBER m_color NOTIFY changed)
    /// "left", "center" or "right"
    Q_PROPERTY(QString alignment MEMBER m_alignment NOTIFY changed)

    // --- Glitch -------------------------------------------------------------
    // Slices of the line jump sideways, and its colours come apart.
    Q_PROPERTY(bool glitchEnabled MEMBER m_glitchEnabled NOTIFY changed)
    /// How violent, 0 to 1. This is the one to link to a kick, with 0 as the setting itself.
    Q_PROPERTY(qreal glitchAmount MEMBER m_glitchAmount NOTIFY changed)
    /// The share of all moments in which it may glitch, 0 to 1. Without this a linked glitch is
    /// there on every single kick, and the title is hard to read for the whole of a drop.
    Q_PROPERTY(qreal glitchOften MEMBER m_glitchOften NOTIFY changed)
    /// How far red and blue get from green at the most, as a fraction of the font size.
    Q_PROPERTY(qreal glitchSplit MEMBER m_glitchSplit NOTIFY changed)

    // --- Light sweep --------------------------------------------------------
    // A streak of light that crosses the letters now and then.
    Q_PROPERTY(bool sweepEnabled MEMBER m_sweepEnabled NOTIFY changed)
    /// Seconds of the video, both. From one streak to the next, and for one to get across.
    Q_PROPERTY(qreal sweepEvery MEMBER m_sweepEvery NOTIFY changed)
    Q_PROPERTY(qreal sweepTakes MEMBER m_sweepTakes NOTIFY changed)
    /// From its middle to where it ends, as a fraction of the width of the written line. Not of
    /// the box, which is often as wide as the canvas.
    Q_PROPERTY(qreal sweepWidth MEMBER m_sweepWidth NOTIFY changed)
    /// Not white at first, because the text is, and nothing is lighter than that.
    Q_PROPERTY(QColor sweepColor MEMBER m_sweepColor NOTIFY changed)
    /// Light around the letters that the streak is on. 0 is none.
    Q_PROPERTY(qreal sweepGlow MEMBER m_sweepGlow NOTIFY changed)

    // --- This frame ---------------------------------------------------------
    /// It glitches while this is below glitchOften. The canvas compares the two, because
    /// glitchOften can be linked to the music and only the canvas reads the live value.
    Q_PROPERTY(qreal glitchChance READ glitchChance NOTIFY effectsMoved STORED false)
    /// How far each slice has jumped, -1..1, from the top down.
    Q_PROPERTY(QList<qreal> glitchSlices READ glitchSlices NOTIFY effectsMoved STORED false)
    /// How far the streak has come, 0 up to 1, or -1 while there is none.
    Q_PROPERTY(qreal streak READ streak NOTIFY effectsMoved STORED false)

public:
    explicit TextNode(QObject *parent = nullptr);
    QString typeId() const override { return QStringLiteral("text"); }

    bool bold() const { return m_fontWeight >= 600; }
    void setBold(bool bold);

    qreal glitchChance() const { return m_tear.chance; }
    const QList<qreal> &glitchSlices() const { return m_tear.slices; }
    qreal streak() const { return m_streak; }
    /// Moves on to `seconds` into the track. Once a frame.
    void effectsTo(double seconds);

Q_SIGNALS:
    /// Apart from `changed`, because this is not an edit.
    void effectsMoved();

protected:
    /// Not when a streak sets out, nor how long it takes. Both decide where it is by now, and a
    /// link would make it jump about.
    bool canBeDriven(const QString &setting) const override;

private:
    QString m_text = QStringLiteral("Track title");
    QString m_fontFamily;
    int m_fontWeight = 700;
    bool m_italic = false;
    qreal m_fontScale = 0.06;
    QColor m_color = QColor(QStringLiteral("#ffffff"));
    QString m_alignment = QStringLiteral("center");

    bool m_glitchEnabled = false;
    qreal m_glitchAmount = 0.5;
    qreal m_glitchOften = 0.25;
    qreal m_glitchSplit = 0.06;

    bool m_sweepEnabled = false;
    qreal m_sweepEvery = 4.0;
    qreal m_sweepTakes = 1.0;
    qreal m_sweepWidth = 0.15;
    QColor m_sweepColor = QColor(QStringLiteral("#ff5fa2"));
    qreal m_sweepGlow = 0.6;

    Tear m_tear;
    qreal m_streak = -1.0;
};

/// The words of the song, each line while it is sung.
///
/// The words are the text of an .lrc file, held in the project itself: it opens on a computer
/// that does not have the file, and a mistake in the words can be put right here and undone.
///
/// WHAT IS ON SCREEN IS A FUNCTION OF THE TIME IN THE TRACK, as a wiggle is, and for the same
/// reason: the preview, a jump along the timeline and an export have to agree. showAt() works it
/// out from nothing but the time, the settings and the speed, and keeps nothing from the frame
/// before. A QML animation would go by the clock on the wall instead.
///
/// TIMES IN THE FILE BELONG TO THE SONG, and a remix that is a quarter faster gets to each of
/// them a quarter sooner. So do the delay and the longest line. The gap and the times of coming
/// on and going off belong to the picture, and a fade of 0.2 s takes that at any speed.
///
/// `line`, `pieces`, `leaving` and `amounts` are what to draw this frame. Where on the canvas
/// each piece belongs is worked out there, by whoever draws them.
class LyricsNode : public VisualNode
{
    Q_OBJECT

    // --- Words --------------------------------------------------------------
    /// As in the file, times and all.
    Q_PROPERTY(QString lyrics MEMBER m_lyrics NOTIFY changed)
    /// Seconds of the song. Above 0 the words come later, for a file made for another edit.
    Q_PROPERTY(qreal delay MEMBER m_delay NOTIFY changed)
    /// How long a line stays when neither the file nor the next line says, in seconds of the song.
    Q_PROPERTY(qreal longestLine MEMBER m_longestLine NOTIFY changed)
    /// How long before the next line this one is gone, in seconds of the video.
    Q_PROPERTY(qreal lineGap MEMBER m_lineGap NOTIFY changed)

    // --- Type ---------------------------------------------------------------
    // The font as on TextNode, which explains each.
    Q_PROPERTY(QString fontFamily MEMBER m_fontFamily NOTIFY changed)
    Q_PROPERTY(int fontWeight MEMBER m_fontWeight NOTIFY changed)
    Q_PROPERTY(bool italic MEMBER m_italic NOTIFY changed)
    Q_PROPERTY(qreal fontScale MEMBER m_fontScale NOTIFY changed)
    /// Between the letters, as a fraction of the font size.
    Q_PROPERTY(qreal letterSpacing MEMBER m_letterSpacing NOTIFY changed)
    /// "asWritten", "upper" or "lower"
    Q_PROPERTY(QString capitals MEMBER m_capitals NOTIFY changed)
    /// What becomes of a line that is wider than the box: "shrink", or "wrap" to another row.
    Q_PROPERTY(QString tooLong MEMBER m_tooLong NOTIFY changed)
    /// "left", "center" or "right"
    Q_PROPERTY(QString alignment MEMBER m_alignment NOTIFY changed)
    Q_PROPERTY(QColor color MEMBER m_color NOTIFY changed)

    // --- Glow and shadow ----------------------------------------------------
    // Sizes and distances are fractions of the canvas's height, as a blur's are, and both ways:
    // a shadow with the same X as Y falls at 45 degrees on any canvas.
    Q_PROPERTY(bool glowEnabled MEMBER m_glowEnabled NOTIFY changed)
    Q_PROPERTY(QColor glowColor MEMBER m_glowColor NOTIFY changed)
    Q_PROPERTY(qreal glowSize MEMBER m_glowSize NOTIFY changed)
    /// How many times as strong as the blurred letters it is made of. Above 1 it is solid close to
    /// the letters.
    Q_PROPERTY(qreal glowStrength MEMBER m_glowStrength NOTIFY changed)
    Q_PROPERTY(bool shadowEnabled MEMBER m_shadowEnabled NOTIFY changed)
    Q_PROPERTY(QColor shadowColor MEMBER m_shadowColor NOTIFY changed)
    Q_PROPERTY(qreal shadowSize MEMBER m_shadowSize NOTIFY changed)
    Q_PROPERTY(qreal shadowX MEMBER m_shadowX NOTIFY changed)
    Q_PROPERTY(qreal shadowY MEMBER m_shadowY NOTIFY changed)

    // --- Coming on and going off ---------------------------------------------
    // The same settings twice. All of them add up, so a line can rise, fade and sharpen at once,
    // and each says where a piece comes from or where it goes to. Its place is the line's own.

    /// Seconds, of the whole line. One too short for both has them both in proportion.
    Q_PROPERTY(qreal inTime MEMBER m_inTime NOTIFY changed)
    /// "line", "words" or "letters": what moves by itself.
    Q_PROPERTY(QString inPieces MEMBER m_inPieces NOTIFY changed)
    /// Of a piece with the next: 0 has one after another, 1 all at once.
    Q_PROPERTY(qreal inOverlap MEMBER m_inOverlap NOTIFY changed)
    /// "forward", "backward", "middle" or "random"
    Q_PROPERTY(QString inOrder MEMBER m_inOrder NOTIFY changed)
    Q_PROPERTY(bool inFade MEMBER m_inFade NOTIFY changed)
    /// Fractions of the canvas, X of its width and Y of its height.
    Q_PROPERTY(qreal inSlideX MEMBER m_inSlideX NOTIFY changed)
    Q_PROPERTY(qreal inSlideY MEMBER m_inSlideY NOTIFY changed)
    Q_PROPERTY(qreal inZoom MEMBER m_inZoom NOTIFY changed)
    /// Degrees.
    Q_PROPERTY(qreal inTurn MEMBER m_inTurn NOTIFY changed)
    /// How far out of focus, as a fraction of canvas height.
    Q_PROPERTY(qreal inBlur MEMBER m_inBlur NOTIFY changed)
    /// "even", "soft" or "overshoot"
    Q_PROPERTY(QString inMovement MEMBER m_inMovement NOTIFY changed)

    Q_PROPERTY(qreal outTime MEMBER m_outTime NOTIFY changed)
    Q_PROPERTY(QString outPieces MEMBER m_outPieces NOTIFY changed)
    Q_PROPERTY(qreal outOverlap MEMBER m_outOverlap NOTIFY changed)
    Q_PROPERTY(QString outOrder MEMBER m_outOrder NOTIFY changed)
    Q_PROPERTY(bool outFade MEMBER m_outFade NOTIFY changed)
    Q_PROPERTY(qreal outSlideX MEMBER m_outSlideX NOTIFY changed)
    Q_PROPERTY(qreal outSlideY MEMBER m_outSlideY NOTIFY changed)
    Q_PROPERTY(qreal outZoom MEMBER m_outZoom NOTIFY changed)
    Q_PROPERTY(qreal outTurn MEMBER m_outTurn NOTIFY changed)
    Q_PROPERTY(qreal outBlur MEMBER m_outBlur NOTIFY changed)
    Q_PROPERTY(QString outMovement MEMBER m_outMovement NOTIFY changed)

    // --- What was read ------------------------------------------------------
    Q_PROPERTY(int lineCount READ lineCount NOTIFY changed)
    /// Texts without a time, which are never shown.
    Q_PROPERTY(int untimedLines READ untimedLines NOTIFY changed)
    /// Where the words start and end, in seconds of the song and without the delay.
    Q_PROPERTY(qreal firstTime READ firstTime NOTIFY changed)
    Q_PROPERTY(qreal lastTime READ lastTime NOTIFY changed)

    // --- This frame ---------------------------------------------------------
    /// The line that is on, or "" between lines.
    Q_PROPERTY(QString line READ line NOTIFY lineChanged)
    /// What it is drawn as: [{ text, at }], with the place in `line` that each begins at.
    Q_PROPERTY(QVariantList pieces READ pieces NOTIFY lineChanged)
    /// Is it going off, rather than coming on or just there?
    Q_PROPERTY(bool leaving READ isLeaving NOTIFY moved)
    /// How far on each piece is: 0 is away, 1 is in its place, and Overshoot goes past that.
    Q_PROPERTY(QList<qreal> amounts READ amounts NOTIFY moved)

public:
    explicit LyricsNode(QObject *parent = nullptr);
    QString typeId() const override { return QStringLiteral("lyrics"); }

    /// Reads a file into `lyrics`. Says what is wrong if that fails, and leaves the words there
    /// are as they were.
    Q_INVOKABLE QString readFile(const QUrl &file);

    int lineCount() const { return int(read().lines.size()); }
    int untimedLines() const { return read().untimed; }
    qreal firstTime() const;
    qreal lastTime() const;

    QString line() const { return m_line; }
    const QVariantList &pieces() const { return m_pieces; }
    bool isLeaving() const { return m_leaving; }
    const QList<qreal> &amounts() const { return m_amounts; }

    /// Moves on to `seconds` into the track as it is heard, which is `speed` times as fast as
    /// the song. Once a frame.
    void showAt(double seconds, double speed);

Q_SIGNALS:
    // Apart from `changed`, because neither is an edit.
    void lineChanged();
    void moved();

protected:
    /// Not the times, and nothing about coming on and going off. The latter is over in a moment,
    /// and what a link had made of it would look like chance.
    bool canBeDriven(const QString &setting) const override;

private:
    /// What `lyrics` says, read again only when it is another text.
    const Lyrics &read() const;

    QString m_lyrics;
    qreal m_delay = 0.0;
    qreal m_longestLine = 5.0;
    qreal m_lineGap = 0.1;

    QString m_fontFamily;
    int m_fontWeight = 700;
    bool m_italic = false;
    qreal m_fontScale = 0.05;
    qreal m_letterSpacing = 0.0;
    QString m_capitals = QStringLiteral("asWritten");
    QString m_tooLong = QStringLiteral("shrink");
    QString m_alignment = QStringLiteral("center");
    QColor m_color = QColor(QStringLiteral("#ffffff"));

    bool m_glowEnabled = true;
    QColor m_glowColor = QColor(QStringLiteral("#4a63d8"));
    qreal m_glowSize = 0.007;
    qreal m_glowStrength = 3.0;
    bool m_shadowEnabled = true;
    QColor m_shadowColor = QColor(QStringLiteral("#a0101030"));
    qreal m_shadowSize = 0.01;
    qreal m_shadowX = 0.0;
    qreal m_shadowY = 0.004;

    qreal m_inTime = 0.2;
    QString m_inPieces = QStringLiteral("line");
    qreal m_inOverlap = 0.5;
    QString m_inOrder = QStringLiteral("forward");
    bool m_inFade = true;
    qreal m_inSlideX = 0.0;
    qreal m_inSlideY = 0.0;
    qreal m_inZoom = 1.0;
    qreal m_inTurn = 0.0;
    qreal m_inBlur = 0.0;
    QString m_inMovement = QStringLiteral("even");

    qreal m_outTime = 0.2;
    QString m_outPieces = QStringLiteral("line");
    qreal m_outOverlap = 0.5;
    QString m_outOrder = QStringLiteral("forward");
    bool m_outFade = true;
    qreal m_outSlideX = 0.0;
    qreal m_outSlideY = 0.0;
    qreal m_outZoom = 1.0;
    qreal m_outTurn = 0.0;
    qreal m_outBlur = 0.0;
    QString m_outMovement = QStringLiteral("even");

    mutable Lyrics m_read;
    mutable QString m_readFrom;

    QString m_line;
    LyricUnit m_unit = LyricUnit::Line; ///< that the pieces are
    QVariantList m_pieces;
    bool m_leaving = false;
    QList<qreal> m_amounts;
};

/// What floats in the air of the picture: dust, snow, embers, petals, lights out of focus.
///
/// WHERE EACH PARTICLE IS IS A FUNCTION OF THE TIME IN THE TRACK, as a wiggle is, and for the same
/// reason: the preview, a jump along the timeline and an export have to agree. So nothing is
/// pushed along and no particle is remembered. One is worked out from its number, the pattern and
/// how far everything has moved by now, by the graphics card: see shaders/particles.vert.
///
/// WHAT CAN BE LINKED TO THE MUSIC FOLLOWS FROM THAT. A place is a speed times all the time before,
/// so whatever goes into that product, two minutes in, is a jump to somewhere else when it changes
/// a little: the speeds, the direction, the spread, and the depth, which has near ones go faster.
/// The rest says how a moment looks and may move as it likes. `push` is there for the beat: it
/// moves things without anything having to be added up.
///
/// Sizes and distances are fractions of the canvas's HEIGHT, both ways, and speeds are heights a
/// second, so that a direction is the same angle on any canvas.
class ParticlesNode : public VisualNode
{
    Q_OBJECT

    // --- What they are -------------------------------------------------------
    /// "glow", "disc", "star" or "petal"
    Q_PROPERTY(QString shape MEMBER m_shape NOTIFY changed)
    Q_PROPERTY(int count MEMBER m_count NOTIFY changed)
    /// From side to side, of one half way between near and far.
    Q_PROPERTY(qreal size MEMBER m_size NOTIFY changed)
    /// 0 has them all alike, but for the depth.
    Q_PROPERTY(qreal sizeVariation MEMBER m_sizeVariation NOTIFY changed)
    /// How much longer they are than wide, along the way they go: 0 is round, 10 is rain.
    Q_PROPERTY(qreal stretch MEMBER m_stretch NOTIFY changed)
    /// Which random arrangement. Two nodes with the same one lie on top of each other.
    Q_PROPERTY(int seed MEMBER m_seed NOTIFY changed)

    // --- Light ---------------------------------------------------------------
    /// Each particle has a colour of its own, somewhere between the two.
    Q_PROPERTY(QColor colorA MEMBER m_colorA NOTIFY changed)
    Q_PROPERTY(QColor colorB MEMBER m_colorB NOTIFY changed)
    /// Above 1 their middles burn out to white, which opacity cannot do.
    Q_PROPERTY(qreal brightness MEMBER m_brightness NOTIFY changed)
    /// How far they go dark in between, each at its own time.
    Q_PROPERTY(qreal twinkle MEMBER m_twinkle NOTIFY changed)
    /// Times a second.
    Q_PROPERTY(qreal twinkleSpeed MEMBER m_twinkleSpeed NOTIFY changed)

    // --- Movement ------------------------------------------------------------
    /// "drift" across the box, or "flight": towards whoever is watching, out of its middle.
    Q_PROPERTY(QString motion MEMBER m_motion NOTIFY changed)
    /// In flight, how many times a second one gets all the way here.
    Q_PROPERTY(qreal speed MEMBER m_speed NOTIFY changed)
    /// Drift only: degrees clockwise from straight up.
    Q_PROPERTY(qreal direction MEMBER m_direction NOTIFY changed)
    /// Drift only: how far apart their directions are, in degrees. 360 is every way there is.
    Q_PROPERTY(qreal spread MEMBER m_spread NOTIFY changed)
    /// How far each strays from its straight line.
    Q_PROPERTY(qreal sway MEMBER m_sway NOTIFY changed)
    /// Times a second, to and fro. Petals turn over by it as well.
    Q_PROPERTY(qreal swaySpeed MEMBER m_swaySpeed NOTIFY changed)
    /// Out from the middle of the box, the near ones further than the far: a step forward by
    /// whoever is watching. This is what to link to a kick.
    Q_PROPERTY(qreal push MEMBER m_push NOTIFY changed)

    // --- Depth ---------------------------------------------------------------
    /// How much larger and faster the near ones are than the far ones, 0..1.
    Q_PROPERTY(qreal depth MEMBER m_depth NOTIFY changed)
    /// How large a point gets that is as far out of focus as they go.
    Q_PROPERTY(qreal defocus MEMBER m_defocus NOTIFY changed)
    /// What is sharp: 0 is the furthest, 1 the nearest.
    Q_PROPERTY(qreal focus MEMBER m_focus NOTIFY changed)
    /// How much of the box, from each side, they take to appear and to be gone.
    Q_PROPERTY(qreal edgeFade MEMBER m_edgeFade NOTIFY changed)

    // --- This frame ----------------------------------------------------------
    /// How far everything has gone by now. Worked out here, in doubles, because it is the time
    /// multiplied up; a graphics card would run out of digits.
    Q_PROPERTY(qreal travel READ travel NOTIFY drifted STORED false)
    Q_PROPERTY(qreal swayTurns READ swayTurns NOTIFY drifted STORED false)
    Q_PROPERTY(qreal twinkleTurns READ twinkleTurns NOTIFY drifted STORED false)
    /// The size the box was set to, for the one place that needs it and not the live one: what
    /// `travel` is a share of. Shared by a size that follows the music, it would be a jump.
    Q_PROPERTY(QSizeF restSize READ restSize NOTIFY changed STORED false)

public:
    explicit ParticlesNode(QObject *parent = nullptr);
    QString typeId() const override { return QStringLiteral("particles"); }

    qreal travel() const { return m_travel; }
    qreal swayTurns() const { return m_swayTurns; }
    qreal twinkleTurns() const { return m_twinkleTurns; }
    QSizeF restSize() const { return {m_sizeW, m_sizeH}; }

    /// Moves on to `seconds` into the track. Once a frame.
    void driftTo(double seconds);

Q_SIGNALS:
    /// Apart from `changed`, because this is not an edit.
    void drifted();

protected:
    /// Nothing that a place is multiplied up from. See above.
    bool canBeDriven(const QString &setting) const override;

private:
    QString m_shape = QStringLiteral("glow");
    int m_count = 160;
    qreal m_size = 0.008;
    qreal m_sizeVariation = 0.6;
    qreal m_stretch = 0.0;
    int m_seed = 0;

    QColor m_colorA = QColor(QStringLiteral("#ffffff"));
    QColor m_colorB = QColor(QStringLiteral("#ffd9b8"));
    qreal m_brightness = 1.0;
    qreal m_twinkle = 0.5;
    qreal m_twinkleSpeed = 0.25;

    QString m_motion = QStringLiteral("drift");
    qreal m_speed = 0.03;
    qreal m_direction = 20.0;
    qreal m_spread = 120.0;
    qreal m_sway = 0.03;
    qreal m_swaySpeed = 0.1;
    qreal m_push = 0.0;

    qreal m_depth = 0.6;
    qreal m_defocus = 0.03;
    qreal m_focus = 0.4;
    qreal m_edgeFade = 0.05;

    qreal m_travel = 0.0;
    qreal m_swayTurns = 0.0;
    qreal m_twinkleTurns = 0.0;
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
    /// How much of the layer's own colour stays where it was. At 0 a layer thinner than the
    /// separation has none left: it becomes a red copy and a blue one. At 1 only its own is left.
    Q_PROPERTY(qreal chromaSplitKeep MEMBER m_chromaSplitKeep NOTIFY changed)
    /// How solid the separated copies are, 0 being the layer without a separation.
    Q_PROPERTY(qreal chromaSplitStrength MEMBER m_chromaSplitStrength NOTIFY changed)
    /// "outward", along the radius, or "sideways", along the width only: for the sides of bars
    /// and not their tops.
    Q_PROPERTY(QString chromaSplitDirection MEMBER m_chromaSplitDirection NOTIFY changed)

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
    qreal m_chromaSplitKeep = 0.0;
    qreal m_chromaSplitStrength = 1.0;
    QString m_chromaSplitDirection = QStringLiteral("outward");

    bool m_maskEnabled = false;
    qreal m_maskX = 0.5;
    qreal m_maskY = 0.5;
    qreal m_maskRadius = 0.3;
    qreal m_maskSoftness = 0.5;
    bool m_maskInvert = false;
};

/// Shows its upstream subgraph only where another picture is: that picture is the stencil.
///
/// What is plugged into `mask` is drawn to a texture and never seen. How much there is of it at a
/// point, its opacity and not its colour, is how much is left there of what comes into `visual`. So
/// a taller copy of the bars can be the window that something else is seen through, and it moves
/// with the music because it is a spectrum like any other. Soft edges are a Blur in the mask's arm.
///
/// With nothing plugged into `mask` it lets everything through, and the port says that it is
/// waiting. RenderList::flatten leaves it out then, so that costs nothing either.
///
/// PER LAYER, as a Blur is, and by the same stack (RenderList::Entry). Cutting each layer and
/// stacking them is the same picture as cutting the stack wherever the mask is all there or not
/// there at all. On a soft edge, where two layers overlap, a little more of the lower one shows.
/// The price is a texture for the layer and one for the mask, for every layer upstream: mask the
/// one thing that needs it and not the whole picture.
///
/// A Transform upstream of the mask moves the picture and not the stencil. That is most of what
/// masks are for, and it is why an Entry knows which transforms an effect is itself under.
///
/// Not a VisualNode: it draws nothing of its own.
class MaskNode : public Node
{
    Q_OBJECT
    Q_MOC_INCLUDE("RenderList.h")

    /// Off: what the mask covers stays. On: what it covers goes.
    Q_PROPERTY(bool invert MEMBER m_invert NOTIFY changed)
    /// What the stencil is drawn from, furthest back first: `mask`'s arm, flattened as the
    /// Output's is. NodeGraph keeps it up to date.
    Q_PROPERTY(mv::RenderList *matte READ matte CONSTANT STORED false)

public:
    explicit MaskNode(QObject *parent = nullptr);
    QString typeId() const override { return QStringLiteral("mask"); }

    RenderList *matte() const { return m_matte; }

private:
    bool m_invert = false;
    RenderList *m_matte = nullptr; ///< a child of this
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
