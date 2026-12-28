#include "SpectrumEngine.h"
#include "NodeGraph.h"

#include <QMetaObject>
#include <utility>

namespace mv {

// ------------------------------------------------------------- SpectrumWorker

QVector<AnalysisResult> SpectrumWorker::analyze(const AudioBuffer &buffer, double timeSeconds,
                                                double dt,
                                                const QVector<AnalysisRequest> &requests)
{
    QVector<AnalysisResult> results;
    results.reserve(requests.size());

    for (const AnalysisRequest &req : requests) {
        SpectrumAnalyzer &analyzer = m_analyzers[req.nodeId];
        analyzer.setParams(req.params);

        AnalysisResult r;
        r.nodeId = req.nodeId;
        r.frame = analyzer.analyze(buffer, timeSeconds, dt);
        results.append(r);
    }

    // Drop analyzers for nodes that no longer exist, so a long editing session
    // does not accumulate state for deleted nodes. Load-bearing now that ids are
    // never reused: without it a deleted node's envelope would linger forever.
    if (m_analyzers.size() > size_t(requests.size())) {
        QSet<int> live;
        live.reserve(requests.size());
        for (const AnalysisRequest &req : requests)
            live.insert(req.nodeId);
        for (auto it = m_analyzers.begin(); it != m_analyzers.end();)
            it = live.contains(it->first) ? std::next(it) : m_analyzers.erase(it);
    }

    return results;
}

void SpectrumWorker::setBuffer(const mv::AudioBuffer &buffer)
{
    m_buffer = buffer;
    // Not only reset: an analyzer holds on to the track it has measured, and an export's is
    // not asked for anything again until the next one.
    m_analyzers.clear();
}

void SpectrumWorker::replaceBuffer(const mv::AudioBuffer &buffer)
{
    m_buffer = buffer;
}

void SpectrumWorker::requestAnalysis(double timeSeconds, double dt,
                                     const QVector<mv::AnalysisRequest> &requests)
{
    Q_EMIT analysed(analyze(m_buffer, timeSeconds, dt, requests), dt);
}

void SpectrumWorker::resetState()
{
    for (auto &entry : m_analyzers)
        entry.second.reset();
}

// ------------------------------------------------------------- SpectrumEngine

SpectrumEngine::SpectrumEngine(QObject *parent)
    : QObject(parent)
    , m_worker(new SpectrumWorker)
{
    qRegisterMetaType<mv::AudioBuffer>("mv::AudioBuffer");
    qRegisterMetaType<QVector<mv::AnalysisRequest>>("QVector<mv::AnalysisRequest>");
    qRegisterMetaType<QVector<mv::AnalysisResult>>("QVector<mv::AnalysisResult>");

    m_worker->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_worker, &QObject::deleteLater);
    connect(m_worker, &SpectrumWorker::analysed, this,
            [this](const QVector<AnalysisResult> &r, double dt) {
        m_inFlight = false;
        applyResults(r);
        advancePreviewDrives(dt);
        // The time the frame is of, not the time now, which is a little later: the bars and
        // the motion then belong to the same moment, as they do in an export.
        moveTo(m_inFlightTime, m_inFlightSpeed);
        Q_EMIT frameApplied();
    });
    m_thread.start();

    m_timer.setInterval(16); // ~60 Hz preview
    connect(&m_timer, &QTimer::timeout, this, &SpectrumEngine::tick);
    m_clock.start();
}

SpectrumEngine::~SpectrumEngine()
{
    m_thread.quit();
    m_thread.wait();
}

void SpectrumEngine::setGraph(NodeGraph *graph)
{
    m_graph = graph;
}

void SpectrumEngine::setBuffer(const AudioBuffer &buffer, double speed)
{
    m_buffer = buffer;
    m_speed = speed;
    QMetaObject::invokeMethod(m_worker, "setBuffer", Qt::QueuedConnection,
                              Q_ARG(mv::AudioBuffer, buffer));
    m_exportWorker.setBuffer(buffer);
    resetPreviewDrives();
}

void SpectrumEngine::replaceBuffer(const AudioBuffer &buffer, double speed)
{
    m_buffer = buffer;
    m_speed = speed;
    QMetaObject::invokeMethod(m_worker, "replaceBuffer", Qt::QueuedConnection,
                              Q_ARG(mv::AudioBuffer, buffer));
    m_exportWorker.setBuffer(buffer);
    // With the music paused the links hold, and the sound they hold on to is gone. As after a
    // seek, let them run until they have arrived at the new one.
    m_settling = true;
    m_lastTime.reset();
}

void SpectrumEngine::start()
{
    if (m_timer.isActive())
        return;
    m_lastTickNs = m_clock.nsecsElapsed();
    m_timer.start();
    Q_EMIT runningChanged();
}

void SpectrumEngine::stop()
{
    if (!m_timer.isActive())
        return;
    m_timer.stop();
    Q_EMIT runningChanged();
}

void SpectrumEngine::reset()
{
    QMetaObject::invokeMethod(m_worker, "resetState", Qt::QueuedConnection);
    resetPreviewDrives();
}

void SpectrumEngine::resetPreviewDrives()
{
    m_previewDrives.reset();
    m_inFlightIsStale = m_inFlight;
    m_settling = true;
    m_lastTime.reset();
}

void SpectrumEngine::advancePreviewDrives(double dt)
{
    if (!m_graph)
        return;

    // The worker takes its reset in turn, after any frame it is already on. Out here that
    // frame is still to come, and one loud frame from the old position is enough to start a
    // link with a long fall all over again. So it is shown, and nothing is kept of it.
    //
    // Shown, not skipped: a drag along the timeline seeks on every mouse move, and then
    // there may be no frame that is not stale until it is over.
    if (std::exchange(m_inFlightIsStale, false))
        DriveRunner().advance(*m_graph, dt);
    else if (m_inFlightIsPaused)
        m_previewDrives.hold(*m_graph);
    else
        m_previewDrives.advance(*m_graph, dt);
}

void SpectrumEngine::moveTo(double seconds, double speed)
{
    if (!m_graph)
        return;
    const auto nodes = m_graph->nodes();
    for (Node *node : nodes) {
        if (auto *placed = qobject_cast<PlacedNode *>(node))
            placed->wiggleTo(seconds);
        if (auto *text = qobject_cast<TextNode *>(node))
            text->effectsTo(seconds);
        if (auto *lyrics = qobject_cast<LyricsNode *>(node))
            lyrics->showAt(seconds, speed);
        if (auto *particles = qobject_cast<ParticlesNode *>(node))
            particles->driftTo(seconds);
    }
}

void SpectrumEngine::resetExportState()
{
    m_exportWorker.resetState();
    m_exportDrives.reset();
}

QVector<AnalysisRequest> SpectrumEngine::collectRequests() const
{
    QVector<AnalysisRequest> requests;
    if (!m_graph)
        return requests;

    // Every source whose audioRoot() resolves: the AudioNode plus the separators
    // actually plugged into something. A separator wired to nothing has no samples
    // to analyse, so it costs nothing.
    //
    // Sources feeding an UNRENDERED spectrum are deliberately NOT pruned. Doing so
    // would couple the audio scheduler to the render list and buy a "my bars froze
    // while I was rewiring" bug class for no measurable saving.
    for (AudioSourceNode *source : m_graph->liveAudioSources()) {
        AnalysisRequest req;
        req.nodeId = source->nodeId();
        req.params = source->analysisParams();
        requests.append(req);
    }
    return requests;
}

void SpectrumEngine::applyResults(const QVector<AnalysisResult> &results)
{
    if (!m_graph)
        return;

    const QVector<AudioSourceNode *> sources = m_graph->liveAudioSources();
    for (const AnalysisResult &r : results) {
        for (AudioSourceNode *source : sources) {
            if (source->nodeId() == r.nodeId) {
                source->applyFrame(r.frame);
                break;
            }
        }
    }

    // Fan each source's output out along its audio edges. Doing it here rather
    // than analysing per spectrum node means the FFT cost scales with the number
    // of sources, not with the number of things drawing them.
    //
    // An unconnected spectrum draws NOTHING. Before the graph it fell back to the
    // first provider in the stack, which was the only thing that made the hidden
    // providerId appear to work; now that wiring is explicit and visible on screen,
    // that fallback would be guessing. Honest beats magical.
    for (SpectrumNode *spectrum : m_graph->spectrumNodes()) {
        auto *source = qobject_cast<AudioSourceNode *>(spectrum->input(QStringLiteral("audio")));
        if (source)
            spectrum->takeFrame(source->frame());
        else
            spectrum->clearFrame();
    }
}

void SpectrumEngine::tick()
{
    // Skip a tick rather than queueing up work the worker cannot keep up with.
    //
    // Before the clock is read, so that the time skipped is part of the next frame's dt.
    // Read first, it was lost, and everything smoothed ran slow for as long as the worker
    // was behind -- which an export never is, so the two would not match. No test pins the
    // order: it takes a worker that stalls.
    if (m_inFlight)
        return;

    const qint64 nowNs = m_clock.nsecsElapsed();
    const double dt = double(nowNs - m_lastTickNs) / 1e9;
    m_lastTickNs = nowNs;

    const QVector<AnalysisRequest> requests = collectRequests();
    if (requests.isEmpty())
        return;

    const double time = m_timeSource ? m_timeSource() : 0.0;

    // Paused is when the music stands still where it got to by playing. After a jump to
    // somewhere it also stands still, but there the links have yet to arrive.
    const bool moved = m_lastTime && *m_lastTime != time;
    if (moved)
        m_settling = false;
    m_inFlightIsPaused = !moved && !m_settling;
    m_lastTime = time;
    m_inFlightTime = time;
    m_inFlightSpeed = m_speed;

    m_inFlight = true;
    QMetaObject::invokeMethod(m_worker, "requestAnalysis", Qt::QueuedConnection,
                              Q_ARG(double, time), Q_ARG(double, qBound(0.0, dt, 0.25)),
                              Q_ARG(QVector<mv::AnalysisRequest>, requests));
}

void SpectrumEngine::renderFrameSync(double timeSeconds, double dt)
{
    if (!m_graph)
        return;
    applyResults(m_exportWorker.analyze(m_buffer, timeSeconds, dt, collectRequests()));
    m_exportDrives.advance(*m_graph, dt);
    moveTo(timeSeconds, m_speed);
}

} // namespace mv
