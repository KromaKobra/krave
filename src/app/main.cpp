#include "EditorContext.h"
#include "Session.h"

#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QStringList>
#include <QUrl>

#ifdef KRAVE_BUNDLE
#include <QDBusConnection>
#include <QDBusMessage>

namespace {

/// Whether the desktop will show its file dialogs for other programs, which is the job of
/// its "portal". GNOME and KDE both have one; a bare window manager may not.
bool desktopLendsFileDialogs()
{
    QDBusMessage question = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.portal.Desktop"),
        QStringLiteral("/org/freedesktop/portal/desktop"),
        QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Get"));
    question << QStringLiteral("org.freedesktop.portal.FileChooser")
             << QStringLiteral("version");
    constexpr int kTimeoutMs = 5000;
    return QDBusConnection::sessionBus().call(question, QDBus::Block, kTimeoutMs).type()
        == QDBusMessage::ReplyMessage;
}

} // namespace
#endif

int main(int argc, char *argv[])
{
#ifdef KRAVE_BUNDLE
    // The AppImage and the tar bring their own Qt, which cannot load the plugin that gives
    // the distribution's Qt the desktop's file dialogs. The portal is the way that is left.
    // Unset again below, so that no program Krave starts inherits it.
    qputenv("QT_QPA_PLATFORMTHEME", "xdgdesktopportal");
#endif

    QGuiApplication app(argc, argv);

#ifdef KRAVE_BUNDLE
    qunsetenv("QT_QPA_PLATFORMTHEME");
    // With no portal, Qt 6.12 reports every file dialog as cancelled without showing one.
    // This makes it draw its own instead.
    if (!desktopLendsFileDialogs())
        QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
#endif

    QGuiApplication::setApplicationName(QStringLiteral("Krave"));
    QGuiApplication::setOrganizationName(QStringLiteral("kroma"));
    QGuiApplication::setApplicationVersion(QStringLiteral(MV_VERSION));

    // Two ways to the same icon, because neither reaches every desktop. The first names
    // packaging/linux/krave.desktop, which a Wayland desktop looks the icon up from; it
    // only helps once Krave is in the launcher. The second is the picture itself, for X11,
    // Windows, KDE, and a copy that is just run.
    QGuiApplication::setDesktopFileName(QStringLiteral("krave"));
    QIcon icon;
    icon.addFile(QStringLiteral(":/qt/qml/krave/assets/logo-64.png"));
    icon.addFile(QStringLiteral(":/qt/qml/krave/assets/logo-512.png"));
    QGuiApplication::setWindowIcon(icon);

    QQuickStyle::setStyle(QStringLiteral("Basic"));

    // The backend objects are owned here and handed to QML as context properties.
    // QML stays declarative: it binds to these, it does not construct them.
    mv::EditorContext editor;
    mv::AudioEngine &audioEngine = editor.audioEngine;
    mv::Project &project = editor.project;

    // --------------------------------------------------------------- session
    //
    // Constructed after setApplicationName/setOrganizationName above, which are
    // what Session::defaultPath() resolves the config directory from.
    mv::Session session;
    session.load();

    // Snapshot before anything starts emitting. newProject() below clears the
    // project path, and the save hooks -- which is exactly why they are not
    // connected yet -- would write that empty value straight over what we came
    // here to restore.
    const QString lastProject = session.lastProject();
    const QString lastAudio = session.lastAudio();
    audioEngine.setVolume(session.volume());

    project.newProject();

    // Restore only what is still on disk. The existence check keeps a deleted file
    // from reaching the decoder and raising the modal error dialog on every single
    // launch; a missing file is a quiet notice instead.
    QStringList sessionWarnings;
    if (!lastProject.isEmpty()) {
        if (!QFileInfo::exists(lastProject)) {
            sessionWarnings << QObject::tr("Couldn't reopen %1 — the file has moved or been "
                                           "deleted.")
                                   .arg(QFileInfo(lastProject).fileName());
        } else if (!project.load(QUrl::fromLocalFile(lastProject))) {
            // Wrong format, bad JSON: load() has already phrased it better than
            // anything this could say.
            sessionWarnings << project.lastError();
        }
    }
    if (!lastAudio.isEmpty()) {
        if (QFileInfo::exists(lastAudio)) {
            audioEngine.importFile(QUrl::fromLocalFile(lastAudio));
        } else {
            sessionWarnings << QObject::tr("Couldn't reload %1 — the file has moved or been "
                                           "deleted.")
                                   .arg(QFileInfo(lastAudio).fileName());
        }
    }

    // Connected only now, once the restore above has read everything it needs.
    QObject::connect(&project, &mv::Project::filePathChanged, &session,
                     [&] { session.setLastProject(project.filePath()); });
    QObject::connect(&audioEngine, &mv::AudioEngine::trackChanged, &session,
                     [&] { session.setLastAudio(audioEngine.trackPath()); });
    QObject::connect(&audioEngine, &mv::AudioEngine::volumeChanged, &session,
                     [&] { session.setVolume(audioEngine.volume()); });
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &session,
                     [&] { session.flush(); });

    QQmlApplicationEngine engine;
    editor.install(engine, sessionWarnings.join(QStringLiteral(" ")));

    // The analysis tick runs continuously rather than only during playback, so a
    // paused track still shows the spectrum at the playhead while it is edited.
    editor.spectrumEngine.start();

    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(-1); }, Qt::QueuedConnection);

    engine.loadFromModule("krave", "Main");
    if (engine.rootObjects().isEmpty())
        return -1;

    return app.exec();
}
