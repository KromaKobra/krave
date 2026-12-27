#pragma once

#include <AudioBuffer.h>
#include <DriveRunner.h>
#include <SpectrumAnalyzer.h>

#include <QElapsedTimer>
#include <QObject>
#include <QQmlEngine>
#include <QThread>
#include <QTimer>
#include <QVector>
#include <functional>
#include <optional>
#include <unordered_map>

namespace mv {

class NodeGraph;

/// One node's analysis request for a single frame.
struct AnalysisRequest
{
    int nodeId = 0;
    SpectrumParams params;
};

/// One node's analysis result for a single frame.
struct AnalysisResult
{
    int nodeId = 0;
    SpectrumFrame frame;
};

/// Runs spectrum analysis off the GUI thread.
///
/// Holds one SpectrumAnalyzer per node id, so each audio source keeps its own
/// smoothing envelope and its own band layout. Node ids are never reused within a
/// session, which is what makes that keying safe -- see NodeGraph::m_nextNodeId.
class SpectrumWorker : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;

    /// Analyze every request against the buffer at `timeSeconds`. Callable
    /// directly (export) or through a queued connection (preview).
    QVector<AnalysisResult> analyze(const AudioBuffer &buffer, double timeSeconds, double dt,
                                    const QVector<AnalysisRequest> &requests);

public Q_SLOTS:
    void setBuffer(const mv::AudioBuffer &buffer);
    void replaceBuffer(const mv::AudioBuffer &buffer);
    void requestAnalysis(double timeSeconds, double dt,
                         const QVector<mv::AnalysisRequest> &requests);
    void resetState();

Q_SIGNALS:
    /// `dt` comes back with the frame it was for, since the drives are smoothed on the
    /// GUI thread and have to move by the same time the bands did.
    void analysed(const QVector<mv::AnalysisResult> &results, double dt);

private:
    AudioBuffer m_buffer;
    // std::unordered_map rather than QHash: SpectrumAnalyzer owns a unique_ptr,
    // so it is movable but not copyable, and QHash requires copyable values.
    std::unordered_map<int, SpectrumAnalyzer> m_analyzers;
};

/// GUI-side controller: ticks at the preview frame rate, gathers each live audio
/// source's parameters, hands them to the worker, and writes results back into the
/// nodes.
///
/// Because the nodes themselves hold the band data, the preview canvas and the
/// offscreen export canvas can bind to the very same Node objects.
class SpectrumEngine : public QObject
{
    Q_OBJECT

    Q_PROPERTY(bool running READ isRunning NOTIFY runningChanged)

public:
    explicit SpectrumEngine(QObject *parent = nullptr);
    ~SpectrumEngine() override;

    void setGraph(NodeGraph *graph);
    /// `speed` is how many times as fast as the song the sound in it is, for the words, whose
    /// times are the song's.
    void setBuffer(const AudioBuffer &buffer, double speed = 1.0);
    /// Another version of the same track, heard from the same moment on. The bars go on from
    /// where they are: starting them over with every step of a slider would make them flicker.
    void replaceBuffer(const AudioBuffer &buffer, double speed = 1.0);

    /// Start/stop the live preview tick.
    void start();
    void stop();
    bool isRunning() const { return m_timer.isActive(); }

    /// Called each tick with the current playback position.
    void setTimeSource(std::function<double()> source) { m_timeSource = std::move(source); }

    /// Clear all smoothing envelopes, the drives' included, e.g. after a seek.
    void reset();

    /// Synchronous analysis for export, using a private analyzer set so it never
    /// disturbs the preview's smoothing state.
    void renderFrameSync(double timeSeconds, double dt);
    void resetExportState();

Q_SIGNALS:
    void runningChanged();
    /// Emitted after each frame's results have been applied to the nodes.
    void frameApplied();

private:
    QVector<AnalysisRequest> collectRequests() const;
    /// Hands the frame to the nodes. The drives go after it, once every source has this
    /// frame's volume.
    void applyResults(const QVector<AnalysisResult> &results);
    void advancePreviewDrives(double dt);
    /// Moves on to `seconds` into the track, heard at `speed`, whatever goes by the time and not
    /// by the sound: every wiggle, the words, and what floats in the air.
    void moveTo(double seconds, double speed);
    void resetPreviewDrives();
    void tick();

    NodeGraph *m_graph = nullptr;
    AudioBuffer m_buffer;
    double m_speed = 1.0;

    QThread m_thread;
    SpectrumWorker *m_worker;          ///< lives on m_thread (preview)
    SpectrumWorker m_exportWorker;     ///< used synchronously on the caller's thread
    DriveRunner m_previewDrives;
    DriveRunner m_exportDrives;

    QTimer m_timer;
    QElapsedTimer m_clock;
    qint64 m_lastTickNs = 0;
    bool m_inFlight = false;
    /// The frame in flight was asked for before a reset. There is never more than one.
    bool m_inFlightIsStale = false;
    /// The moment in the track that the frame in flight is of.
    double m_inFlightTime = 0.0;
    /// And how fast that was. The sound may be another by the time the frame is back.
    double m_inFlightSpeed = 1.0;
    /// The music had not moved on when the frame in flight was asked for.
    bool m_inFlightIsPaused = false;
    /// Since a reset the music has not moved, so the links are still on their way.
    bool m_settling = true;
    std::optional<double> m_lastTime;

    std::function<double()> m_timeSource;
};

} // namespace mv

Q_DECLARE_METATYPE(mv::AnalysisRequest)
Q_DECLARE_METATYPE(mv::AnalysisResult)
Q_DECLARE_METATYPE(QVector<mv::AnalysisRequest>)
Q_DECLARE_METATYPE(QVector<mv::AnalysisResult>)
