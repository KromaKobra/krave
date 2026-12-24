#include "H264Encoder.h"

#include "FfmpegLocator.h"

#include <QProcess>

namespace mv::ffmpeg {
namespace {

/// Whether `arguments` really encode, found by encoding one black frame.
///
/// Asking `ffmpeg -encoders` would be cheaper and wrong: it lists what was compiled in,
/// and Fedora's lists libopenh264 even where the library behind it is the empty stand-in
/// that satisfies the dependency. At the size of the export, because an encoder can also
/// have a largest frame (libopenh264's is about 4K).
bool encodes(const QStringList &arguments, const QSize &size)
{
    QProcess process;
    process.start(ffmpegPath(),
                  QStringList{QStringLiteral("-hide_banner"), QStringLiteral("-loglevel"),
                              QStringLiteral("quiet"), QStringLiteral("-f"),
                              QStringLiteral("rawvideo"), QStringLiteral("-pixel_format"),
                              QStringLiteral("rgba"), QStringLiteral("-video_size"),
                              QStringLiteral("%1x%2").arg(size.width()).arg(size.height()),
                              QStringLiteral("-i"), QStringLiteral("-")}
                      + arguments
                      + QStringList{QStringLiteral("-f"), QStringLiteral("null"),
                                    QStringLiteral("-")});
    if (!process.waitForStarted())
        return false;
    process.write(QByteArray(qsizetype(size.width()) * size.height() * 4, '\0'));
    process.closeWriteChannel();

    // Its return value is no use: it is also false for a process that has already ended,
    // which one that refuses its arguments may well have.
    process.waitForFinished(15000);
    if (process.state() != QProcess::NotRunning) {
        process.kill();
        process.waitForFinished(2000);
        return false;
    }
    return process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
}

} // namespace

QStringList h264Arguments(int quality, const QSize &size)
{
    const QString q = QString::number(quality);
    // yuv420p rather than the default yuv444p: some players and most hardware decoders
    // will not touch 4:4:4 H.264.
    const QStringList pixels{QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p")};

    const QStringList x264 = QStringList{QStringLiteral("-c:v"), QStringLiteral("libx264"),
                                         QStringLiteral("-preset"), QStringLiteral("medium"),
                                         QStringLiteral("-crf"), q}
        + pixels;
    if (encodes(x264, size))
        return x264;

    // It has no -crf, and ignores the option rather than refusing it. Pinning the
    // quantizer is the nearest thing, on the same scale -- except that it takes anything
    // finer than 12 to be 12.
    const QStringList openh264 =
        QStringList{QStringLiteral("-c:v"), QStringLiteral("libopenh264"),
                    QStringLiteral("-profile:v"), QStringLiteral("high"),
                    QStringLiteral("-rc_mode"), QStringLiteral("quality"),
                    QStringLiteral("-qmin"), q, QStringLiteral("-qmax"), q}
        + pixels;
    if (encodes(openh264, size))
        return openh264;

    return {};
}

} // namespace mv::ffmpeg
