#pragma once

#include "AudioBuffer.h"
#include "Fft.h"

#include <QVector>
#include <memory>

namespace mv {

/// Exponential blend factor for a given time constant and frame interval, both in
/// seconds. Deriving it from dt is what keeps a 30 fps export looking like a 60 Hz
/// preview, so everything that smooths over time goes through this one function.
/// A time constant of zero or less means no smoothing: 1.
float blendFactor(double tau, double dt);

/// How band magnitudes are shaped before they reach the visualizer.
enum class ScalingCurve
{
    Linear,      ///< normalized dB, straight through
    Logarithmic, ///< emphasises quiet detail
    Power        ///< pow(v, gamma); gamma > 1 tightens, < 1 lifts
};

/// How the bins inside one band are collapsed to a single value.
enum class BandMeasure
{
    Peak, ///< loudest bin. Tracks partials tightly but jitters frame to frame.
    Rms   ///< energy average. Much steadier, and what looks good on screen.
};

/// How band magnitude becomes a 0..1 level.
enum class AmplitudeMode
{
    /// Normalized decibels between a floor and a ceiling. Perceptual, and it
    /// keeps every band visible -- but it lifts the noise between partials just
    /// as much as the partials, so the row reads as one continuous mound.
    Decibel,
    /// Raw magnitude times a gain. Quiet content stays near zero, so individual
    /// partials stand out as sharp spikes over a flat floor. This is what
    /// Avee-style visualizers do and it is the difference between "a mound" and
    /// "a row of peaks".
    Linear
};

/// How the temporal envelope follows the signal.
enum class SmoothingMode
{
    /// Separate rise and fall time constants.
    AttackDecay,
    /// One time constant in both directions. Reads as more organic: an
    /// asymmetric envelope makes every bar fall at the same rate regardless of
    /// the music, which looks mechanical.
    Symmetric,
    /// Attack and decay times, for a bar with mass: it takes a moment to get going and a
    /// moment to stop, so a hit swells and hangs before it sinks. The other two change
    /// speed on the spot, and it is that corner which reads as twitchy, however long the
    /// time constant. A critically damped spring, the quickest one that does not bounce.
    Weighted
};

/// Everything that turns raw audio into numbers a spectrum node can draw.
///
/// These are deliberately "how it should look" controls rather than a faithful
/// analyser: a straight FFT readout is spiky, slopes off steeply toward the
/// treble, and never settles. See SeparatorNode, which owns a set of these and
/// shares its output with every spectrum node wired to it.
struct SpectrumParams
{
    /// True analysis window, in samples. This alone sets frequency resolution:
    /// a pure tone spreads over roughly 2 * sampleRate / windowSamples Hz.
    ///
    /// Deliberately NOT constrained to a power of two. The transform is zero
    /// padded up to one internally, so any window length is available and
    /// resolution can be dialled continuously. Rounding the window itself to a
    /// power of two would quantise resolution in factor-of-two jumps -- 4096
    /// samples gives ~23 Hz and 8192 gives ~12 Hz, with nothing in between.
    int windowSamples = 4096;

    /// Zero-padding factor. Padding does not improve resolution, but it places
    /// more bins under the same peak, which lets the per-band interpolation
    /// locate it smoothly instead of in bin-sized steps.
    int padFactor = 2;

    int bandCount = 48;
    double minHz = 40.0;
    double maxHz = 14000.0;

    /// 0 = logarithmic band spacing (equal width per octave), 1 = linear
    /// (equal width per Hz). Linear over a narrow low range is what resolves a
    /// bass line's individual harmonics into separate spikes; logarithmic over a
    /// wide range smears them together.
    double hzLinearFactor = 0.0;

    /// How many overlapping windows are averaged per frame (Welch's method).
    ///
    /// A single FFT is a high-variance estimate: the noise between partials
    /// jumps around from frame to frame and the display looks like grass.
    /// Averaging several half-overlapped windows cuts that variance roughly by
    /// this factor, which is what leaves a flat floor with clean peaks standing
    /// on it. Costs one extra transform each.
    int averageCount = 1;

    /// Bins inside a band are averaged by default. Peak picks up any stray
    /// partial or noise spike and is the single biggest source of jitter.
    BandMeasure measure = BandMeasure::Rms;

    /// Music falls off roughly 3-6 dB per octave, so an honest spectrum leaves
    /// the treble bars stuck near the floor. Tilting the response back up keeps
    /// the whole width visually alive.
    double tiltDbPerOctave = 0.0;

    /// Per-band auto-gain, 0..1. Each band is referenced to its own slow-moving
    /// AVERAGE level, so a quiet band is as animated as a loud one. A fixed tilt
    /// can only correct the average slope; this also handles a track whose
    /// energy is unevenly spread, which is what stops the outer bars from merely
    /// twitching while the middle does all the work.
    ///
    /// Referenced to the average and not to the recent peak on purpose: a peak
    /// reference pins every band at its own maximum and flattens the dynamics
    /// completely, which measured as a punch ratio of exactly 1.0.
    double bandNormalization = 0.7;

    /// Seconds for a band's reference level to follow a change. Long enough to
    /// ride over individual beats, short enough to track a new section.
    double normalizationTau = 3.0;

    AmplitudeMode amplitude = AmplitudeMode::Decibel;

    /// Linear mode only: magnitude is multiplied by this to reach 0..1.
    double linearGain = 30.0;

    /// Linear mode only: black level, subtracted after the gain and rescaled.
    ///
    /// Quiet passages still contain rumble and room tone across every band. With
    /// no floor those bands sit visibly above the baseline, so the display never
    /// rests. Subtracting a floor puts them at zero and lets the curve act on
    /// what is left, which is what keeps the body low while peaks stay tall.
    double linearFloor = 0.0;

    /// Gain applied at the very bottom of the frequency range, ramping linearly
    /// to 1.0 at the top. 1.0 leaves the response alone.
    ///
    /// Bass dominates almost any mix, so without this the lowest bands tower
    /// over everything and the rest of the display is a footnote. Pulling the
    /// bottom down redistributes the picture across the whole width. This is a
    /// straight ramp across BAND INDEX, unlike tiltDbPerOctave which works in
    /// octaves -- over a narrow linear range there is barely an octave to work
    /// with and a per-octave tilt has almost no effect.
    double lowFreqMagnitude = 1.0;

    // Decibel mode only.
    double floorDb = -78.0;
    double ceilingDb = -4.0;

    /// Pulls anything near the floor down to nothing, so the gaps between beats
    /// read as genuinely empty instead of a low simmer.
    double gateDb = 8.0;

    ScalingCurve curve = ScalingCurve::Power;
    double gamma = 3.0;

    /// Smoothing expressed as TIME CONSTANTS in seconds, deliberately not as
    /// per-frame factors. A per-frame factor would make a 30 fps export decay at
    /// half the rate of a 60 Hz preview and the two would visibly disagree.
    SmoothingMode smoothing = SmoothingMode::AttackDecay;
    double attackTau = 0.005;
    double decayTau = 0.220;
    /// Symmetric mode only: one time constant for both directions.
    double smoothTau = 0.060;

    /// Blends each band toward its neighbours, 0..1. Turns a comb of unrelated
    /// spikes into a contour that reads as one shape.
    double spatialSmoothing = 0.15;

    /// The other way: pulls a band down for standing beside a taller one, 0..1. A peak
    /// keeps its height and the space around it clears.
    ///
    /// A loud bass hit lifts every band in its octave together, and they draw as one block.
    /// Gamma does not take that apart, because they are all loud; what tells a note from
    /// the block is only that it is louder than its neighbours.
    double peakFocus = 0.0;

    /// Minimum drawn level, so idle bars stay visible instead of vanishing.
    double floorLevel = 0.0;

    /// How tall the bands get from another range while there is nothing in their own, 0..1 of
    /// full height. 0 leaves them empty.
    ///
    /// Bars that listen to the bass are at their best in a drop and dead in a verse without
    /// one. Whatever such a passage does have, a voice or a piano, then moves them instead.
    ///
    /// No gain can do this. In a passage without bass there is nothing there to turn up, and
    /// a wider range is another picture where there is a bass.
    double standIn = 0.0;
    double standInMinHz = 150.0;
    double standInMaxHz = 2000.0;
    /// How wide each note of the other range is drawn, as a share of the row. A note up there
    /// is one band wide, and 0 leaves it at that.
    double standInWidth = 2.0 / 9.0;

    /// The same for the bands' own range, where a note does have a width: the window smears it
    /// over some hertz, which over a narrow range is a good part of the row. A longer window
    /// smears it less and is late; this only draws it narrower, or wider.
    bool shapePillars = false;
    double pillarWidth = 0.12;
};

struct SpectrumFrame
{
    QVector<float> bands; ///< bandCount values, each 0..1

    /// Index of the first band that maps to a distinct FFT bin.
    ///
    /// When minHz sits below the lowest frequency the transform can represent,
    /// every band under that point collapses onto the same bin and reports an
    /// identical value. Drawn, they merge into one wide slab at the edge of the
    /// display. They are reported here so a view can leave them out and show a
    /// gap instead, keeping every drawn bar the same width.
    int activeFrom = 0;

    float bass = 0.0f;    ///< aggregate energies for reactive layers, 0..1
    float mid = 0.0f;
    float treble = 0.0f;
};

/// Turns (audio buffer, timestamp) into normalized frequency bands.
///
/// The transform itself is a pure function of the inputs; the only state carried
/// between calls is the smoothing envelope and the auto-gain's reference. Each consumer (live preview, export)
/// owns its own analyzer, so their envelopes evolve independently and neither can
/// perturb the other.
class SpectrumAnalyzer
{
public:
    SpectrumAnalyzer();

    void setParams(const SpectrumParams &params);
    const SpectrumParams &params() const { return m_params; }

    /// Analyze the window centred on `timeSeconds`, advancing the smoothing
    /// envelope by `dt` seconds. Pass the real frame interval: 1/60 for preview,
    /// 1/fps for export.
    SpectrumFrame analyze(const AudioBuffer &buffer, double timeSeconds, double dt);

    /// Drop the smoothing envelope, e.g. after a seek or before an export run.
    void reset();

private:
    void rebuild();
    void layoutBands(int sampleRate);
    /// Weighted smoothing: moves band `b` on toward `target` by `dt` seconds.
    void swing(int b, float target, double dt);
    /// From the normalized decibels, or in linear mode the magnitude after its gain, to 0..1.
    double shaped(double value) const;

    /// How loud a short stretch of the track is, in the bands' own range and in the other.
    struct Moment
    {
        float own = -1.0f;   ///< energy. Below 0: not measured yet
        float other = 0.0f;  ///< energy
        float peak = 0.0f;   ///< the loudest frequency of the other range, tilted
    };
    const Moment &momentAt(const AudioBuffer &buffer, int index);
    /// Puts the other range over m_raw, as far as there is nothing in the bands' own.
    void standIn(const AudioBuffer &buffer, double timeSeconds, float norm);

    SpectrumParams m_params;
    std::unique_ptr<Fft> m_fft;
    int m_fftSize = 0;      ///< padded transform size, a power of two
    int m_windowLen = 0;    ///< true window length inside it

    QVector<float> m_window;   ///< Hann coefficients
    QVector<float> m_frame;    ///< windowed mono samples
    QVector<float> m_scratchRe;
    QVector<float> m_scratchIm;
    QVector<float> m_magnitudes;
    QVector<float> m_power;    ///< accumulator for Welch averaging

    // Fractional bin edges. Integer edges would make neighbouring bands cover
    // different whole numbers of bins whenever the bands are comparable in width
    // to a bin, stamping a fixed comb pattern across the display.
    QVector<float> m_bandLo;    ///< first bin of each band, fractional
    QVector<float> m_bandHi;    ///< last bin of each band, fractional
    QVector<float> m_bandGainDb;///< per-band tilt, precomputed
    QVector<float> m_centreHz;
    QVector<float> m_raw;       ///< pre-smoothing values, reused each frame
    QVector<float> m_smoothed;
    QVector<float> m_velocity;  ///< of m_smoothed, a second. Weighted mode only
    QVector<float> m_bandRefDb; ///< per-band reference peak for auto-gain

    /// What has been measured of the track so far, one for every kMomentEvery seconds, and
    /// the samples it was measured in. Holding on to those is what makes comparing them safe:
    /// a new track can never be at the address of the old one.
    QVector<Moment> m_moments;
    QVector<float> m_momentsOf;
    std::unique_ptr<Fft> m_momentFft;

    int m_activeFrom = 0;   ///< bands below this share one bin and are duplicates
    int m_builtForRate = 0;
    bool m_dirty = true;
};

} // namespace mv
