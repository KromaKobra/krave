#pragma once

#include "AudioEngine.h"
#include "ElementPictures.h"
#include "ExportController.h"
#include "History.h"
#include "NodeClipboard.h"
#include "NodeGraph.h"
#include "Project.h"
#include "SpectrumEngine.h"
#include "SystemFonts.h"

#include <QString>

class QQmlEngine;

namespace mv {

/// The objects the editor's QML is written against, wired to each other.
///
/// One place, because two programs need exactly this: the app, and tst_ui, which
/// loads the real Main.qml to check that it loads. A test with its own copy of this
/// list would go on passing after the app stopped working.
///
/// Must outlive the engine it is installed into: QML binds to these, it does not
/// own them. Declaring it before the engine does that.
class EditorContext
{
public:
    EditorContext();

    /// Hand everything to QML as context properties. `notice` is what the strip under
    /// the title bar says at launch; empty on a normal one.
    void install(QQmlEngine &engine, const QString &notice = {});

    // Declaration order is destruction order reversed, and later ones point at
    // earlier ones.
    NodeGraph nodeGraph;
    AudioEngine audioEngine;
    SpectrumEngine spectrumEngine;
    Project project;
    History history{nodeGraph, project};
    NodeClipboard nodeClipboard{nodeGraph, project};
    ElementPictures elementPictures{&nodeGraph, &project};
    ExportController exportController;
    SystemFonts systemFonts;
};

} // namespace mv
