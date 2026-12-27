#pragma once

#include <AudioBuffer.h>
#include <RemixSettings.h>
#include <Remixer.h>

#include <QFutureWatcher>
#include <QList>
#include <QObject>

#include <optional>

namespace mv {

/// One version of a track, ready to be heard.
struct RemixedSound
{
    int track = 0; ///< which one, by the number render() was given
    RemixSettings settings;
    AudioBuffer buffer;
    /// Its envelope for the timeline: [min0, max0, min1, max1, ...], -1 to 1.
    QList<qreal> waveform;
    QString error;
};

/// Makes the remixes, away from the GUI thread.
///
/// One at a time, and only the newest request waits. Somebody dragging a slider asks sixty
/// times a second, and gets as many of those as there is time for and always the last one.
/// What is being made is finished rather than thrown away: a drag would otherwise be heard
/// only once it was over.
///
/// It starts when the event loop comes round, not on the spot. A style sets eight settings one
/// after the other, and a version with the first of them alone is one nobody asked for.
class RemixRenderer : public QObject
{
    Q_OBJECT

public:
    explicit RemixRenderer(QObject *parent = nullptr);
    ~RemixRenderer() override;

    void render(int track, const AudioBuffer &original, const RemixSettings &settings);
    bool isBusy() const { return m_busy; }
    /// Wait here until the last request is made and rendered() has been emitted for it.
    void finish();

Q_SIGNALS:
    void rendered(const mv::RemixedSound &sound);
    void busyChanged();

private:
    struct Request
    {
        int track = 0;
        AudioBuffer original;
        RemixSettings settings;
    };

    void startNext();
    void deliver();

    static constexpr int kWaveformBuckets = 2000;

    Remixer m_remixer;
    QFutureWatcher<RemixedSound> m_watcher;
    std::optional<Request> m_next;
    bool m_busy = false;    ///< something has been asked for and not delivered
    bool m_running = false; ///< it is being made
};

} // namespace mv
