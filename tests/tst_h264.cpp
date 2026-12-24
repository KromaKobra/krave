#include "FfmpegLocator.h"
#include "H264Encoder.h"

#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>

using namespace mv;

/// Which H.264 encoder an export uses, on the ffmpegs people actually have. Each is a
/// shell script here, so every machine tests all of them and not only its own.
class TestH264 : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void cleanup();

    void usesTheEncoderThisFfmpegHas_data();
    void usesTheEncoderThisFfmpegHas();
    void qualityReachesTheEncoder();
    void theRealFfmpegWritesAVideo();

private:
    void installFfmpeg(const QString &script);
    QTemporaryDir m_dir;
};

void TestH264::installFfmpeg(const QString &script)
{
#ifdef Q_OS_WIN
    QSKIP("the stand-in ffmpegs are shell scripts");
#endif
    const QString path = m_dir.filePath(QStringLiteral("ffmpeg"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write("#!/bin/sh\n" + script.toUtf8() + '\n');
    file.close();
    QVERIFY(file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
    qputenv("MV_FFMPEG", path.toUtf8());
    ffmpeg::resetCache();
}

void TestH264::cleanup()
{
    qunsetenv("MV_FFMPEG");
    ffmpeg::resetCache();
}

void TestH264::usesTheEncoderThisFfmpegHas_data()
{
    QTest::addColumn<QString>("script");
    QTest::addColumn<QString>("encoder");

    QTest::newRow("both, as on Arch")
        << QStringLiteral("cat >/dev/null; exit 0") << QStringLiteral("libx264");
    QTest::newRow("only openh264, as on Fedora")
        << QStringLiteral("cat >/dev/null; case \"$*\" in *libopenh264*) exit 0;; esac; exit 8")
        << QStringLiteral("libopenh264");
    // It quits at once, with the frame still in the pipe.
    QTest::newRow("neither") << QStringLiteral("exit 8") << QString();
}

void TestH264::usesTheEncoderThisFfmpegHas()
{
    QFETCH(QString, script);
    QFETCH(QString, encoder);
    installFfmpeg(script);

    const QStringList arguments = ffmpeg::h264Arguments(18, QSize(1920, 1080));
    QCOMPARE(arguments.isEmpty(), encoder.isEmpty());
    if (!encoder.isEmpty())
        QCOMPARE(arguments.mid(0, 2), QStringList({QStringLiteral("-c:v"), encoder}));
}

/// Each encoder has its own word for it, and one that is not understood is ignored
/// rather than refused: the export would work and look nothing like what was asked for.
void TestH264::qualityReachesTheEncoder()
{
    installFfmpeg(QStringLiteral("cat >/dev/null; exit 0"));
    QStringList x264 = ffmpeg::h264Arguments(23, QSize(64, 64));
    QCOMPARE(x264.value(x264.indexOf(QStringLiteral("-crf")) + 1), QStringLiteral("23"));

    installFfmpeg(QStringLiteral(
        "cat >/dev/null; case \"$*\" in *libopenh264*) exit 0;; esac; exit 8"));
    QStringList openh264 = ffmpeg::h264Arguments(23, QSize(64, 64));
    QCOMPARE(openh264.value(openh264.indexOf(QStringLiteral("-qmin")) + 1), QStringLiteral("23"));
    QCOMPARE(openh264.value(openh264.indexOf(QStringLiteral("-qmax")) + 1), QStringLiteral("23"));
}

void TestH264::theRealFfmpegWritesAVideo()
{
    if (!ffmpeg::isAvailable())
        QSKIP("no ffmpeg on this machine");
    const QSize size(320, 180);
    const QStringList arguments = ffmpeg::h264Arguments(18, size);
    if (arguments.isEmpty())
        QSKIP("this ffmpeg has no H.264 encoder that works");

    // Two frames of grain, so that the quality has something to act on. Not of full
    // noise: libopenh264 gives up on a frame that does not compress at all.
    QByteArray frames(size.width() * size.height() * 4 * 2, Qt::Uninitialized);
    quint32 seed = 1;
    for (char &byte : frames)
        byte = char(96 + ((seed = seed * 1664525u + 1013904223u) >> 26));

    const auto encodedSize = [&](int quality) {
        const QString output = m_dir.filePath(QStringLiteral("q%1.mp4").arg(quality));
        QProcess process;
        process.start(ffmpeg::ffmpegPath(),
                      QStringList{QStringLiteral("-y"), QStringLiteral("-loglevel"),
                                  QStringLiteral("error"), QStringLiteral("-f"),
                                  QStringLiteral("rawvideo"), QStringLiteral("-pixel_format"),
                                  QStringLiteral("rgba"), QStringLiteral("-video_size"),
                                  QStringLiteral("320x180"), QStringLiteral("-i"),
                                  QStringLiteral("-")}
                          + ffmpeg::h264Arguments(quality, size) + QStringList{output});
        process.write(frames);
        process.closeWriteChannel();
        process.waitForFinished();
        return process.exitCode() == 0 ? QFile(output).size() : qint64(0);
    };
    const qint64 fine = encodedSize(18);
    const qint64 coarse = encodedSize(40);
    QVERIFY2(coarse > 500, qPrintable(QString::number(coarse)));
    QVERIFY2(fine > 2 * coarse, qPrintable(QStringLiteral("%1 and %2").arg(fine).arg(coarse)));
}

QTEST_GUILESS_MAIN(TestH264)
#include "tst_h264.moc"
