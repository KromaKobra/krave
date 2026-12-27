#include "AudioEngine.h"
#include "EditorContext.h"

#include <FfmpegLocator.h>

#include <QDataStream>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <cmath>

using namespace mv;

namespace {

constexpr int kRate = 48000;

AudioBuffer constant(float value, int frames, int channels = 2)
{
    return AudioBuffer(QVector<float>(qsizetype(frames) * channels, value), kRate, channels);
}

/// A mono 16-bit WAV of a steady tone.
void writeTone(const QString &path, double hz, double seconds)
{
    QByteArray samples;
    QDataStream out(&samples, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);
    for (int i = 0; i < int(kRate * seconds); ++i)
        out << qint16(12000 * std::sin(2 * M_PI * hz * i / kRate));

    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QDataStream wav(&file);
    wav.setByteOrder(QDataStream::LittleEndian);
    wav.writeRawData("RIFF", 4);
    wav << quint32(36 + samples.size());
    wav.writeRawData("WAVEfmt ", 8);
    wav << quint32(16) << quint16(1) << quint16(1) << quint32(kRate) << quint32(kRate * 2)
        << quint16(2) << quint16(16);
    wav.writeRawData("data", 4);
    wav << quint32(samples.size());
    wav.writeRawData(samples.constData(), int(samples.size()));
}

RemixSettings speed(double value, bool keepPitch = false)
{
    RemixSettings s;
    s.speed = value;
    s.keepPitch = keepPitch;
    return s;
}

/// How often the tone in a buffer goes round in a second, from how often it crosses zero.
double pitchOf(const AudioBuffer &buffer)
{
    int crossings = 0;
    const int from = kRate / 2, to = kRate;
    for (int i = from; i < to; ++i) {
        const float a = buffer.samples().at(qsizetype(i) * buffer.channels());
        const float b = buffer.samples().at(qsizetype(i + 1) * buffer.channels());
        crossings += a < 0 && b >= 0;
    }
    return crossings * double(kRate) / (to - from);
}

} // namespace

#define NEAR(actual, expected, within)                                                       \
    QVERIFY2(std::abs((actual) - (expected)) <= (within),                                    \
             qPrintable(QStringLiteral("%1 is not within %2 of %3")                          \
                            .arg(double(actual)).arg(double(within)).arg(double(expected))))

/// A remix taking the place of the track, in the middle of a song.
class TestPlayback : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();

    // ---- what the speakers read
    void aSwapKeepsThePlace();
    void aSwapFadesInsteadOfClicking();
    void aSeekEndsTheFade();
    void readingPastTheEndIsSilence();

    // ---- the engine
    void aRemixChangesTheLength();
    void aRemixKeepsThePlaceInTheSong();
    void aRemixWhilePlayingKeepsPlaying();
    void onlyTheLastOfManyChangesIsMade();
    void aLateRemixOfTheOldTrackIsDropped();
    void aTrackIsNeverHeardUnderAnothersName();
    void aNewTrackIsRemixedToo();
    void backToNeutralIsTheOriginal();
    void finishingWaitsForTheLastChange();
    void quittingDoesNotWaitForARemix();

    // ---- with the rest of the editor
    void aProjectRemixesTheTrackThatIsOpen();
    void aRemixDoesNotRestartTheBars();

private:
    /// The path of a track with one note in it.
    QString tone(double seconds, double hz);
    /// Import one and wait for it.
    void open(AudioEngine &engine, double seconds, double hz = 440);
    QTemporaryDir m_dir;
};

void TestPlayback::initTestCase()
{
    QVERIFY(m_dir.isValid());
}

QString TestPlayback::tone(double seconds, double hz)
{
    const QString path = m_dir.filePath(QStringLiteral("%1-%2.wav").arg(hz).arg(seconds));
    if (!QFile::exists(path))
        writeTone(path, hz, seconds);
    return path;
}

void TestPlayback::open(AudioEngine &engine, double seconds, double hz)
{
    QSignalSpy opened(&engine, &AudioEngine::trackChanged);
    engine.importFile(QUrl::fromLocalFile(tone(seconds, hz)));
    QTRY_COMPARE(opened.count(), 1);
    QVERIFY(!engine.isLoading());
}

#define NEEDS_FFMPEG()                                                                       \
    do {                                                                                     \
        if (!ffmpeg::isAvailable())                                                          \
            QSKIP("no ffmpeg on this machine");                                              \
    } while (false)

// ------------------------------------------------------------ what the speakers read

void TestPlayback::aSwapKeepsThePlace()
{
    PcmCursorDevice device;
    device.setBuffer(constant(0.5f, 96000));
    device.setCursorFrame(48000);
    const auto swap = device.replaceBuffer(constant(0.5f, 76800), 0.8);
    QCOMPARE(swap.before, 48000);
    QCOMPARE(swap.after, 38400);
    QCOMPARE(device.cursorFrame(), 38400);
}

void TestPlayback::aSwapFadesInsteadOfClicking()
{
    PcmCursorDevice device;
    device.setBuffer(constant(0.5f, 96000));
    device.open(QIODevice::ReadOnly | QIODevice::Unbuffered);
    constexpr int bytesPerFrame = 2 * int(sizeof(float));

    QByteArray heard = device.read(1000 * bytesPerFrame);
    device.replaceBuffer(constant(-0.5f, 96000), 1.0);
    // In several reads, as the sink does it, and none of them the length of the fade.
    for (int i = 0; i < 20; ++i)
        heard += device.read(333 * bytesPerFrame);
    device.dropFaded();
    heard += device.read(1000 * bytesPerFrame);

    const auto *samples = reinterpret_cast<const float *>(heard.constData());
    const int count = int(heard.size() / qsizetype(sizeof(float)));
    QCOMPARE(count, 2 * (1000 + 20 * 333 + 1000));
    QCOMPARE(samples[0], 0.5f);
    QCOMPARE(samples[count - 1], -0.5f);
    for (int i = 2; i < count; ++i)
        QVERIFY2(std::abs(samples[i] - samples[i - 2]) < 0.01f, qPrintable(QString::number(i / 2)));
}

void TestPlayback::aSeekEndsTheFade()
{
    PcmCursorDevice device;
    device.setBuffer(constant(0.5f, 96000));
    device.replaceBuffer(constant(-0.5f, 96000), 1.0);
    device.setCursorFrame(10);
    device.open(QIODevice::ReadOnly | QIODevice::Unbuffered);
    float first = 0.0f;
    device.read(reinterpret_cast<char *>(&first), 8);
    QCOMPARE(first, -0.5f);
}

void TestPlayback::readingPastTheEndIsSilence()
{
    PcmCursorDevice device;
    device.setBuffer(constant(0.5f, 1000));
    device.open(QIODevice::ReadOnly | QIODevice::Unbuffered);
    device.read(900 * 8);
    // The new one is shorter than where the old one had got to.
    QSignalSpy finished(&device, &PcmCursorDevice::playbackFinished);
    QCOMPARE(device.replaceBuffer(constant(0.5f, 500), 1.0).after, 500);
    const QByteArray after = device.read(4000);
    QVERIFY(!after.isEmpty());
    QCOMPARE(after.count('\0'), after.size());
    QCOMPARE(finished.count(), 1);
}

// ------------------------------------------------------------------------ the engine

void TestPlayback::aRemixChangesTheLength()
{
    NEEDS_FFMPEG();
    AudioEngine engine;
    open(engine, 5.0);
    QCOMPARE(engine.duration(), 5.0);
    QVERIFY(!engine.isRemixed());

    QSignalSpy sound(&engine, &AudioEngine::soundChanged);
    QSignalSpy track(&engine, &AudioEngine::trackChanged);
    engine.setRemix(speed(1.25));
    QVERIFY(engine.isRemixing());
    QTRY_COMPARE(sound.count(), 1);
    QVERIFY(!engine.isRemixing());
    QVERIFY(engine.isRemixed());
    QCOMPARE(engine.duration(), 4.0);
    QCOMPARE(engine.originalDuration(), 5.0);
    NEAR(pitchOf(engine.buffer()), 550.0, 2.0);
    QVERIFY(!engine.waveform().isEmpty());
    // The same file, so nothing that remembers files hears about it.
    QCOMPARE(track.count(), 0);
}

void TestPlayback::aRemixKeepsThePlaceInTheSong()
{
    NEEDS_FFMPEG();
    AudioEngine engine;
    open(engine, 6.0);
    engine.seek(4.0);
    engine.setRemix(speed(2.0));
    engine.finishRemix();
    NEAR(engine.position(), 2.0, 1e-3);
    engine.setRemix(speed(0.5, true));
    engine.finishRemix();
    NEAR(engine.position(), 8.0, 1e-3);
    engine.setRemix({});
    engine.finishRemix();
    NEAR(engine.position(), 4.0, 1e-3);
}

void TestPlayback::aRemixWhilePlayingKeepsPlaying()
{
    NEEDS_FFMPEG();
    AudioEngine engine;
    open(engine, 30.0);
    engine.setVolume(0.0);
    engine.seek(10.0);
    engine.play();
    if (!engine.isPlaying())
        QSKIP("nothing to play on");
    QTRY_VERIFY(engine.position() > 10.2);

    // In the time of the song, which goes on at whatever speed is set.
    double song = engine.position();
    double now = 1.0;
    for (double next : {1.25, 1.3, 0.8, 1.0}) {
        engine.setRemix(speed(next));
        QElapsedTimer clock;
        clock.start();
        engine.finishRemix();
        now = next;
        QVERIFY(engine.isPlaying());
        const double after = engine.position() * now;
        // On by no more than the time that took, and a tenth of a second for what the speakers
        // had been given already.
        NEAR(after, song, 0.15 + clock.elapsed() / 1000.0 * 1.3);
        const double before = engine.position();
        QTRY_VERIFY(engine.position() > before + 0.1);
        song = engine.position() * now;
    }
}

void TestPlayback::onlyTheLastOfManyChangesIsMade()
{
    NEEDS_FFMPEG();
    AudioEngine engine;
    open(engine, 20.0);
    QSignalSpy sound(&engine, &AudioEngine::soundChanged);
    for (int i = 1; i <= 50; ++i)
        engine.setRemix(speed(1.0 + i / 100.0));
    QTRY_VERIFY(!engine.isRemixing());
    QCOMPARE(engine.duration(), std::round(20.0 * kRate / 1.5) / kRate);
    // All in one turn of the event loop, the way a style sets its eight settings.
    QCOMPARE(sound.count(), 1);

    // And over many turns, as from a slider: each may be the last there is time for.
    for (int i = 1; i <= 50; ++i) {
        engine.setRemix(speed(2.0 - i / 100.0, true));
        QCoreApplication::processEvents();
    }
    QTRY_VERIFY(!engine.isRemixing());
    QCOMPARE(engine.duration(), std::round(20.0 * kRate / 1.5) / kRate);
    QVERIFY2(sound.count() < 25, qPrintable(QString::number(sound.count())));
}

void TestPlayback::aLateRemixOfTheOldTrackIsDropped()
{
    NEEDS_FFMPEG();
    AudioEngine engine;
    open(engine, 40.0, 440);
    // Slow to make, and still being made when the other track is there.
    RemixSettings slow = speed(0.5, true);
    slow.pitch = 5.0;
    engine.setRemix(slow);
    engine.setRemix({});
    // Not 1000: ffmpeg takes a WAV of exactly that for an MPEG stream.
    open(engine, 2.0, 1010);
    QTRY_VERIFY(!engine.isRemixing());
    QCOMPARE(engine.duration(), 2.0);
    NEAR(pitchOf(engine.buffer()), 1010.0, 2.0);
    QVERIFY(engine.trackPath().contains(QStringLiteral("1010-2")));
}

void TestPlayback::aTrackIsNeverHeardUnderAnothersName()
{
    NEEDS_FFMPEG();
    AudioEngine engine;
    engine.setRemix(speed(0.5, true));
    // Chosen, and before its remix is ready another one is chosen instead.
    QStringList wrong;
    connect(&engine, &AudioEngine::trackChanged, this, [&] {
        const bool isShort = engine.trackPath().contains(QStringLiteral("1010-2"));
        if (isShort != (engine.duration() < 10.0))
            wrong << QStringLiteral("%1 is %2 s long").arg(engine.trackPath()).arg(engine.duration());
    });
    engine.importFile(QUrl::fromLocalFile(tone(600.0, 440)));
    QTRY_VERIFY(engine.isRemixing());
    engine.importFile(QUrl::fromLocalFile(tone(2.0, 1010)));
    QTRY_VERIFY_WITH_TIMEOUT(engine.trackPath().contains(QStringLiteral("1010-2")), 20000);
    QTRY_VERIFY_WITH_TIMEOUT(!engine.isRemixing(), 20000);
    QVERIFY2(wrong.isEmpty(), qPrintable(wrong.join(u'\n')));
}

void TestPlayback::aNewTrackIsRemixedToo()
{
    NEEDS_FFMPEG();
    AudioEngine engine;
    // Set before there is anything to do it to, as by a project opened on launch.
    engine.setRemix(speed(1.25));
    QVERIFY(!engine.isRemixing());
    QVector<double> lengths;
    connect(&engine, &AudioEngine::soundChanged, this, [&] { lengths << engine.duration(); });
    open(engine, 5.0);
    // From the start, and not the original first.
    QCOMPARE(lengths, QVector<double>{4.0});
    QCOMPARE(engine.position(), 0.0);
}

void TestPlayback::backToNeutralIsTheOriginal()
{
    NEEDS_FFMPEG();
    AudioEngine engine;
    open(engine, 3.0);
    const AudioBuffer original = engine.buffer();
    engine.setRemix(speed(1.25));
    engine.finishRemix();
    QVERIFY(engine.buffer().samples().constData() != original.samples().constData());
    engine.setRemix({});
    engine.finishRemix();
    QCOMPARE(engine.buffer().samples().constData(), original.samples().constData());
    QVERIFY(!engine.isRemixed());
}

void TestPlayback::finishingWaitsForTheLastChange()
{
    NEEDS_FFMPEG();
    AudioEngine engine;
    open(engine, 10.0);
    engine.setRemix(speed(1.25));
    engine.setRemix(speed(1.5));
    engine.setRemix(speed(2.0));
    engine.finishRemix();
    QCOMPARE(engine.duration(), 5.0);
    QVERIFY(!engine.isRemixing());
    // And nothing is left over to arrive afterwards.
    QSignalSpy sound(&engine, &AudioEngine::soundChanged);
    QTest::qWait(100);
    QCOMPARE(sound.count(), 0);
}

void TestPlayback::quittingDoesNotWaitForARemix()
{
    NEEDS_FFMPEG();
    auto engine = std::make_unique<AudioEngine>();
    open(*engine, 200.0);
    engine->setRemix(speed(0.3, true));
    QElapsedTimer clock;
    clock.start();
    engine.reset();
    // It would take seconds. What it is in the middle of is all there is to wait for.
    QVERIFY2(clock.elapsed() < 1500, qPrintable(QString::number(clock.elapsed())));
}

// ---------------------------------------------------------- with the rest of the editor

void TestPlayback::aProjectRemixesTheTrackThatIsOpen()
{
    NEEDS_FFMPEG();
    EditorContext editor;
    editor.project.newProject();
    open(editor.audioEngine, 5.0);

    editor.nodeGraph.audioNode()->setProperty("speed", 1.25);
    QTRY_COMPARE(editor.audioEngine.duration(), 4.0);
    const QUrl file = QUrl::fromLocalFile(m_dir.filePath(QStringLiteral("nightcore.krv")));
    QVERIFY(editor.project.save(file));

    // Moving a card is an edit too, and none of the sound's business.
    editor.nodeGraph.audioNode()->setProperty("graphX", 77.0);
    QVERIFY(!editor.audioEngine.isRemixing());

    editor.project.newProject();
    QTRY_COMPARE(editor.audioEngine.duration(), 5.0);
    QVERIFY(editor.project.load(file));
    QTRY_COMPARE(editor.audioEngine.duration(), 4.0);

    editor.nodeGraph.audioNode()->setProperty("speed", 2.0);
    QTest::qWait(1); // the turn ends, and with it the step
    QTRY_COMPARE(editor.audioEngine.duration(), 2.5);
    editor.history.undo();
    QTRY_COMPARE(editor.audioEngine.duration(), 4.0);
}

void TestPlayback::aRemixDoesNotRestartTheBars()
{
    EditorContext editor;
    editor.project.newProject();
    AudioNode *audio = editor.nodeGraph.audioNode();
    SpectrumEngine &spectrum = editor.spectrumEngine;

    QVector<float> tone(2 * kRate * 4);
    for (int i = 0; i < tone.size(); ++i)
        tone[i] = float(0.5 * std::sin(2 * M_PI * 200 * (i / 2) / kRate));
    const AudioBuffer sound(tone, kRate, 2);
    double time = 1.0;
    spectrum.setTimeSource([&time] { return time += 0.001; });
    spectrum.setBuffer(sound);
    spectrum.start();
    QTRY_VERIFY(audio->level() > 0.1);
    QTest::qWait(500); // until it has settled
    const double before = audio->level();

    // Never drops, though every one of these is another buffer.
    double lowest = 1.0;
    connect(&spectrum, &SpectrumEngine::frameApplied, this,
            [&] { lowest = std::min(lowest, double(audio->level())); });
    QSignalSpy frames(&spectrum, &SpectrumEngine::frameApplied);
    for (int i = 0; i < 10; ++i) {
        QVector<float> copy = tone;
        copy[0] = 0.01f * float(i);
        spectrum.replaceBuffer(AudioBuffer(copy, kRate, 2));
        QTest::qWait(20);
    }
    QTRY_VERIFY(frames.count() > 5);
    spectrum.stop();
    NEAR(lowest, before, 0.02);
}

QTEST_MAIN(TestPlayback)
#include "tst_playback.moc"
