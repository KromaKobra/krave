#include "EditorContext.h"

#include <FfmpegLocator.h>

#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickImageProvider>

namespace mv {

EditorContext::EditorContext()
{
    project.setGraph(&nodeGraph);
    spectrumEngine.setGraph(&nodeGraph);
    spectrumEngine.setTimeSource([this] { return audioEngine.position(); });

    // A new remix is the same music, and the bars carry on. A new track is not.
    QObject::connect(&audioEngine, &AudioEngine::soundChanged, &spectrumEngine,
                     [this] { spectrumEngine.replaceBuffer(audioEngine.buffer(), audioEngine.speed()); });
    QObject::connect(&audioEngine, &AudioEngine::trackChanged, &spectrumEngine,
                     [this] { spectrumEngine.setBuffer(audioEngine.buffer(), audioEngine.speed()); });

    // What is done to the track is set on the Audio node. graphChanged comes for every edit
    // there is, a load and an undo included; the engine sees for itself when nothing changed
    // that it can hear.
    QObject::connect(&nodeGraph, &NodeGraph::graphChanged, &audioEngine, [this] {
        if (const AudioNode *track = nodeGraph.audioNode())
            audioEngine.setRemix(track->remix());
    });

    // A jump is not a continuation: drop the smoothing envelopes so the old
    // position's spectrum does not bleed into the new one.
    QObject::connect(&audioEngine, &AudioEngine::seeked,
                     &spectrumEngine, &SpectrumEngine::reset);

    // Same argument across a document change. Analyzers are keyed by node id, and
    // a freshly loaded file restarts those ids from the file's own numbering -- so
    // without this, node 3 of the new project inherits node 3 of the old one's
    // smoothing state for a frame.
    QObject::connect(&project, &Project::loaded,
                     &spectrumEngine, &SpectrumEngine::reset);
}

void EditorContext::install(QQmlEngine &engine, const QString &notice)
{
    QQmlContext *ctx = engine.rootContext();
    ctx->setContextProperty(QStringLiteral("audioEngine"), &audioEngine);
    ctx->setContextProperty(QStringLiteral("nodeGraph"), &nodeGraph);
    ctx->setContextProperty(QStringLiteral("spectrumEngine"), &spectrumEngine);
    ctx->setContextProperty(QStringLiteral("project"), &project);
    ctx->setContextProperty(QStringLiteral("history"), &history);
    ctx->setContextProperty(QStringLiteral("nodeClipboard"), &nodeClipboard);
    ctx->setContextProperty(QStringLiteral("elementPictures"), &elementPictures);
    engine.addImageProvider(QStringLiteral("elements"), elementPictures.makeProvider());
    ctx->setContextProperty(QStringLiteral("exportController"), &exportController);
    ctx->setContextProperty(QStringLiteral("systemFonts"), &systemFonts);
    ctx->setContextProperty(QStringLiteral("ffmpegAvailable"), ffmpeg::isAvailable());
    ctx->setContextProperty(QStringLiteral("ffmpegPath"), ffmpeg::ffmpegPath());
    ctx->setContextProperty(QStringLiteral("sessionWarning"), notice);

    exportController.setContext(&engine, &nodeGraph, &audioEngine, &spectrumEngine, &project);
}

} // namespace mv
