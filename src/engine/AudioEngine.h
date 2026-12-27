#pragma once

#include <AudioBuffer.h>
#include <AudioDecoder.h>
#include <RemixSettings.h>

#include <QAudioDevice>
#include <QAudioFormat>
#include <QAudioSink>
#include <QElapsedTimer>
#include <QIODevice>
#include <QMutex>
#include <QObject>
#include <QQmlEngine>
#include <QTimer>
#include <memory>

namespace mv {

class RemixRenderer;
struct RemixedSound;

/// Streams an in-memory AudioBuffer to QAudioSink and tracks a read cursor.
///
/// readData() is called by the sink, on whatever thread the platform likes, and everything else
/// from the GUI thread. The mutex is held for a copy of a few milliseconds of sound at most.
class PcmCursorDevice : public QIODevice
{
    Q_OBJECT

public:
    explicit PcmCursorDevice(QObject *parent = nullptr);

    void setBuffer(const AudioBuffer &buffer);

    /// Where the cursor was in the old buffer, and where that is in the new one.
    struct Swap
    {
        qint64 before = 0;
        qint64 after = 0;
    };
    /// Go on with another version of the same track, from the same moment in the music.
    /// `lengthRatio` is how much longer the new one is. Heard as a short fade.
    Swap replaceBuffer(const AudioBuffer &buffer, double lengthRatio);
    /// Let go of the version that was faded out, once it has been. Not done by readData():
    /// giving back a hundred megabytes takes a while, and there it would hold up the sound.
    void dropFaded();

    /// Read position in frames.
    qint64 cursorFrame() const;
    void setCursorFrame(qint64 frame);

    bool atEnd() const override;
    qint64 bytesAvailable() const override;
    /// A stream, not a file: keeps Qt from applying random-access buffering.
    bool isSequential() const override { return true; }

Q_SIGNALS:
    void playbackFinished();

protected:
    qint64 readData(char *data, qint64 maxSize) override;
    qint64 writeData(const char *data, qint64 maxSize) override;

private:
    static constexpr int kFadeFrames = 960; ///< 20 ms

    mutable QMutex m_mutex;
    AudioBuffer m_buffer;
    qint64 m_cursorFrame = 0;
    bool m_finishedEmitted = false;

    /// What was playing before replaceBuffer(), on its way out.
    AudioBuffer m_fading;
    qint64 m_fadingCursor = 0;
    int m_faded = kFadeFrames; ///< how much of the fade has been read
};

/// Owns the track and drives playback.
///
/// Decoding is delegated to mv::AudioDecoder (an ffmpeg subprocess on a worker
/// thread) and remixing to RemixRenderer; this class handles the sink, the transport and the
/// playhead.
///
/// There are two versions of the track: the one that was decoded, and the one that is heard.
/// Everybody outside gets the second. Every time is a time in it, too, so a faster track is a
/// shorter one here, and the playhead moves when the speed does, to stay in its place in the
/// song.
class AudioEngine : public QObject
{
    Q_OBJECT

    Q_PROPERTY(bool hasTrack READ hasTrack NOTIFY trackChanged)
    Q_PROPERTY(QString trackPath READ trackPath NOTIFY trackChanged)
    Q_PROPERTY(QString trackTitle READ trackTitle NOTIFY trackChanged)
    Q_PROPERTY(double duration READ duration NOTIFY soundChanged)
    /// How long the track is without the remix.
    Q_PROPERTY(double originalDuration READ originalDuration NOTIFY trackChanged)
    Q_PROPERTY(double position READ position NOTIFY positionChanged)
    Q_PROPERTY(bool playing READ isPlaying NOTIFY playingChanged)
    Q_PROPERTY(bool loading READ isLoading NOTIFY loadingChanged)
    Q_PROPERTY(double loadProgress READ loadProgress NOTIFY loadProgressChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)
    Q_PROPERTY(qreal volume READ volume WRITE setVolume NOTIFY volumeChanged)
    /// Downsampled waveform envelope for the timeline, interleaved as
    /// [min0, max0, min1, max1, ...] in the range -1..1.
    Q_PROPERTY(QList<qreal> waveform READ waveform NOTIFY soundChanged)
    /// Another version is being made, and what is heard is the one before.
    Q_PROPERTY(bool remixing READ isRemixing NOTIFY remixingChanged)

public:
    explicit AudioEngine(QObject *parent = nullptr);
    ~AudioEngine() override;

    Q_INVOKABLE void importFile(const QUrl &url);
    Q_INVOKABLE void play();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void togglePlay();
    Q_INVOKABLE void stop();
    /// Jump to `seconds`. Safe to call while playing or stopped.
    Q_INVOKABLE void seek(double seconds);

    /// What to do to the track, now and to every one imported after. Returns at once; the new
    /// sound takes over when it is ready.
    void setRemix(const RemixSettings &settings);
    /// Wait here until what is heard is what is set. For the export, which cannot start with
    /// one sound and go on with another.
    void finishRemix();
    bool isRemixing() const;
    /// Whether what is heard is anything other than the imported file.
    bool isRemixed() const { return !m_heard.isNeutral(); }
    /// How many times as fast as the imported file the sound is that is heard. Not what is set:
    /// a change is heard once it has been made.
    double speed() const { return m_heard.speed; }

    bool hasTrack() const { return !m_buffer.isEmpty(); }
    QString trackPath() const { return m_trackPath; }
    QString trackTitle() const;
    double duration() const { return m_buffer.duration(); }
    double originalDuration() const { return m_original.duration(); }
    double position() const;
    bool isPlaying() const;
    bool isLoading() const { return m_loading; }
    double loadProgress() const { return m_loadProgress; }
    QString lastError() const { return m_lastError; }
    qreal volume() const { return m_volume; }
    void setVolume(qreal v);
    const QList<qreal> &waveform() const { return m_waveform; }

    /// The track as it is heard, for the analysis and export paths.
    const AudioBuffer &buffer() const { return m_buffer; }

Q_SIGNALS:
    /// Another file.
    void trackChanged();
    /// The samples are others: a new remix, or another file.
    void soundChanged();
    void remixingChanged();
    void positionChanged();
    /// The playhead jumped rather than advanced; smoothing state should be dropped.
    void seeked();
    void playingChanged();
    void loadingChanged();
    void loadProgressChanged();
    void lastErrorChanged();
    void volumeChanged();
    void errorOccurred(const QString &message);

private:
    void onDecoded(const mv::AudioBuffer &buffer, const QString &filePath);
    void onDecodeFailed(const QString &message);
    /// Have the renderer make what is set, from the track that is there.
    void requestSound();
    void onRendered(const mv::RemixedSound &sound);
    /// Put another version of the same track in the place of the one that is heard.
    void takeOver(const RemixedSound &sound);
    void rebuildSink();
    void setLoading(bool loading);
    void setError(const QString &message);

    /// Build a sink from the validated format. False if there is no usable format.
    bool createSink();
    /// The frame the listener is actually hearing right now.
    qint64 audibleFrame() const;
    /// Tear the sink down and reposition the device at `frame`.
    void resetDeviceTo(qint64 frame);
    /// resetDeviceTo() plus a fresh sink started at `frame`.
    void startSinkAt(qint64 frame);

    /// How much audio the sink is allowed to queue. The platform default is around
    /// half a second, which makes seeks feel laggy and leaves a long stale tail.
    static constexpr qint64 kSinkBufferUSecs = 100'000;

    AudioDecoder *m_decoder;
    RemixRenderer *m_renderer;

    /// The newest track, as it was decoded, and its number. A remix carries the number of the
    /// track it is of: one that comes in late must not replace the next track.
    AudioBuffer m_original;
    QString m_originalPath;
    int m_originalTrack = 0;
    RemixSettings m_wanted;

    /// What is heard.
    AudioBuffer m_buffer;
    QString m_trackPath;
    int m_track = 0;
    RemixSettings m_heard;
    QList<qreal> m_waveform;

    std::unique_ptr<QAudioSink> m_sink;
    PcmCursorDevice *m_device;
    QTimer m_positionTimer;

    /// Validated once per track, then reused to build a sink per playback run.
    QAudioFormat m_format;
    QAudioDevice m_outputDevice;

    /// Authoritative playhead whenever the sink is not running. While it is, the
    /// playhead is m_startFrame plus however long m_playClock says we have been
    /// playing -- audio leaves the device in real time, so a wall clock tracks it
    /// far more steadily than the sink's own byte counters do.
    qint64 m_playheadFrame = 0;
    qint64 m_startFrame = 0;
    QElapsedTimer m_playClock;

    bool m_loading = false;
    double m_loadProgress = 0.0;
    QString m_lastError;
    qreal m_volume = 1.0;
};

} // namespace mv
