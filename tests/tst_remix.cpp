#include "Equalizer.h"
#include "Limiter.h"
#include "PhaseMorph.h"
#include "Remixer.h"
#include "Resampler.h"
#include "TimeStretch.h"

#include <QTest>
#include <QVector>

#include <cmath>
#include <complex>
#include <functional>
#include <limits>

using namespace mv;

namespace {

constexpr int kRate = 48000;
constexpr double kPi = 3.14159265358979323846;

/// A track of whatever `at(seconds)` says, the same in every channel.
AudioBuffer track(double seconds, const std::function<double(double)> &at, int channels = 2)
{
    const int frames = int(std::lround(seconds * kRate));
    QVector<float> samples(qsizetype(frames) * channels);
    for (int i = 0; i < frames; ++i) {
        for (int c = 0; c < channels; ++c)
            samples[qsizetype(i) * channels + c] = float(at(double(i) / kRate));
    }
    return AudioBuffer(std::move(samples), kRate, channels);
}

std::function<double(double)> tone(double hz, double amplitude = 0.5)
{
    return [=](double t) { return amplitude * std::sin(2 * kPi * hz * t); };
}

/// The first channel, from one moment to another.
QVector<double> cut(const AudioBuffer &buffer, double from, double to)
{
    QVector<double> samples;
    const int first = int(from * kRate);
    const int last = std::min<int>(int(to * kRate), int(buffer.frameCount()));
    for (int i = first; i < last; ++i)
        samples << buffer.samples().at(qsizetype(i) * buffer.channels());
    return samples;
}

QVector<double> toDoubles(const QVector<float> &samples)
{
    return QVector<double>(samples.begin(), samples.end());
}

/// How strong one frequency is, as the amplitude of a sine. Hann-windowed, so that what is
/// beside it does not leak in.
double strengthOf(const QVector<double> &samples, double hz)
{
    // Pointers that go round, instead of a sine and a cosine for every sample.
    std::complex<double> sum, at(1.0), hann(1.0);
    const std::complex<double> step = std::polar(1.0, 2 * kPi * hz / kRate);
    const std::complex<double> hannStep = std::polar(1.0, 2 * kPi / double(samples.size()));
    double weight = 0.0;
    for (double sample : samples) {
        const double w = 0.5 - 0.5 * hann.real();
        sum += w * sample * at;
        weight += w;
        at *= step;
        hann *= hannStep;
    }
    return 2.0 * std::abs(sum) / weight;
}

/// The strongest frequency within a tenth of `near`, to a twentieth of a hertz.
double frequencyNear(const QVector<double> &samples, double near)
{
    double best = near, strongest = 0.0;
    for (double step : {near * 0.004, near * 0.0004, 0.05}) {
        const double middle = best;
        const double reach = step == near * 0.004 ? near * 0.1 : step * 12;
        for (double hz = middle - reach; hz <= middle + reach; hz += step) {
            if (const double s = strengthOf(samples, hz); s > strongest) {
                strongest = s;
                best = hz;
            }
        }
    }
    return best;
}

double decibels(double ratio) { return 20.0 * std::log10(std::max(ratio, 1e-12)); }

double rms(const QVector<double> &samples)
{
    double sum = 0.0;
    for (double s : samples)
        sum += s * s;
    return std::sqrt(sum / double(std::max<qsizetype>(1, samples.size())));
}

/// What is left of `samples` once a sine of `hz`, whatever its phase, is taken out.
double residue(const QVector<double> &samples, double hz)
{
    // Least squares: the sine and the cosine are all but orthogonal over this many periods.
    double ss = 0, cc = 0, sc = 0, xs = 0, xc = 0;
    for (int i = 0; i < samples.size(); ++i) {
        const double s = std::sin(2 * kPi * hz * i / kRate), c = std::cos(2 * kPi * hz * i / kRate);
        ss += s * s; cc += c * c; sc += s * c;
        xs += samples.at(i) * s; xc += samples.at(i) * c;
    }
    const double det = ss * cc - sc * sc;
    const double a = (xs * cc - xc * sc) / det, b = (xc * ss - xs * sc) / det;
    QVector<double> left = samples;
    for (int i = 0; i < left.size(); ++i)
        left[i] -= a * std::sin(2 * kPi * hz * i / kRate) + b * std::cos(2 * kPi * hz * i / kRate);
    return rms(left);
}

RemixSettings speed(double value, bool keepPitch = false)
{
    RemixSettings s;
    s.speed = value;
    s.keepPitch = keepPitch;
    return s;
}

double loudest(const AudioBuffer &buffer)
{
    float most = 0.0f;
    for (float s : buffer.samples())
        most = std::max(most, std::abs(s));
    return most;
}

} // namespace

#define NEAR(actual, expected, within)                                                       \
    QVERIFY2(std::abs((actual) - (expected)) <= (within),                                    \
             qPrintable(QStringLiteral("%1 is not within %2 of %3")                          \
                            .arg(double(actual)).arg(double(within)).arg(double(expected))))

/// The sound of a remix: each stage by itself, then a whole track through all of them.
class TestRemix : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    // ---- the stages
    void resamplingKeepsATonePure();
    void speedingUpFoldsNothingBack();
    void stretchingKeepsThePitch_data();
    void stretchingKeepsThePitch();
    void eachBandMovesItsOwnRange_data();
    void eachBandMovesItsOwnRange();
    void theLimiterHoldsTheCeilingAndLeavesTheRestAlone();
    void aMorphKeepsANoteThatIsUpsideDown();

    // ---- a whole track
    void neutralIsTheOriginal();
    void lengthFollowsSpeed_data();
    void lengthFollowsSpeed();
    void speedMovesThePitchUnlessKept();
    void clicksLandWhereTheyShould_data();
    void clicksLandWhereTheyShould();
    void cuttingTheTrackUpChangesNothing();
    void joinsCannotBeHeard_data();
    void joinsCannotBeHeard();
    void theSameOnOneCoreAndOnMany();
    void anEqualizerChangeSoundsLikeStartingOver();
    void settingsAreHeldToTheirLimits();
    void shortAndOddTracksSurvive();
    void aBoostNeverClips();
    void cancellingGivesUpQuickly();
};

// -------------------------------------------------------------------- the stages

void TestRemix::resamplingKeepsATonePure()
{
    const AudioBuffer source = track(2.0, tone(1000));
    QVector<float> out(kRate);
    float *channels[] = {out.data()};
    // From between two frames, and well inside the track.
    Resampler(1.25).read(AudioBuffer(QVector<float>(track(2.0, tone(1000), 1).samples()), kRate, 1),
                         12000.3, kRate, channels);

    const QVector<double> heard = toDoubles(out);
    NEAR(frequencyNear(heard, 1250), 1250.0, 0.1);
    NEAR(decibels(strengthOf(heard, 1250) / 0.5), 0.0, 0.05);
    QVERIFY2(decibels(residue(heard, 1250) / rms(heard)) < -80.0,
             qPrintable(QString::number(decibels(residue(heard, 1250) / rms(heard)))));
}

void TestRemix::speedingUpFoldsNothingBack()
{
    // Twice as fast, 23 kHz is 46 kHz, which there is no room for. It has to go, and not come
    // back as a whistle at 2 kHz.
    const AudioBuffer source = track(2.0, tone(23000), 1);
    QVector<float> out(kRate / 2);
    float *channels[] = {out.data()};
    Resampler(2.0).read(source, 12000, int(out.size()), channels);
    QVERIFY2(decibels(rms(toDoubles(out)) / rms(cut(source, 0.5, 1.5))) < -70.0,
             qPrintable(QString::number(decibels(rms(toDoubles(out)) / rms(cut(source, 0.5, 1.5))))));
}

void TestRemix::stretchingKeepsThePitch_data()
{
    QTest::addColumn<double>("ratio");
    QTest::newRow("shorter") << 0.8;
    QTest::newRow("longer") << 1.25;
    QTest::newRow("much longer") << 3.0;
}

void TestRemix::stretchingKeepsThePitch()
{
    QFETCH(double, ratio);
    const AudioBuffer source = track(4.0, tone(440), 1);
    const float *in[] = {source.samples().constData()};
    QVector<float> samples(qsizetype(4.0 * kRate * ratio));
    float *out[] = {samples.data()};
    QVERIFY(timeStretch(in, int(source.frameCount()), out, int(samples.size()), 1, kRate));

    const AudioBuffer result(std::move(samples), kRate, 1);
    const QVector<double> middle = cut(result, 1.0, 2.0);
    NEAR(frequencyNear(middle, 440), 440.0, 1.0);
    NEAR(decibels(rms(middle) / rms(cut(source, 1.0, 2.0))), 0.0, 0.5);
}

void TestRemix::eachBandMovesItsOwnRange_data()
{
    QTest::addColumn<int>("band");
    QTest::addColumn<double>("inside");
    QTest::addColumn<double>("outside");
    QTest::newRow("bass") << int(RemixSettings::Bass) << 40.0 << 1000.0;
    QTest::newRow("low mids") << int(RemixSettings::LowMids) << 300.0 << 3500.0;
    QTest::newRow("mids") << int(RemixSettings::Mids) << 1000.0 << 80.0;
    QTest::newRow("high mids") << int(RemixSettings::HighMids) << 3500.0 << 300.0;
    QTest::newRow("treble") << int(RemixSettings::Treble) << 16000.0 << 1000.0;
}

void TestRemix::eachBandMovesItsOwnRange()
{
    QFETCH(int, band);
    QFETCH(double, inside);
    QFETCH(double, outside);

    for (double gain : {12.0, -12.0}) {
        std::array<double, RemixSettings::kBands> gains{};
        gains[size_t(band)] = gain;
        const auto change = [&gains](double hz) {
            const AudioBuffer source = track(1.0, tone(hz, 0.1), 1);
            QVector<float> samples = source.samples();
            float *channels[] = {samples.data()};
            Equalizer(gains, kRate).process(channels, int(samples.size()), 1);
            return decibels(strengthOf(cut(AudioBuffer(samples, kRate, 1), 0.2, 1.0), hz) / 0.1);
        };
        NEAR(change(inside), gain, 1.5);
        NEAR(change(outside), 0.0, 1.5);
    }
}

void TestRemix::theLimiterHoldsTheCeilingAndLeavesTheRestAlone()
{
    // Quiet, then four times too loud for a fifth of a second, then quiet.
    const auto burst = [](double t) {
        return (t > 1.0 && t < 1.2 ? 4.0 : 0.3) * std::sin(2 * kPi * 60 * t);
    };
    const AudioBuffer source = track(4.0, burst, 1);
    QVector<float> samples = source.samples();
    float *channels[] = {samples.data()};
    Limiter::process(channels, int(samples.size()), 1, kRate);
    for (float s : std::as_const(samples))
        QVERIFY(std::abs(s) <= Limiter::kCeiling);

    // Long before it and long after, it was never there.
    for (int i = 0; i < int(0.9 * kRate); ++i)
        QCOMPARE(samples.at(i), source.samples().at(i));
    NEAR(samples.at(int(3.504 * kRate)), source.samples().at(int(3.504 * kRate)), 1e-4);

    const AudioBuffer quiet = track(1.0, tone(100, 0.9), 1);
    samples = quiet.samples();
    float *untouched[] = {samples.data()};
    Limiter::process(untouched, int(samples.size()), 1, kRate);
    QCOMPARE(samples, quiet.samples());
}

void TestRemix::aMorphKeepsANoteThatIsUpsideDown()
{
    // Two notes, one of them as it is and the other the wrong way up: a plain fade between the
    // two loses the second halfway.
    constexpr int reach = PhaseMorph::kReach, frames = kRate;
    const AudioBuffer from = track(2.0, [](double t) {
        return 0.3 * std::sin(2 * kPi * 55 * t) + 0.3 * std::sin(2 * kPi * 330 * t);
    }, 1);
    const AudioBuffer to = track(2.0, [](double t) {
        return 0.3 * std::sin(2 * kPi * 55 * t) - 0.3 * std::sin(2 * kPi * 330 * t);
    }, 1);
    // All of it on the left: the right has nothing to say about which way anything turns.
    const QVector<float> nothing(2 * kRate);
    const float *one[] = {from.samples().constData() + reach, nothing.constData() + reach};
    const float *other[] = {to.samples().constData() + reach,
                            nothing.constData() + reach};
    QVector<float> samples(frames), right(frames);
    float *out[] = {samples.data(), right.data()};
    PhaseMorph::run(one, other, out, frames, 2);
    QCOMPARE(right, QVector<float>(frames));

    NEAR(samples.constFirst(), one[0][0], 1e-5);
    NEAR(samples.constLast(), other[0][frames - 1], 1e-5);
    const AudioBuffer result(samples, kRate, 1);
    for (double t = 0.0; t < 0.85; t += 0.05) {
        const QVector<double> now = cut(result, t, t + 0.15);
        NEAR(decibels(strengthOf(now, 55) / 0.3), 0.0, 0.5);
        NEAR(decibels(strengthOf(now, 330) / 0.3), 0.0, 0.5);
    }
}

// ----------------------------------------------------------------- a whole track

void TestRemix::neutralIsTheOriginal()
{
    const AudioBuffer source = track(1.0, tone(440));
    Remixer remixer;
    QCOMPARE(remixer.render(source, {}).samples().constData(), source.samples().constData());

    // Faster, and as much lower again: back at the pitch, but not at the length.
    RemixSettings notNeutral = speed(1.25);
    notNeutral.pitch = -notNeutral.semitones();
    QVERIFY(!notNeutral.isNeutral());
    // Keeping a pitch that does not move is nothing to do.
    QVERIFY(speed(1.0, true).isNeutral());
}

void TestRemix::lengthFollowsSpeed_data()
{
    QTest::addColumn<double>("faster");
    QTest::addColumn<bool>("keepPitch");
    for (double faster : {0.5, 0.85, 1.25, 2.0}) {
        for (bool kept : {false, true})
            QTest::addRow("%g%s", faster, kept ? ", pitch kept" : "") << faster << kept;
    }
}

void TestRemix::lengthFollowsSpeed()
{
    QFETCH(double, faster);
    QFETCH(bool, keepPitch);
    const AudioBuffer source = track(25.0, tone(440));
    const AudioBuffer remix = Remixer().render(source, speed(faster, keepPitch));
    QCOMPARE(remix.frameCount(), qint64(std::llround(double(source.frameCount()) / faster)));
    QCOMPARE(remix.sampleRate(), kRate);
    QCOMPARE(remix.channels(), 2);
    // To the very end, not only to the end of the last whole piece.
    const double end = remix.duration();
    NEAR(decibels(rms(cut(remix, end - 0.5, end - 0.1)) / rms(cut(source, 1.0, 1.4))), 0.0, 1.0);
}

void TestRemix::speedMovesThePitchUnlessKept()
{
    const AudioBuffer source = track(4.0, tone(440));
    Remixer remixer;
    const auto pitchOf = [&](const RemixSettings &settings, double near) {
        return frequencyNear(cut(remixer.render(source, settings), 1.0, 2.0), near);
    };
    NEAR(pitchOf(speed(1.25), 550), 550.0, 0.2);
    NEAR(pitchOf(speed(1.25, true), 440), 440.0, 1.0);

    RemixSettings octave;
    octave.pitch = 12.0;
    NEAR(pitchOf(octave, 880), 880.0, 1.0);
    QCOMPARE(remixer.render(source, octave).frameCount(), source.frameCount());

    // On top of what the speed does.
    RemixSettings both = speed(1.25);
    both.pitch = 12.0;
    NEAR(pitchOf(both, 1100), 1100.0, 1.5);
}

void TestRemix::clicksLandWhereTheyShould_data()
{
    lengthFollowsSpeed_data();
}

/// The bars follow the remix and the user knows the song, so nothing in it may move about.
void TestRemix::clicksLandWhereTheyShould()
{
    QFETCH(double, faster);
    QFETCH(bool, keepPitch);

    // One every 2.5 s for long enough to go through several pieces and the joins between them.
    constexpr double length = 60.0, apart = 2.5;
    const AudioBuffer source = track(length, [](double t) {
        const double since = std::fmod(t, apart);
        return since < 0.02 ? 0.8 * std::exp(-since * 400) * std::sin(2 * kPi * 2000 * since) : 0.0;
    });
    const AudioBuffer remix = Remixer().render(source, speed(faster, keepPitch));

    for (double click = apart; click < length - 1.0; click += apart) {
        const double expected = click / faster;
        const QVector<double> around = cut(remix, expected - 0.2, expected + 0.2);
        // Its middle, by where the energy is. The peak itself is smeared by a stretch.
        double energy = 0.0, when = 0.0;
        for (int i = 0; i < around.size(); ++i) {
            energy += around.at(i) * around.at(i);
            when += around.at(i) * around.at(i) * i;
        }
        QVERIFY2(energy > 0.0, qPrintable(QString::number(click)));
        NEAR(when / energy / kRate - 0.2, 0.0, 0.006);
    }
}

/// What each piece is made with is a run-up and a look ahead. With too little of either, it
/// does not begin the way the one before it left off.
void TestRemix::cuttingTheTrackUpChangesNothing()
{
    // Loud enough for the limiter to be at work across the cuts. Before the one at ten seconds,
    // which is 12.5 in the source, it is quiet until a moment after, and then very loud.
    const AudioBuffer source = track(27.0, [](double t) {
        const double sound = (0.5 + 0.4 * std::sin(2 * kPi * 0.7 * t)) * std::sin(2 * kPi * 50 * t)
                           + 0.2 * std::sin(2 * kPi * 2500 * t);
        return t < 11.5 || t > 12.6 ? sound : t < 12.502 ? 0.05 * sound : 4.0 * sound;
    }, 1);
    RemixSettings settings = speed(1.25);
    settings.gains = {12.0, 0.0, -3.0, 0.0, 4.0};
    const AudioBuffer remix = Remixer().render(source, settings);

    // The same in one go, from the silence before the track to that after it.
    const int frames = int(remix.frameCount());
    constexpr int before = kRate;
    QVector<float> whole(before + frames + Limiter::lookAhead(kRate));
    float *out[] = {whole.data()};
    Resampler(1.25).read(source, -before * 1.25, int(whole.size()), out);
    Equalizer(settings.gains, kRate).process(out, int(whole.size()), 1);
    Limiter::process(out, int(whole.size()), 1, kRate);

    float furthest = 0.0f;
    int where = 0;
    for (int i = 0; i < frames; ++i) {
        const float off = std::abs(whole.at(before + i) - remix.samples().at(i));
        if (off > furthest) {
            furthest = off;
            where = i;
        }
    }
    QVERIFY2(furthest < 1e-4f,
             qPrintable(QStringLiteral("%1 at frame %2 of %3").arg(furthest).arg(where).arg(frames)));
}

void TestRemix::joinsCannotBeHeard_data()
{
    QTest::addColumn<double>("faster");
    QTest::newRow("faster") << 1.25;
    QTest::newRow("slower") << 0.85;
}

void TestRemix::joinsCannotBeHeard()
{
    QFETCH(double, faster);
    // A held chord is the worst there is. The notes are ones that come out of step from one
    // piece to the next: at 1.25, any that fits evenly into five seconds would fit by luck.
    constexpr double notes[] = {55.1, 220.07, 277.14, 329.7};
    const AudioBuffer source = track(66.0, [&](double t) {
        double sum = 0.0;
        for (double hz : notes)
            sum += 0.15 * std::sin(2 * kPi * hz * t);
        return sum;
    }, 1);
    const AudioBuffer remix = Remixer().render(source, speed(faster, true));

    for (double hz : notes) {
        for (double t = 0.3; t < remix.duration() - 0.5; t += 0.03)
            NEAR(decibels(strengthOf(cut(remix, t, t + 0.12), hz) / 0.15), 0.0, 1.0);
    }
}

void TestRemix::theSameOnOneCoreAndOnMany()
{
    const AudioBuffer source = track(45.0, [](double t) {
        return 0.6 * std::sin(2 * kPi * 80 * t) + 0.3 * std::sin(2 * kPi * (300 + 40 * t) * t);
    });
    for (bool keepPitch : {false, true}) {
        RemixSettings settings = speed(0.85, keepPitch);
        settings.gains[RemixSettings::Bass] = 9.0;
        QCOMPARE(Remixer(1).render(source, settings).samples(),
                 Remixer(8).render(source, settings).samples());
    }
}

void TestRemix::anEqualizerChangeSoundsLikeStartingOver()
{
    // The stretched track is kept for the next change of the equalizer. It must not be kept
    // for anything else.
    const AudioBuffer source = track(25.0, tone(200, 0.3));
    const AudioBuffer other = track(25.0, tone(300, 0.3));
    RemixSettings boosted = speed(1.25, true);
    boosted.gains[RemixSettings::Bass] = 6.0;
    RemixSettings higher = boosted;
    higher.pitch = 3.0;

    Remixer remixer;
    remixer.render(source, speed(1.25, true));
    QCOMPARE(remixer.render(source, boosted).samples(), Remixer().render(source, boosted).samples());
    QCOMPARE(remixer.render(source, higher).samples(), Remixer().render(source, higher).samples());
    QCOMPARE(remixer.render(other, higher).samples(), Remixer().render(other, higher).samples());
}

void TestRemix::settingsAreHeldToTheirLimits()
{
    constexpr double nonsense = std::numeric_limits<double>::quiet_NaN();
    RemixSettings wild;
    wild.speed = 0.0;
    wild.pitch = -1000.0;
    wild.gains = {1000.0, -1000.0, nonsense, 0.0, 0.0};
    const RemixSettings held = wild.limited();
    QCOMPARE(held.speed, RemixSettings::kSlowest);
    QCOMPARE(held.pitch, -RemixSettings::kMostSemitones);
    QCOMPARE(held.gains, (std::array<double, 5>{24.0, -24.0, 0.0, 0.0, 0.0}));
    wild.speed = nonsense;
    QCOMPARE(wild.limited().speed, 1.0);

    // And nobody has to remember to ask.
    const AudioBuffer source = track(1.0, tone(440));
    wild.speed = 0.0;
    const AudioBuffer remix = Remixer().render(source, wild);
    QCOMPARE(remix.frameCount(), source.frameCount() * 4);
    for (float s : remix.samples())
        QVERIFY(std::isfinite(s));
}

void TestRemix::shortAndOddTracksSurvive()
{
    RemixSettings all = speed(1.25, true);
    all.pitch = 2.0;
    all.gains[RemixSettings::Treble] = 3.0;
    for (const RemixSettings &settings : {speed(1.25), speed(0.5, true), all}) {
        QVERIFY(Remixer().render({}, settings).isEmpty());
        for (double seconds : {0.0001, 0.05, 0.4, 10.0, 20.1}) {
            for (int channels : {1, 2, 6}) {
                const AudioBuffer source = track(seconds, tone(440), channels);
                const AudioBuffer remix = Remixer().render(source, settings);
                QCOMPARE(remix.frameCount(),
                         qint64(std::llround(double(source.frameCount()) / settings.speed)));
                QCOMPARE(remix.channels(), channels);
                if (seconds >= 0.4) {
                    const double middle = remix.duration() / 2;
                    NEAR(decibels(rms(cut(remix, middle - 0.05, middle + 0.05)) / (0.5 / std::sqrt(2))),
                         0.0, 1.5);
                }
            }
        }
    }
}

void TestRemix::aBoostNeverClips()
{
    const AudioBuffer source = track(25.0, [](double t) {
        return 0.6 * std::sin(2 * kPi * 50 * t) + 0.35 * std::sin(2 * kPi * 3000 * t);
    });
    for (bool keepPitch : {false, true}) {
        RemixSettings settings = speed(0.85, keepPitch);
        settings.gains[RemixSettings::Bass] = 12.0;
        const AudioBuffer remix = Remixer().render(source, settings);
        QVERIFY(loudest(remix) <= double(Limiter::kCeiling));
        // Turned down only as far as it had to be.
        QVERIFY(loudest(remix) > 0.9);
    }
}

void TestRemix::cancellingGivesUpQuickly()
{
    const AudioBuffer source = track(30.0, tone(440));
    Remixer remixer;
    remixer.cancel();
    QVERIFY(remixer.render(source, speed(1.25, true)).isEmpty());
}

QTEST_GUILESS_MAIN(TestRemix)
#include "tst_remix.moc"
