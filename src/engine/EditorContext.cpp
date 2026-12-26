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

    QObject::connect(&audioEngine, &AudioEngine::trackChanged, &spectrumEngine,
                     [this] { spectrumEngine.setBuffer(audioEngine.buffer()); });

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
    ctx->setContextProperty(QStringLiteral("elementPictures"), &elementPictures);
    engine.addImageProvider(QStringLiteral("elements"), elementPictures.makeProvider());
    ctx->setContextProperty(QStringLiteral("exportController"), &exportController);
    ctx->setContextProperty(QStringLiteral("ffmpegAvailable"), ffmpeg::isAvailable());
    ctx->setContextProperty(QStringLiteral("ffmpegPath"), ffmpeg::ffmpegPath());
    ctx->setContextProperty(QStringLiteral("sessionWarning"), notice);

    exportController.setContext(&engine, &nodeGraph, &audioEngine, &spectrumEngine, &project);
}

} // namespace mv
