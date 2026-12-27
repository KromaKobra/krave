#include "Remixer.h"

#include "Equalizer.h"
#include "Limiter.h"
#include "PhaseMorph.h"
#include "Resampler.h"
#include "TimeStretch.h"

#include <QThread>
#include <QtConcurrent/QtConcurrentMap>

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

namespace mv {
namespace {

/// Pieces of the finished track. Short enough for every core to have some.
constexpr int kPieceSeconds = 10;

/// Pieces of a stretch are longer, since each of its joins is a compromise.
constexpr int kStretchPieceSeconds = 20;
/// How far a stretched piece goes on past where the next one begins, and the other way round.
/// In that second the one turns into the other.
constexpr double kOverlapSeconds = 0.5;
/// And past that: what the stretch needs to get going, and is not used.
constexpr double kMarginSeconds = 0.25;

/// Samples by channel, the way the stages want them.
struct Planes
{
    Planes(int channels, qint64 frames)
        : samples(channels * frames)
        , planes(channels)
    {
        for (int c = 0; c < channels; ++c)
            planes[c] = samples.data() + c * frames;
    }
    Planes(const Planes &) = delete;
    Planes &operator=(const Planes &) = delete;

    float *const *data() const { return planes.constData(); }

    QVector<float> samples;
    QVector<float *> planes;
};

/// One stretched piece, reaching past both of its ends.
struct Piece
{
    /// Its samples from output frame `frame` on.
    QVector<const float *> from(qint64 frame) const
    {
        QVector<const float *> planes;
        for (const float *plane : sound->planes)
            planes << plane + (frame - first);
        return planes;
    }

    qint64 first = 0; ///< the output frame its samples begin at
    std::unique_ptr<Planes> sound;
};

bool sameSamples(const AudioBuffer &a, const AudioBuffer &b)
{
    return a.samples().constData() == b.samples().constData() && a.sampleCount() == b.sampleCount();
}

} // namespace

Remixer::Remixer(int threads)
{
    m_pool.setMaxThreadCount(threads > 0 ? threads : std::max(1, QThread::idealThreadCount() - 2));
}

void Remixer::forEachPiece(int count, const std::function<void(int)> &work)
{
    QVector<int> pieces(count);
    for (int i = 0; i < count; ++i)
        pieces[i] = i;
    QtConcurrent::blockingMap(&m_pool, pieces, [&](int piece) {
        if (!m_cancelled)
            work(piece);
    });
}

AudioBuffer Remixer::render(const AudioBuffer &original, const RemixSettings &wanted)
{
    const RemixSettings settings = wanted.limited();
    if (original.isEmpty() || settings.isNeutral()) {
        m_stretched = {};
        return original;
    }

    const int channels = original.channels();
    const int rate = original.sampleRate();
    const qint64 frames
        = std::max<qint64>(1, std::llround(double(original.frameCount()) / settings.speed));

    AudioBuffer source = original;
    if (!settings.stretches()) {
        m_stretched = {};
    } else if (sameSamples(m_stretched.of, original) && m_stretched.with.sameSpeedAndPitch(settings)) {
        source = m_stretched.sound;
    } else {
        // Let go of the old one first: the new one is as large.
        m_stretched = {};
        source = stretch(original, settings, frames);
        if (m_cancelled)
            return {};
        m_stretched = {original, settings, source};
    }

    const double step = settings.stretches() ? 1.0 : settings.speed;
    const Resampler resampler(step);
    const Equalizer equalizer(settings.gains, rate);

    QVector<float> samples;
    samples.resizeForOverwrite(frames * channels);
    float *const out = samples.data();

    // Each piece starts early, because the equalizer and the limiter remember what came before,
    // and reads on a little, because the limiter looks ahead.
    const qint64 length = qint64(kPieceSeconds) * rate;
    const int leadIn = int((Equalizer::kSettleSeconds + Limiter::kSettleSeconds) * rate);
    const int lookAhead = Limiter::lookAhead(rate);
    forEachPiece(int((frames + length - 1) / length), [&](int piece) {
        const qint64 first = piece * length;
        const int count = int(std::min(length, frames - first));
        const int all = leadIn + count + lookAhead;
        const Planes sound(channels, all);
        resampler.read(source, double(first - leadIn) * step, all, sound.data());
        equalizer.process(sound.data(), all, channels);
        Limiter::process(sound.data(), all, channels, rate);
        for (int c = 0; c < channels; ++c) {
            const float *in = sound.planes.at(c) + leadIn;
            float *to = out + first * channels + c;
            for (int i = 0; i < count; ++i, to += channels)
                *to = in[i];
        }
    });

    return m_cancelled ? AudioBuffer() : AudioBuffer(std::move(samples), rate, channels);
}

/// The right pitch and the right length, by playing the track faster until the pitch is right
/// and then stretching it to the length. The stretch works on the frequencies it was handed and
/// moves none, which is what it is best at.
AudioBuffer Remixer::stretch(const AudioBuffer &original, const RemixSettings &settings, qint64 frames)
{
    const int channels = original.channels();
    const int rate = original.sampleRate();
    const double pitch = settings.pitchFactor();
    /// Frames of the faster track for each of the stretched one.
    const double ratio = settings.speed / pitch;
    const Resampler resampler(pitch);

    // All of one length, so that no core is left with a long one while the others are done.
    const qint64 usual = qint64(kStretchPieceSeconds) * rate;
    const int count = int(std::max<qint64>(1, (frames + usual / 2) / usual));
    const auto startOf = [&](int piece) { return frames * piece / count; };
    const qint64 overlap = qint64(kOverlapSeconds * rate);
    const qint64 reach = overlap + qint64(kMarginSeconds * rate);

    std::vector<Piece> pieces(static_cast<size_t>(count));
    forEachPiece(count, [&](int i) {
        Piece &piece = pieces[size_t(i)];
        piece.first = startOf(i) - reach;
        const qint64 last = startOf(i + 1) + reach;
        const qint64 from = std::llround(double(piece.first) * ratio);
        const int inFrames = int(std::max<qint64>(1, std::llround(double(last) * ratio) - from));
        const Planes in(channels, inFrames);
        resampler.read(original, double(from) * pitch, inFrames, in.data());
        piece.sound = std::make_unique<Planes>(channels, last - piece.first);
        timeStretch(in.data(), inFrames, piece.sound->data(), int(last - piece.first), channels, rate);
    });
    if (m_cancelled)
        return {};

    QVector<float> samples;
    samples.resizeForOverwrite(frames * channels);
    float *const out = samples.data();
    const auto write = [&](const float *const *in, qint64 frame, qint64 length) {
        for (int c = 0; c < channels; ++c) {
            float *to = out + frame * channels + c;
            for (qint64 k = 0; k < length; ++k, to += channels)
                *to = in[c][k];
        }
    };
    forEachPiece(count, [&](int i) {
        const Piece &piece = pieces[size_t(i)];
        qint64 frame = 0;
        if (i > 0) {
            frame = startOf(i) - overlap;
            const Planes joined(channels, 2 * overlap);
            PhaseMorph::run(pieces[size_t(i - 1)].from(frame).constData(),
                            piece.from(frame).constData(), joined.data(), int(2 * overlap), channels);
            write(joined.data(), frame, 2 * overlap);
            frame += 2 * overlap;
        }
        const qint64 end = i + 1 < count ? startOf(i + 1) - overlap : frames;
        write(piece.from(frame).constData(), frame, end - frame);
    });
    return m_cancelled ? AudioBuffer() : AudioBuffer(std::move(samples), rate, channels);
}

} // namespace mv
