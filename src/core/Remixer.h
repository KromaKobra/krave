#pragma once

#include "AudioBuffer.h"
#include "RemixSettings.h"

#include <QThreadPool>

#include <atomic>
#include <functional>

namespace mv {

/// Makes the remixed track: speed and pitch, then the equalizer, then the limiter.
///
/// A whole new AudioBuffer every time and not an effect on the way to the speakers. The
/// analysis is a function of (buffer, time) -- see AudioBuffer -- and stays one: what plays,
/// what moves the bars and what is exported read the same finished samples.
///
/// It is quick because the track is cut into pieces and every core takes some. How long a
/// piece is does not depend on how many cores there are, so neither does the result.
///
/// One render() at a time. It blocks, so call it away from the GUI thread.
class Remixer
{
public:
    /// How many cores to use. 0 leaves two of them to playback and the editor.
    explicit Remixer(int threads = 0);

    /// `original` itself, sharing its memory, when there is nothing to do. Empty after
    /// cancel().
    AudioBuffer render(const AudioBuffer &original, const RemixSettings &settings);

    /// Give up, for good. From any thread; for quitting.
    void cancel() { m_cancelled = true; }

private:
    struct Stretched
    {
        AudioBuffer of;
        RemixSettings with;
        AudioBuffer sound;
    };

    AudioBuffer stretch(const AudioBuffer &original, const RemixSettings &settings, qint64 frames);
    void forEachPiece(int count, const std::function<void(int)> &work);

    QThreadPool m_pool;
    std::atomic<bool> m_cancelled{false};
    /// Stretching takes ten times as long as all the rest, so the last result is kept: with it,
    /// an equalizer band can be dragged as smoothly on a stretched track as on any other.
    Stretched m_stretched;
};

} // namespace mv
