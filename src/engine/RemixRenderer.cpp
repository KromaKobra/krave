#include "RemixRenderer.h"

#include <QTimer>
#include <QtConcurrent/QtConcurrentRun>

#include <new>
#include <utility>

namespace mv {

RemixRenderer::RemixRenderer(QObject *parent)
    : QObject(parent)
{
    connect(&m_watcher, &QFutureWatcher<RemixedSound>::finished, this, &RemixRenderer::deliver);
}

RemixRenderer::~RemixRenderer()
{
    m_next.reset();
    m_remixer.cancel();
    m_watcher.waitForFinished();
}

void RemixRenderer::render(int track, const AudioBuffer &original, const RemixSettings &settings)
{
    m_next = Request{track, original, settings.limited()};
    if (m_busy)
        return;
    m_busy = true;
    QTimer::singleShot(0, this, &RemixRenderer::startNext);
    Q_EMIT busyChanged();
}

void RemixRenderer::startNext()
{
    // finish() may have been here before the timer was.
    if (m_running || !m_next)
        return;
    m_running = true;
    m_watcher.setFuture(QtConcurrent::run([this, request = *std::exchange(m_next, std::nullopt)] {
        RemixedSound sound;
        sound.track = request.track;
        sound.settings = request.settings;
        try {
            sound.buffer = m_remixer.render(request.original, request.settings);
            QVector<float> mins, maxs;
            sound.buffer.computePeaks(kWaveformBuckets, mins, maxs);
            sound.waveform.reserve(mins.size() * 2);
            for (int i = 0; i < mins.size(); ++i)
                sound.waveform << qreal(mins.at(i)) << qreal(maxs.at(i));
        } catch (const std::bad_alloc &) {
            // An hour at a quarter of the speed is more than five gigabytes.
            sound.buffer = {};
            sound.error = tr("There is not enough memory for a remix of this length.");
        }
        return sound;
    }));
}

void RemixRenderer::deliver()
{
    // finish() has had this one already, and only its notice was still under way.
    if (!m_running || !m_watcher.isFinished())
        return;
    const RemixedSound sound = m_watcher.result();
    m_running = false;
    startNext();
    m_busy = m_running;

    Q_EMIT rendered(sound);
    if (!m_busy)
        Q_EMIT busyChanged();
}

void RemixRenderer::finish()
{
    while (m_busy) {
        startNext();
        m_watcher.waitForFinished();
        deliver();
    }
}

} // namespace mv
