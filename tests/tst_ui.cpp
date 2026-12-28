#include "EditorContext.h"
#include "NodePorts.h"
#include "Snapshot.h"

#include <FfmpegLocator.h>
#include <H264Encoder.h>

#include <QClipboard>
#include <QDataStream>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QKeySequence>
#include <QMetaProperty>
#include <QMimeData>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlListReference>
#include <QQuickImageProvider>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSet>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <cmath>
#include <memory>

using namespace mv;

namespace {

/// Everything Qt logged that came from QML, since the last take().
///
/// A QML mistake is not a build error and rarely a crash: a mistyped property is one
/// line on stderr and a control that quietly does nothing. So the rule in this file is
/// that ANY such line fails the test that caused it.
QStringList qmlMessages;
QtMessageHandler previousHandler = nullptr;

void collect(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    // ".qml" catches the engine's own reports, "Quilt" the kit's (a glyph it cannot
    // draw, a theme that is not set).
    if (type != QtDebugMsg && type != QtInfoMsg
        && (message.contains(QLatin1String(".qml")) || message.startsWith(QLatin1String("Quilt")))) {
        qmlMessages << message;
    }
    previousHandler(type, context, message);
}

QStringList takeMessages()
{
    return std::exchange(qmlMessages, {});
}

/// The QML type an object was declared as: "NumberRow" for "NumberRow_QMLTYPE_31".
QString qmlType(const QObject *object)
{
    return QString::fromLatin1(object->metaObject()->className()).section(QLatin1String("_QML"), 0, 0);
}

/// Every item of `type` under `item`, whatever its window. Visual children and not
/// QObject ones: a delegate and a panel's contents have no QObject parent up there.
void collectItems(QQuickItem *item, const QString &type, QList<QQuickItem *> &found)
{
    if (qmlType(item) == type)
        found << item;
    const auto children = item->childItems();
    for (QQuickItem *child : children)
        collectItems(child, type, found);
}

QList<QQuickItem *> itemsOf(QQuickItem *root, const QString &type)
{
    QList<QQuickItem *> found;
    if (root)
        collectItems(root, type, found);
    return found;
}

/// The rows of the inspector on show: every item that edits one named property.
QList<QQuickItem *> rowsIn(QQuickItem *inspector)
{
    QList<QQuickItem *> rows;
    for (const char *type : {"NumberRow", "CheckRow", "SwitchRow", "ChoiceRow", "ComboRow",
                             "ColorRow", "TextRow", "TextAreaRow"})
        rows << itemsOf(inspector, QString::fromLatin1(type));
    return rows;
}

/// Properties of a node that deliberately have no row. Everything else that can be
/// written must have one, so a property added in Node.h and forgotten in the QML fails
/// here instead of being editable only by hand in the .krv.
const QSet<QString> withoutARow{
    // Set by dragging the card.
    QStringLiteral("graphX"), QStringLiteral("graphY"),
    // Has a button and a file dialog rather than a value to type.
    QStringLiteral("source"),
    // Readable and saved, but never offered in the editor. Not decisions made here: each
    // was like this before the inspectors were rebuilt.
    QStringLiteral("linearFloor"), QStringLiteral("growUpward"),
    // How projects said fontWeight once. Not saved any more.
    QStringLiteral("bold"),
};

/// From the port table, so that a new node type is covered here without being listed.
QStringList allTypes()
{
    QStringList types;
    for (const NodeTypeSpec &spec : allNodeTypes())
        types << spec.typeId;
    return types;
}

/// A mono 16-bit WAV of a rising tone.
void writeTone(const QString &path, int seconds)
{
    constexpr int rate = 44100;
    QByteArray samples;
    QDataStream out(&samples, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);
    for (int i = 0; i < rate * seconds; ++i) {
        const double t = double(i) / rate;
        out << qint16(12000 * std::sin(2 * M_PI * (100 + 300 * t) * t));
    }

    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QDataStream wav(&file);
    wav.setByteOrder(QDataStream::LittleEndian);
    wav.writeRawData("RIFF", 4);
    wav << quint32(36 + samples.size());
    wav.writeRawData("WAVEfmt ", 8);
    wav << quint32(16) << quint16(1) << quint16(1) << quint32(rate) << quint32(rate * 2)
        << quint16(2) << quint16(16);
    wav.writeRawData("data", 4);
    wav << quint32(samples.size());
    wav.writeRawData(samples.constData(), int(samples.size()));
}

/// `seconds` of a 100 Hz tone, then as long again of silence.
AudioBuffer toneThenSilence(int seconds)
{
    constexpr int rate = 48000;
    QVector<float> samples(rate * seconds * 2, 0.0f);
    for (int i = 0; i < rate * seconds; ++i)
        samples[i] = float(0.5 * std::sin(2 * M_PI * 100 * double(i) / rate));
    return AudioBuffer(samples, rate, 1);
}

} // namespace

#define NO_QML_WARNINGS()                                                                    \
    do {                                                                                     \
        const QStringList messages = takeMessages();                                         \
        QVERIFY2(messages.isEmpty(), qPrintable(messages.join(QLatin1Char('\n'))));          \
    } while (false)

#define NEEDS_A_DISPLAY()                                                                    \
    do {                                                                                     \
        if (QGuiApplication::platformName() == QLatin1String("offscreen"))                   \
            QSKIP("copying what is on the canvas needs a display");                          \
    } while (false)

/// The real Main.qml, over the real C++ objects, on the offscreen platform.
class TestUi : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    // Here and not in main(): QTest::qExec installs a handler of its own, which would
    // replace one installed before it and never call it.
    void initTestCase() { previousHandler = qInstallMessageHandler(collect); }
    void cleanupTestCase() { qInstallMessageHandler(previousHandler); }
    void init();
    void cleanup();

    void loadsWithoutWarnings();

    void everyPropertyHasARow_data();
    void everyPropertyHasARow();
    void roundCornersIsOfferedWhereItWorks();
    void anEditReachesTheNodeAndResetUndoesIt_data();
    void anEditReachesTheNodeAndResetUndoesIt();
    void anInspectorFollowsTheSelection();
    void severalSelectedShowsNoSettings();
    void everyExampleOpensInTheEditor();

    // ---- the remix
    void theRemixButtonOpensItsSettings();
    void everyStyleIsOneUndoAndOneRemix();
    void theStyleThatMatchesIsLit();
    void aRemixSaysWhatItDoes();
    void aSpeedCannotLeaveItsRange();
    void theTimelineFitsAtAnyWidth();

    // ---- fonts
    void everyFontIsOnOffer();
    void aFontThatIsNotHereIsStillNamed();
    void aMissingFontSaysWhatIsDrawn();
    void theWeightStaysWhenTheFontChanges();
    void importingLyricsIsOneUndo();
    void aFileThatCannotBeReadSaysSo();
    void theLyricsSayWhatWasRead_data();
    void theLyricsSayWhatWasRead();
    void wordsPastTheEndOfTheTrackSaySo();
    void everyLyricStyleIsOneUndo();
    void theLyricStyleThatMatchesIsLit();
    void everyParticleStyleIsOneUndo();

    void everyCommandWithKeysHasItsShortcut();
    void keysTypedIntoAFieldStayThere();
    void deleteRemovesTheNodeOnShow();
    void renamingOpensTheGraphPanel();

    void everyEditInTheInspectorIsOneUndo_data();
    void everyEditInTheInspectorIsOneUndo();
    void aDragInTheInspectorIsOneUndo();
    void draggingACardIsOneUndo();
    void movingAPipeIsOneUndo_data();
    void movingAPipeIsOneUndo();
    void ctrlZBelongsToWhateverIsBeingTyped();
    void ctrlZUndoesADelete();
    void ctrlCAndCtrlVCopyNodes();
    void aPasteFindsRoom();
    void pastingHereIsWhereTheMenuWas();
    void ctrlCInANumberFieldIsTheNumbers();
    void portsSayWhetherTheyAreConnected();
    void undoIsOffDuringAnExport();

    void pipesAndLinksMeetTheirPorts();
    void looksAndZoomLeaveTheProjectAlone();
    void openingAProjectFitsIt();
    void ctrlScrollZoomsAroundThePointer();
    void scrollingMovesTheView();
    void aCardCanBeGrabbedAtAnyZoom();
    void namesStayReadable();
    void aBoxSelectsWhatItTouches();
    void ctrlClickAddsAndTakesOut();
    void clickingOneOfSeveralSelectsIt();
    void aSelectionMovesTogether();
    void aClickMovesNothing();
    void aDragSurvivesItsNodeGoing();
    void theBackgroundMenuDoesWhatItSays();
    void graphSettingsAreRemembered();
    void snappingCanBeTurnedOff();
    void squaredPipesGoStraightDownIntoTheirPorts();
    void theSquaresLineUpWithTheCards_data();
    void theSquaresLineUpWithTheCards();
    void aStepOfTheGridIsAboutHalfANode();
    void audioLinksLightUpWithTheirNodes();
    void fAndOneAreKeys();
    void theMapShowsOnlyWhenSomethingIsOutOfView();
    void theMapMovesTheView();

    void leavingAsksOnlyWhenThereAreChanges();
    void dontSaveGoesOn();
    void saveSavesAndGoesOn();
    void savingAProjectWithNoFileAsksWhere();
    void projectsCalledMvprojCanStillBeOpened();
    void aSaveThatFailsLeavesTheProject();

    void closedPanelsCanBeBroughtBack();
    void theCanvasSurvivesBeingPoppedOut();
    void poppedOutPanelsAreLockedDuringAnExport();
    void anExportEndsWhenFfmpegDies();
    void anExportCarriesTheRemix_data();
    void anExportCarriesTheRemix();

    void aLinkMovesThePictureWithoutTouchingTheProject();
    void aFrameFromBeforeASeekLeavesNothingBehind();
    void scrubbingKeepsThePictureMoving();
    void aPausedLinkHolds();
    void anExportStartsFromRest();
    void aWiggleGoesByTheTrackNotTheClock();
    void anEditShowsWhilePaused();
    void theLineIsTheOneBeingHeard();
    void anExportShowsTheSameLines();
    void anExportShowsTheSameEffects();
    void everyDrivableSettingOffersALink_data();
    void everyDrivableSettingOffersALink();
    void theLinkButtonMakesALinkAndTheCrossRemovesIt();
    void aLinkOpensUnderItsRowAndLeavesWithItsSource();
    void editingALinkReachesTheDrive();
    void theHandlesOfAVolumeRangeCannotCross();
    void sourcesWithOneNameCanBeToldApart();
    void dashedLinesFollowTheirNodes();

    void cardsGetPictures();
    void picturesComeFromACanvasNobodySees();
    void nothingIsCopiedForNoCard();
    void thePreviewEndsAtTheFrame();

    void aNewProjectShowsSmallPictures();
    void theLookIsKeptPerProject();
    void theLookCanBeSwitchedTwoWays();
    void switchingTheLookStaysWhereYouAre();
    void aCardInViewWantsItsPicture();
    void theHeardRangeIsLit();
    void aNarrowBarKeepsItsButtons();

    void restingOnANodePointsToIt();
    void pointingFadesTheRest();
    void whatIsNotInThePictureFadesNothing();
    void marksSurviveADeletedNode();
    void selectingOutlinesTheElement_data();
    void selectingOutlinesTheElement();
    void anEditKeepsTheMarks();
    void anExportedFrameHasNoMarks();
    void everyCanvasKnowsTheProjectsHeight();
    void anExportRoundsCornersLikeThePreview();
    void anExportKeepsItsColours_data();
    void anExportKeepsItsColours();

    void aClickReachesEachElementInTurn();
    void aClickOnNothingSelectsNothing();
    void seeThroughPartsAreNotHit();
    void theCaptionListsWhatIsUnderTheClick();
    void aPickedNodeIsBroughtIntoView();
    void allOfThisWorksInAWindowOfItsOwn();
    void draggingTheCanvasAtFullSizeStillScrolls();
    void ctrlScrollZoomsTheCanvasAroundThePointer();
    void theMiddleButtonMovesTheCanvas();
    void aMagnifiedCanvasIsLaidOutNoLargerThanTheVideo();
    void aClickOnAMagnifiedCanvasIsExact();

private:
    void open();
    int nodeOfType(const QString &type);
    QQuickItem *item(const QString &type) const;
    QObject *commands() const;
    QQuickItem *panel(const QString &id) const;
    QQuickItem *inspectorFor(int nodeId);
    QQuickItem *rowFor(QQuickItem *inspector, const QString &setting) const;
    void click(QQuickItem *target);
    /// Presses at the first of `path`, goes along the rest, and lets go at the last. In scene
    /// coordinates, with a frame between the moves as there is under a real hand.
    void drag(const QList<QPointF> &path, Qt::KeyboardModifiers modifiers = {});
    /// Gives a row's setting another value through its control, by the road a paste takes.
    void changeValue(QQuickItem *row);
    /// The object of `type` declared in Main.qml. For what is not in the item tree: a dialog.
    QObject *declared(const QString &type) const;
    void trigger(const char *command);
    /// Waits for the save-changes dialog and clicks one of its buttons.
    void answer(const char *button);
    History &history() const { return m_editor->history; }

    // The graph.
    QQuickItem *graphCanvas() const { return item(QStringLiteral("GraphCanvas")); }
    QQuickItem *cardOf(int nodeId) const;
    /// The picture there is for a node's card, or a null image.
    QImage pictureOf(int nodeId) const;
    /// A box of one colour, in the middle of the canvas's height, that is not connected yet.
    int fill(QColor colour, qreal x, qreal width, qreal height);
    /// Make these the whole picture, over black.
    void showOnly(const QList<int> &backToFront);
    /// What is on screen at this place on the canvas, `off` pixels away from it.
    QColor pictureAt(qreal x, qreal y, QPoint off = {});
    /// The preview's canvas.
    QQuickItem *picturedCanvas() const;
    /// That place in the window the canvas is in.
    QPoint onPicture(qreal x, qreal y) const;
    /// Clicks there, waits for the answer, and says which node is selected then: 0 for none.
    int clickPicture(QPoint at);
    /// The names in the line under the canvas.
    QStringList namesUnderTheClick() const;
    /// The rows that the canvas leaves lit, or an empty string while it fades nothing.
    QString pointedRows() const;
    /// The dot of an input by its name, or of the output with "out".
    QQuickItem *portOf(int nodeId, const QString &port) const;
    /// Zoom to `zoom` with the middle of this node's card in the middle of the panel.
    void lookAt(int nodeId, double zoom);
    void loadExample(const QString &file);
    /// The panels take a moment to reach their sizes, and the graph's view follows its own.
    void waitForThePanels();
    /// Graph preferences that are kept on this computer, or the graph's arithmetic.
    QObject *graphSingleton(const char *name) const;
    /// A menu's item by its text, which must be there.
    QQuickItem *menuItem(QObject *menu, const QString &text) const;
    void wheel(QPointF at, QPoint angle, Qt::KeyboardModifiers modifiers = {});

    std::unique_ptr<EditorContext> m_editor;
    std::unique_ptr<QQmlApplicationEngine> m_engine;
    QQuickWindow *m_window = nullptr;
};

void TestUi::init()
{
    takeMessages();
    // Nobody hears of this one but whoever started Krave from a terminal.
    QTest::failOnWarning(QRegularExpression(QStringLiteral("Model size of")));
    QSettings().clear(); // the layout the last test left behind
    open();
}

void TestUi::open()
{
    m_engine.reset();
    m_editor = std::make_unique<EditorContext>();
    m_editor->project.newProject();
    m_engine = std::make_unique<QQmlApplicationEngine>();
    m_editor->install(*m_engine);
    m_engine->loadFromModule("krave", "Main");
    QVERIFY(!m_engine->rootObjects().isEmpty());
    m_window = qobject_cast<QQuickWindow *>(m_engine->rootObjects().constFirst());
    QVERIFY(m_window);
    // Shortcuts need an active window. On an X display with no window manager there is
    // never one, and the test that is run there does without.
    m_window->requestActivate();
    if (QGuiApplication::platformName() == QLatin1String("offscreen"))
        QVERIFY(QTest::qWaitForWindowActive(m_window));
}

/// The first item of `type` in the main window, or null.
QQuickItem *TestUi::item(const QString &type) const
{
    // From the root item and not contentItem: the title bar is beside that.
    return itemsOf(m_window->contentItem()->parentItem() ? m_window->contentItem()->parentItem()
                                                         : m_window->contentItem(),
                   type).value(0);
}

QObject *TestUi::commands() const
{
    return item(QStringLiteral("EditorTitleBar"))->property("commands").value<QObject *>();
}

QQuickItem *TestUi::panel(const QString &id) const
{
    QVariant found;
    QMetaObject::invokeMethod(item(QStringLiteral("DockArea")), "panel",
                              Q_RETURN_ARG(QVariant, found), Q_ARG(QVariant, id));
    return found.value<QQuickItem *>();
}

/// A node of `type`: the one a new project has, or a new one.
int TestUi::nodeOfType(const QString &type)
{
    NodeGraph &graph = m_editor->nodeGraph;
    for (int row = 0; row < graph.count(); ++row) {
        if (graph.nodeAt(row)->typeId() == type)
            return graph.nodeAt(row)->nodeId();
    }
    return graph.addNode(type, 0, 0);
}

/// Select a node, and return the inspector that brings up.
QQuickItem *TestUi::inspectorFor(int nodeId)
{
    m_editor->nodeGraph.setSelectedNodeId(nodeId);
    // Long enough for the rows to be laid out and drawn, which is when a bad binding
    // in one of them speaks up.
    QTest::qWait(60);
    QQuickItem *properties = item(QStringLiteral("PropertyPanel"));
    return properties ? properties->property("inspector").value<QQuickItem *>() : nullptr;
}

/// The row of `inspector` that edits `setting`, or null.
QQuickItem *TestUi::rowFor(QQuickItem *inspector, const QString &setting) const
{
    for (QQuickItem *row : rowsIn(inspector)) {
        if (row->property("name").toString() == setting)
            return row;
    }
    return nullptr;
}

void TestUi::drag(const QList<QPointF> &path, Qt::KeyboardModifiers modifiers)
{
    QTest::mousePress(m_window, Qt::LeftButton, modifiers, path.constFirst().toPoint());
    for (const QPointF &point : path.mid(1)) {
        QTest::mouseMove(m_window, point.toPoint());
        QTest::qWait(20);
    }
    QTest::mouseRelease(m_window, Qt::LeftButton, modifiers, path.constLast().toPoint());
    QTest::qWait(20);
}

void TestUi::changeValue(QQuickItem *row)
{
    const QByteArray name = row->property("name").toString().toLatin1();
    const QVariant old = row->property("held");
    auto *field = row->property("control").value<QQuickItem *>();
    QVERIFY2(field, name);
    const QString kind = qmlType(row);

    // The text is parsed, the control reports it with `edited`, and the row writes the node.
    QString typed;
    if (kind == QLatin1String("NumberRow")) {
        const double from = row->property("from").toDouble();
        const double to = row->property("to").toDouble();
        double value = from + (to - from) * 0.25;
        if (field->property("integer").toBool())
            value = std::floor(value);
        if (qFuzzyCompare(1 + value, 1 + old.toDouble()))
            value = to;
        typed = QString::number(value, 'g', 6);
    } else if (kind == QLatin1String("CheckRow") || kind == QLatin1String("SwitchRow")) {
        typed = old.toBool() ? QStringLiteral("false") : QStringLiteral("true");
    } else if (kind == QLatin1String("ColorRow")) {
        typed = QStringLiteral("#ff123456");
    } else if (kind == QLatin1String("TextRow") || kind == QLatin1String("TextAreaRow")) {
        typed = QStringLiteral("typed");
    } else {
        // The last option, or the first if that is the one it has.
        const QVariantList options = row->property("options").toList();
        QVERIFY2(options.size() > 1, name);
        QVariant other = options.constLast().toMap().value(QStringLiteral("value"));
        if (other == old)
            other = options.constFirst().toMap().value(QStringLiteral("value"));
        for (const QVariant &option : options)
            QVERIFY2(!option.toMap().value(QStringLiteral("text")).toString().isEmpty(), name);
        QMetaObject::invokeMethod(row, "write", Q_ARG(QVariant, other));
        QCOMPARE(row->property("held"), other);
    }
    if (!typed.isEmpty())
        QVERIFY2(QMetaObject::invokeMethod(field, "pasteText", Q_ARG(QString, typed)), name);
}

QObject *TestUi::declared(const QString &type) const
{
    const auto objects = m_window->findChildren<QObject *>();
    for (QObject *object : objects) {
        if (qmlType(object) == type)
            return object;
    }
    return nullptr;
}

void TestUi::trigger(const char *command)
{
    auto *object = commands()->property(command).value<QObject *>();
    QVERIFY2(object, command);
    QVERIFY2(QMetaObject::invokeMethod(object, "trigger"), command);
    QTest::qWait(20);
}

QImage TestUi::pictureOf(int nodeId) const
{
    const QString source = m_editor->elementPictures.sourceOf(nodeId);
    auto *provider = static_cast<QQuickImageProvider *>(
        m_engine->imageProvider(QStringLiteral("elements")));
    return source.isEmpty() ? QImage()
                            : provider->requestImage(source.section(QLatin1Char('/'), 3), nullptr, {});
}

QQuickItem *TestUi::cardOf(int nodeId) const
{
    for (QQuickItem *card : itemsOf(graphCanvas(), QStringLiteral("NodeCard"))) {
        const auto *node = card->property("node").value<Node *>();
        if (node && node->nodeId() == nodeId)
            return card;
    }
    return nullptr;
}

QQuickItem *TestUi::portOf(int nodeId, const QString &port) const
{
    for (QQuickItem *dot : itemsOf(cardOf(nodeId), QStringLiteral("PortDot"))) {
        if (dot->property("port").toMap().value(QStringLiteral("name")) == port)
            return dot;
    }
    return nullptr;
}

void TestUi::lookAt(int nodeId, double zoom)
{
    QQuickItem *canvas = graphCanvas();
    QMetaObject::invokeMethod(canvas, "zoomAt", Q_ARG(QVariant, zoom), Q_ARG(QVariant, 0),
                              Q_ARG(QVariant, 0));
    QCOMPARE(canvas->property("zoom").toDouble(), zoom);
    QQuickItem *card = cardOf(nodeId);
    QVERIFY(card);
    auto *content = canvas->property("content").value<QQuickItem *>();
    const QPointF centre = card->mapToItem(canvas, card->boundingRect().center());
    content->setPosition(content->position() + canvas->boundingRect().center() - centre);
    QTest::qWait(30);
}

void TestUi::waitForThePanels()
{
    QSizeF size;
    for (int same = 0; same < 4;) {
        QTest::qWait(20);
        same = graphCanvas()->size() == size ? same + 1 : 0;
        size = graphCanvas()->size();
    }
}

void TestUi::loadExample(const QString &file)
{
    const QDir examples(QStringLiteral(MV_EXAMPLES_DIR));
    QVERIFY2(m_editor->project.load(QUrl::fromLocalFile(examples.filePath(file))),
             qPrintable(file));
    QTest::qWait(40);
    // An example may name a picture that is not on this machine.
    const QStringList messages = takeMessages();
    for (const QString &message : messages)
        QVERIFY2(message.contains(QLatin1String("Cannot open")), qPrintable(file + message));
}

QObject *TestUi::graphSingleton(const char *name) const
{
    return m_engine->singletonInstance<QObject *>("krave", name);
}

QQuickItem *TestUi::menuItem(QObject *menu, const QString &text) const
{
    for (int i = 0; menu && i < menu->property("count").toInt(); ++i) {
        QQuickItem *item = nullptr;
        QMetaObject::invokeMethod(menu, "itemAt", Q_RETURN_ARG(QQuickItem *, item), Q_ARG(int, i));
        if (item && item->property("text").toString() == text)
            return item;
    }
    return nullptr;
}

void TestUi::wheel(QPointF at, QPoint angle, Qt::KeyboardModifiers modifiers)
{
    QTest::wheelEvent(m_window, at, angle, {}, modifiers);
    QTest::qWait(20);
}

void TestUi::answer(const char *button)
{
    QObject *dialog = declared(QStringLiteral("UnsavedDialog"));
    QVERIFY(dialog);
    QTRY_VERIFY(dialog->property("opened").toBool());
    click(dialog->findChild<QQuickItem *>(QString::fromLatin1(button)));
    QTRY_VERIFY(!dialog->property("visible").toBool());
}

/// A real click, so that anything lying over `target` gets it instead.
void TestUi::click(QQuickItem *target)
{
    QVERIFY(target);
    const QPointF centre = target->mapToScene(QPointF(target->width() / 2, target->height() / 2));
    QTest::mouseClick(m_window, Qt::LeftButton, {}, centre.toPoint());
    QTest::qWait(30);
}

void TestUi::cleanup()
{
    m_window = nullptr;
    // The engine first: QML bindings re-evaluate against context objects that are
    // already gone otherwise.
    m_engine.reset();
    m_editor.reset();
}

void TestUi::loadsWithoutWarnings()
{
    // A couple of frames, so that everything deferred to the first one has run.
    QTest::qWait(100);
    NO_QML_WARNINGS();
}

// ------------------------------------------------------------------ inspectors

void TestUi::everyPropertyHasARow_data()
{
    QTest::addColumn<QString>("type");
    for (const QString &type : allTypes())
        QTest::newRow(qPrintable(type)) << type;
}

void TestUi::everyPropertyHasARow()
{
    QFETCH(QString, type);

    const int id = nodeOfType(type);
    QVERIFY(id != 0);
    QQuickItem *inspector = inspectorFor(id);
    QVERIFY(inspector);
    NO_QML_WARNINGS();

    // It has a name and an icon to go by, too: without an entry in NodeTypes.qml it would
    // sit in the add menu under its bare type id.
    auto *names = m_engine->singletonInstance<QObject *>("krave", "NodeTypes");
    QVERIFY(names);
    QVariant entry;
    QMetaObject::invokeMethod(names, "entry", Q_RETURN_ARG(QVariant, entry), Q_ARG(QVariant, type));
    QVERIFY2(!entry.isNull() && entry.isValid(), qPrintable(type));

    QSet<QString> shown;
    const auto rows = rowsIn(inspector);
    for (QQuickItem *row : rows) {
        const QString name = row->property("name").toString();
        QVERIFY2(!shown.contains(name), qPrintable(name + QLatin1String(" has two rows")));
        shown << name;

        // A row with a mistyped name reads `undefined` and shows a plausible zero.
        QVERIFY2(row->property("held").isValid(), qPrintable(name));
        QVERIFY2(row->property("initial").isValid(), qPrintable(name));
        QVERIFY2(!row->property("label").toString().isEmpty(), qPrintable(name));
        QVERIFY2(!row->property("info").toString().isEmpty(), qPrintable(name));

        // A default outside the range of its own field is a typo in one or the other.
        if (qmlType(row) == QLatin1String("NumberRow")) {
            const double initial = row->property("initial").toDouble();
            QVERIFY2(initial >= row->property("from").toDouble()
                         && initial <= row->property("to").toDouble(), qPrintable(name));
        }
    }

    QSet<QString> editable;
    const QMetaObject *meta = m_editor->nodeGraph.nodeById(id)->metaObject();
    for (int i = QObject::staticMetaObject.propertyCount(); i < meta->propertyCount(); ++i) {
        if (meta->property(i).isWritable())
            editable << QString::fromLatin1(meta->property(i).name());
    }
    const QSet<QString> missing = editable - shown - withoutARow;
    QVERIFY2(missing.isEmpty(), qPrintable(QStringList(missing.values()).join(QLatin1Char(' '))));
    const QSet<QString> invented = shown - editable;
    QVERIFY2(invented.isEmpty(), qPrintable(QStringList(invented.values()).join(QLatin1Char(' '))));
}

void TestUi::roundCornersIsOfferedWhereItWorks()
{
    const int id = nodeOfType(QStringLiteral("spectrum"));
    QQuickItem *inspector = inspectorFor(id);
    QVERIFY(inspector);
    Node *node = m_editor->nodeGraph.nodeById(id);
    const QQuickItem *box = rowFor(inspector, QStringLiteral("roundCorners"));
    const QQuickItem *radius = rowFor(inspector, QStringLiteral("cornerRadius"));
    QVERIFY(box && radius);
    // The radius goes where it would do nothing: a bar that tapers has square corners
    // unless it is told to round them.
    const auto shown = [&] {
        return QStringList{box->isVisible() ? QStringLiteral("box") : QString(),
                           radius->isVisible() ? QStringLiteral("radius") : QString()}
            .join(QLatin1Char(' ')).trimmed();
    };
    QCOMPARE(shown(), QStringLiteral("radius"));
    node->setProperty("arc", 0.3);
    QCOMPARE(shown(), QStringLiteral("radius"));
    node->setProperty("barsMatchArc", true);
    QCOMPARE(shown(), QStringLiteral("box"));
    node->setProperty("roundCorners", true);
    QCOMPARE(shown(), QStringLiteral("box radius"));
    node->setProperty("shape", QStringLiteral("curve"));
    QCOMPARE(shown(), QString());
    node->setProperty("shape", QStringLiteral("bars"));
    node->setProperty("orientation", QStringLiteral("radial"));
    QCOMPARE(shown(), QStringLiteral("radius"));
    NO_QML_WARNINGS();
}

void TestUi::anEditReachesTheNodeAndResetUndoesIt_data()
{
    everyPropertyHasARow_data();
}

void TestUi::anEditReachesTheNodeAndResetUndoesIt()
{
    QFETCH(QString, type);

    const int id = nodeOfType(type);
    Node *node = m_editor->nodeGraph.nodeById(id);
    // A new project sets some properties of its own, so start from the defaults.
    const auto rows = rowsIn(inspectorFor(id));
    for (QQuickItem *row : rows) {
        const QByteArray name = row->property("name").toString().toLatin1();
        const QVariant initial = row->property("initial");
        node->setProperty(name, initial);
        auto *field = row->property("control").value<QQuickItem *>();
        QVERIFY2(field, name);
        const QString kind = qmlType(row);

        changeValue(row);
        if (QTest::currentTestFailed())
            return;
        QVERIFY2(node->property(name) != initial, name);
        if (kind == QLatin1String("TextRow") || kind == QLatin1String("TextAreaRow"))
            continue; // free text has no default to go back to

        QVERIFY2(row->property("modified").toBool(), name);
        QVERIFY2(QMetaObject::invokeMethod(field, "reset"), name);
        QVERIFY2(!row->property("modified").toBool(), name);
        QCOMPARE(node->property(name), initial);
    }
    NO_QML_WARNINGS();
}

void TestUi::anInspectorFollowsTheSelection()
{
    NodeGraph &graph = m_editor->nodeGraph;
    const int first = graph.addNode(QStringLiteral("text"), 0, 0);
    const int second = graph.addNode(QStringLiteral("text"), 0, 0);
    graph.nodeById(first)->setProperty("text", QStringLiteral("one"));
    graph.nodeById(second)->setProperty("text", QStringLiteral("two"));

    // Two of a type share one inspector, which is given the other node.
    QQuickItem *inspector = inspectorFor(first);
    QCOMPARE(inspectorFor(second), inspector);
    for (QQuickItem *row : rowsIn(inspector)) {
        QCOMPARE(row->property("node").value<Node *>(), graph.nodeById(second));
        if (row->property("name") == QLatin1String("text"))
            QCOMPARE(row->property("held").toString(), QStringLiteral("two"));
    }

    // Every type to every other: the node and the file have to change in one step.
    for (const QString &from : allTypes()) {
        for (const QString &to : allTypes()) {
            graph.setSelectedNodeId(nodeOfType(from));
            graph.setSelectedNodeId(nodeOfType(to));
        }
    }

    // And the node going away under it, in the three ways it can.
    graph.setSelectedNodeId(second);
    QVERIFY(graph.removeNode(second));
    QTest::qWait(30);
    inspectorFor(first);
    m_editor->project.newProject();
    QTest::qWait(30);
    graph.setSelectedNodeId(0);
    QTest::qWait(30);
    QVERIFY(!item(QStringLiteral("PropertyPanel"))->property("inspector").value<QQuickItem *>());
    NO_QML_WARNINGS();
}

void TestUi::severalSelectedShowsNoSettings()
{
    NodeGraph &graph = m_editor->nodeGraph;
    QVERIFY(inspectorFor(5));
    graph.setSelectedIds({3, 4, 5});
    QTest::qWait(60);
    QQuickItem *properties = item(QStringLiteral("PropertyPanel"));
    QVERIFY(!properties->property("inspector").value<QQuickItem *>());

    const auto says = [](QQuickItem *where, const QString &what) {
        for (QQuickItem *label : itemsOf(where, QStringLiteral("Label"))) {
            if (label->isVisible() && label->property("text").toString().contains(what))
                return true;
        }
        return false;
    };
    QVERIFY(says(properties, QStringLiteral("3 nodes selected")));
    QVERIFY(says(item(QStringLiteral("CanvasStage")), QStringLiteral("3 nodes selected")));

    const auto enabled = [this](const char *command) {
        return commands()->property(command).value<QObject *>()->property("enabled").toBool();
    };
    QVERIFY(!enabled("rename"));
    QVERIFY(enabled("deleteNodes"));
    trigger("deleteNodes");
    QCOMPARE(graph.count(), 2);

    // Output and Audio are what is left, and neither can go.
    trigger("selectAll");
    QCOMPARE(graph.selectedIds().size(), 2);
    QVERIFY(!enabled("deleteNodes"));
    NO_QML_WARNINGS();
}

void TestUi::everyExampleOpensInTheEditor()
{
    const QDir examples(QStringLiteral(MV_EXAMPLES_DIR));
    const QStringList files = examples.entryList({QStringLiteral("*.krv")}, QDir::Files);
    QVERIFY(!files.isEmpty());
    for (const QString &file : files) {
        // Opened while the last one's node is still in the inspector.
        QVERIFY2(m_editor->project.load(QUrl::fromLocalFile(examples.filePath(file))),
                 qPrintable(file));
        for (int row = 0; row < m_editor->nodeGraph.count(); ++row)
            QVERIFY(inspectorFor(m_editor->nodeGraph.nodeAt(row)->nodeId()));
        const QStringList messages = takeMessages();
        // An example may name a picture that is not on this machine.
        for (const QString &message : messages)
            QVERIFY2(message.contains(QLatin1String("Cannot open")), qPrintable(file + message));
    }
}

// ----------------------------------------------------------------------- fonts

void TestUi::everyFontIsOnOffer()
{
    const SystemFonts &fonts = m_editor->systemFonts;
    const QVariantList options = fonts.families();
    QVERIFY(options.size() > 1);
    // First what a new node has: whatever font the desktop uses.
    QCOMPARE(options.constFirst().toMap().value(QStringLiteral("value")).toString(), QString());

    const QStringList installed = QFontDatabase::families();
    QSet<QString> seen;
    for (const QVariant &option : options.mid(1)) {
        const QVariantMap o = option.toMap();
        const QString family = o.value(QStringLiteral("value")).toString();
        QVERIFY2(installed.contains(family), qPrintable(family));
        QVERIFY2(!seen.contains(family), qPrintable(family));
        seen << family;
        QCOMPARE(o.value(QStringLiteral("text")).toString(), family);
        QVERIFY(fonts.has(family));
        // One that cannot write its own name would show boxes, or another font.
        if (o.contains(QStringLiteral("font"))) {
            QCOMPARE(o.value(QStringLiteral("font")).toString(), family);
            QVERIFY2(QFontDatabase::writingSystems(family).contains(QFontDatabase::Latin),
                     qPrintable(family));
        }
    }
    // Left out are only those that come in fixed sizes: on a 4K video they would be all steps.
    for (const QString &family : installed) {
        if (!seen.contains(family))
            QVERIFY2(!QFontDatabase::isSmoothlyScalable(family), qPrintable(family));
    }

    for (const QVariant &option : options.first(std::min(options.size(), qsizetype(10)))) {
        const QString family = option.toMap().value(QStringLiteral("value")).toString();
        const QVariantList weights = fonts.weights(family);
        QList<int> values;
        for (const QVariant &weight : weights) {
            values << weight.toMap().value(QStringLiteral("value")).toInt();
            QCOMPARE(weight.toMap().value(QStringLiteral("text")).toString(),
                     fonts.weightName(values.constLast()));
        }
        // Lightest first, each once, and bold in any case: Qt makes one where there is none.
        QVERIFY2(values.contains(700), qPrintable(family));
        QVERIFY2(std::adjacent_find(values.begin(), values.end(), std::greater_equal<int>())
                     == values.end(), qPrintable(family));
    }
    QCOMPARE(fonts.weightName(700), QStringLiteral("Bold"));
    QCOMPARE(fonts.weightName(350), QStringLiteral("Weight 350"));
}

void TestUi::aFontThatIsNotHereIsStillNamed()
{
    const SystemFonts &fonts = m_editor->systemFonts;
    const QString missing = QStringLiteral("No Such Font");
    QVERIFY(!fonts.has(missing));
    QVERIFY(fonts.has(QString())); // the system's is always there
    QVERIFY(!fonts.drawnFor(missing).isEmpty());
    QVERIFY(fonts.drawnFor(missing) != missing);
    // A font that is there is its own answer.
    QCOMPARE(fonts.drawnFor(fonts.drawnFor(missing)), fonts.drawnFor(missing));
}

void TestUi::aMissingFontSaysWhatIsDrawn()
{
    NodeGraph &graph = m_editor->nodeGraph;
    const SystemFonts &fonts = m_editor->systemFonts;
    const int id = graph.addNode(QStringLiteral("text"), 0, 0);
    QCOMPARE(graph.nodeById(id)->property("fontFamily").toString(), QString());
    QQuickItem *inspector = inspectorFor(id);
    QQuickItem *row = rowFor(inspector, QStringLiteral("fontFamily"));
    QVERIFY(row);
    auto *list = row->property("control").value<QQuickItem *>();
    const auto shown = [list] { return list->property("displayText").toString(); };
    const auto notes = [inspector] {
        QStringList texts;
        for (const QQuickItem *note : itemsOf(inspector, QStringLiteral("InspectorNote"))) {
            if (note->isVisible())
                texts << note->property("text").toString();
        }
        return texts.join(u'|');
    };
    QCOMPARE(shown(), QStringLiteral("System font"));
    QCOMPARE(notes(), QString());
    const int offered = list->property("count").toInt();

    // As in a project from another computer. It is not swapped for one that is here: the
    // project may well go back.
    const QString missing = QStringLiteral("No Such Font");
    graph.nodeById(id)->setProperty("fontFamily", missing);
    QTRY_COMPARE(shown(), QStringLiteral("No Such Font (not installed)"));
    QVERIFY2(notes().contains(fonts.drawnFor(missing)), qPrintable(notes()));
    QCOMPARE(list->property("count").toInt(), offered + 1);

    const QString here = fonts.families().constLast().toMap().value(QStringLiteral("value")).toString();
    QMetaObject::invokeMethod(row, "write", Q_ARG(QVariant, here));
    QTRY_COMPARE(shown(), here);
    QCOMPARE(notes(), QString());
    QCOMPARE(list->property("count").toInt(), offered);
    NO_QML_WARNINGS();
}

void TestUi::importingLyricsIsOneUndo()
{
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("song.lrc"));
    const QString words = QStringLiteral("[00:01.00]One\n[00:02.50]Two\n");
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(words.toUtf8());
    file.close();

    const int id = m_editor->nodeGraph.addNode(QStringLiteral("lyrics"), 0, 0);
    Node *node = m_editor->nodeGraph.nodeById(id);
    QQuickItem *inspector = inspectorFor(id);
    QVERIFY(inspector);
    QCoreApplication::processEvents();
    const Snapshot before = Snapshot::of(m_editor->nodeGraph);

    // What the file dialog does when a file is chosen.
    QVERIFY(QMetaObject::invokeMethod(inspector, "importFrom",
                                      Q_ARG(QVariant, QUrl::fromLocalFile(path))));
    QCOMPARE(node->property("lyrics").toString(), words);
    QQuickItem *row = rowFor(inspector, QStringLiteral("lyrics"));
    QVERIFY(row);
    QCOMPARE(row->property("control").value<QQuickItem *>()->property("text").toString(), words);
    QCoreApplication::processEvents();
    history().undo();
    QVERIFY(Snapshot::of(m_editor->nodeGraph) == before);
    NO_QML_WARNINGS();
}

/// The notes under the rows that can be seen, each on a line.
static QString notesIn(QQuickItem *inspector)
{
    QStringList texts;
    for (const QQuickItem *note : itemsOf(inspector, QStringLiteral("InspectorNote"))) {
        if (note->isVisible())
            texts << note->property("text").toString();
    }
    return texts.join(u'\n');
}

void TestUi::aFileThatCannotBeReadSaysSo()
{
    NodeGraph &graph = m_editor->nodeGraph;
    const int id = graph.addNode(QStringLiteral("lyrics"), 0, 0);
    graph.nodeById(id)->setProperty("lyrics", QStringLiteral("[00:01.00]One"));
    QQuickItem *inspector = inspectorFor(id);
    QVERIFY(inspector);
    const QString good = notesIn(inspector);

    const QUrl nowhere = QUrl::fromLocalFile(QStringLiteral("/no/such/song.lrc"));
    QVERIFY(QMetaObject::invokeMethod(inspector, "importFrom", Q_ARG(QVariant, nowhere)));
    QVERIFY2(notesIn(inspector).contains(QStringLiteral("song.lrc could not be opened.")),
             qPrintable(notesIn(inspector)));
    // The words that were there still are, and any change of them has done with the message.
    QCOMPARE(graph.nodeById(id)->property("lyrics").toString(), QStringLiteral("[00:01.00]One"));
    graph.nodeById(id)->setProperty("lyrics", QStringLiteral("[00:01.00]Two"));
    QCOMPARE(notesIn(inspector), good);

    // It is not about the other node, either.
    QVERIFY(QMetaObject::invokeMethod(inspector, "importFrom", Q_ARG(QVariant, nowhere)));
    QVERIFY(notesIn(inspector) != good);
    QQuickItem *other = inspectorFor(graph.addNode(QStringLiteral("lyrics"), 0, 0));
    QCOMPARE(other, inspector); // the same rows, showing another node
    QVERIFY(!notesIn(inspector).contains(QStringLiteral("song.lrc")));
    NO_QML_WARNINGS();
}

void TestUi::theLyricsSayWhatWasRead_data()
{
    QTest::addColumn<QString>("lyrics");
    QTest::addColumn<QStringList>("said");
    QTest::addColumn<bool>("warned");
    QTest::newRow("nothing yet") << QString() << QStringList{QStringLiteral("Import")} << false;
    QTest::newRow("one line") << QStringLiteral("[01:02.90]One")
                              << QStringList{QStringLiteral("1 line, at 1:02.")} << false;
    QTest::newRow("all of it") << QStringLiteral("[ar:Nobody]\n[00:10.40]One\n[00:12.00]Two\n[02:27.00]Three")
                               << QStringList{QStringLiteral("3 lines, 0:10 to 2:27.")} << false;
    QTest::newRow("some without a time")
        << QStringLiteral("[00:10.40]One\nTwo\nThree\n[02:27.00]Four")
        << QStringList{QStringLiteral("2 lines, 0:10 to 2:27."),
                       QStringLiteral("2 lines have no time and are not shown.")} << true;
    QTest::newRow("one without a time")
        << QStringLiteral("[00:10.40]One\nTwo\n[02:27.00]Four")
        << QStringList{QStringLiteral("1 line has no time and is not shown.")} << true;
    QTest::newRow("only words") << QStringLiteral("One\nTwo")
                                << QStringList{QStringLiteral("no times"), QStringLiteral("[01:23.45]")}
                                << true;
}

void TestUi::theLyricsSayWhatWasRead()
{
    QFETCH(QString, lyrics);
    QFETCH(QStringList, said);
    QFETCH(bool, warned);

    const int id = m_editor->nodeGraph.addNode(QStringLiteral("lyrics"), 0, 0);
    m_editor->nodeGraph.nodeById(id)->setProperty("lyrics", lyrics);
    QQuickItem *inspector = inspectorFor(id);
    QVERIFY(inspector);
    const QString notes = notesIn(inspector);
    for (const QString &part : std::as_const(said))
        QVERIFY2(notes.contains(part), qPrintable(notes));
    bool warning = false;
    for (const QQuickItem *note : itemsOf(inspector, QStringLiteral("InspectorNote")))
        warning = warning || (note->isVisible() && note->property("warning").toBool());
    QCOMPARE(warning, warned);
    NO_QML_WARNINGS();
}

void TestUi::wordsPastTheEndOfTheTrackSaySo()
{
    // A file made for a longer version of the song, or for one with a longer intro. It looks
    // fine at first and is wrong later, which is the worst way to find out.
    if (!ffmpeg::isAvailable())
        QSKIP("needs ffmpeg to decode a track");
    QTemporaryDir dir;
    const QString track = dir.filePath(QStringLiteral("tone.wav"));
    writeTone(track, 3);
    AudioEngine &audio = m_editor->audioEngine;
    audio.importFile(QUrl::fromLocalFile(track));
    QTRY_VERIFY_WITH_TIMEOUT(audio.hasTrack() && !audio.isLoading(), 20000);

    const int id = m_editor->nodeGraph.addNode(QStringLiteral("lyrics"), 0, 0);
    Node *node = m_editor->nodeGraph.nodeById(id);
    QQuickItem *inspector = inspectorFor(id);
    QVERIFY(inspector);
    const QString past = QStringLiteral("after the track ends at 0:03");
    node->setProperty("lyrics", QStringLiteral("[00:01.00]One\n[00:02.50]Two"));
    QVERIFY2(!notesIn(inspector).contains(past), qPrintable(notesIn(inspector)));
    node->setProperty("lyrics", QStringLiteral("[00:01.00]One\n[00:03.50]Two\n[00:04.50]Three"));
    QVERIFY2(notesIn(inspector).contains(past), qPrintable(notesIn(inspector)));
    // The delay counts, and a faster track does not: its words come sooner by as much.
    node->setProperty("delay", -2.0);
    QVERIFY2(!notesIn(inspector).contains(past), qPrintable(notesIn(inspector)));
    NO_QML_WARNINGS();
}

void TestUi::theWeightStaysWhenTheFontChanges()
{
    NodeGraph &graph = m_editor->nodeGraph;
    const SystemFonts &fonts = m_editor->systemFonts;
    const int id = graph.addNode(QStringLiteral("text"), 0, 0);
    Node *node = graph.nodeById(id);
    QQuickItem *row = rowFor(inspectorFor(id), QStringLiteral("fontWeight"));
    QVERIFY(row);
    const auto shown = [row] {
        return row->property("control").value<QQuickItem *>()->property("displayText").toString();
    };

    QCOMPARE(shown(), QStringLiteral("Bold"));
    const QVariantList families = fonts.families();
    for (const QVariant &option : families.mid(0, 12)) {
        node->setProperty("fontFamily", option.toMap().value(QStringLiteral("value")));
        QCOMPARE(node->property("fontWeight").toInt(), 700);
        QCOMPARE(shown(), QStringLiteral("Bold"));
    }
    // One it does not have is still said, rather than a field with nothing in it.
    node->setProperty("fontWeight", 650);
    QCOMPARE(shown(), QStringLiteral("Weight 650 (not in this font)"));
    NO_QML_WARNINGS();
}

// -------------------------------------------------------------------- commands

void TestUi::theRemixButtonOpensItsSettings()
{
    m_editor->nodeGraph.setSelectedIds({});
    QQuickItem *properties = panel(QStringLiteral("properties"));
    QMetaObject::invokeMethod(properties, "close");
    QTest::qWait(300);
    QVERIFY(!properties->property("isOpen").toBool());

    QQuickItem *timeline = item(QStringLiteral("TimelinePanel"));
    auto *button = timeline->findChild<QQuickItem *>(QStringLiteral("remixButton"));
    QVERIFY(button);
    // There with no track open, too: a remix is part of the project.
    QVERIFY(button->isEnabled());
    click(button);
    QTRY_VERIFY(properties->property("isOpen").toBool());
    const AudioNode *track = m_editor->nodeGraph.audioNode();
    QCOMPARE(m_editor->nodeGraph.selectedNodeId(), track->nodeId());
    QTRY_VERIFY(!itemsOf(item(QStringLiteral("PropertyPanel")), QStringLiteral("RemixStyles")).isEmpty());

    // The same from the keyboard.
    m_editor->nodeGraph.setSelectedIds({});
    panel(QStringLiteral("canvas"))->forceActiveFocus(Qt::MouseFocusReason);
    QTest::keyClick(m_window, Qt::Key_R);
    QTRY_COMPARE(m_editor->nodeGraph.selectedNodeId(), track->nodeId());

    // A project that is opened has another Audio node, under the same id as the last one.
    m_editor->project.newProject();
    QTest::qWait(50);
    m_editor->nodeGraph.audioNode()->setProperty("speed", 1.25);
    QTRY_COMPARE(button->property("text").toString(), QStringLiteral("Remix 1.25×"));
    QVERIFY(button->property("checked").toBool());
    m_editor->nodeGraph.audioNode()->setProperty("speed", 1.0);
    QTRY_COMPARE(button->property("text").toString(), QStringLiteral("Remix"));
    QVERIFY(!button->property("checked").toBool());
    NO_QML_WARNINGS();
}

/// The button of one style. By what is shown, because a Repeater's items are nobody's children.
static QQuickItem *styleButton(QQuickItem *styles, const QString &key)
{
    for (QQuickItem *button : itemsOf(styles, QStringLiteral("Button"))) {
        if (button->objectName() == key)
            return button;
    }
    return nullptr;
}

/// The keys of the style buttons that are lit.
static QString litStyles(QQuickItem *styles)
{
    QStringList keys;
    for (const QQuickItem *button : itemsOf(styles, QStringLiteral("Button"))) {
        if (button->property("checked").toBool())
            keys << button->objectName();
    }
    return keys.join(u' ');
}

void TestUi::everyStyleIsOneUndoAndOneRemix()
{
    NodeGraph &graph = m_editor->nodeGraph;
    QQuickItem *inspector = inspectorFor(graph.audioNode()->nodeId());
    const auto styles = itemsOf(inspector, QStringLiteral("RemixStyles"));
    QCOMPARE(styles.size(), 1);
    // Something in every setting, for a style that leaves one of them as it was.
    for (const char *setting : {"speed", "pitch", "eqBass", "eqLowMids", "eqMids", "eqHighMids", "eqTreble"})
        graph.audioNode()->setProperty(setting, 1.5);
    graph.audioNode()->setProperty("keepPitch", true);
    QCoreApplication::processEvents();
    const Snapshot before = Snapshot::of(graph);

    const QStringList keys{QStringLiteral("original"), QStringLiteral("nightcore"), QStringLiteral("slowed"),
                           QStringLiteral("slowedBass"), QStringLiteral("bass")};
    for (const QString &key : keys) {
        QQuickItem *button = styleButton(styles.first(), key);
        QVERIFY2(button, qPrintable(key));
        click(button);
        QVERIFY2(styles.first()->property("current").toString() == key, qPrintable(key));
        const RemixSettings now = graph.audioNode()->remix();
        QCOMPARE(now.isNeutral(), key == QLatin1String("original"));
        QCOMPARE(now.speed > 1, key == QLatin1String("nightcore"));
        QCOMPARE(now.speed < 1, key.startsWith(QLatin1String("slowed")));
        QCOMPARE(now.gains[RemixSettings::Bass] > 0, key.endsWith(QLatin1String("ass")));
        QVERIFY(!now.keepPitch && now.pitch == 0 && now.gains[RemixSettings::Treble] == 0);
        history().undo();
        QVERIFY2(Snapshot::of(graph) == before, qPrintable(key));
    }
    NO_QML_WARNINGS();
}

void TestUi::theStyleThatMatchesIsLit()
{
    AudioNode *track = m_editor->nodeGraph.audioNode();
    QQuickItem *styles = itemsOf(inspectorFor(track->nodeId()), QStringLiteral("RemixStyles")).value(0);
    QVERIFY(styles);
    const auto lit = [styles] { return litStyles(styles); };
    QCOMPARE(lit(), QStringLiteral("original"));

    // Set by hand is as good as clicked.
    track->setProperty("speed", 0.85);
    QTRY_COMPARE(lit(), QStringLiteral("slowed"));
    track->setProperty("eqBass", 8.0);
    QTRY_COMPARE(lit(), QStringLiteral("slowedBass"));
    track->setProperty("eqBass", 7.0);
    QTRY_COMPARE(lit(), QString());

    // A click on the one that is lit leaves it lit.
    QQuickItem *nightcore = styleButton(styles, QStringLiteral("nightcore"));
    click(nightcore);
    QTRY_COMPARE(lit(), QStringLiteral("nightcore"));
    click(nightcore);
    QTest::qWait(50);
    QCOMPARE(lit(), QStringLiteral("nightcore"));
    NO_QML_WARNINGS();
}

void TestUi::everyLyricStyleIsOneUndo()
{
    NodeGraph &graph = m_editor->nodeGraph;
    const int id = graph.addNode(QStringLiteral("lyrics"), 0, 0);
    Node *node = graph.nodeById(id);
    const auto styles = itemsOf(inspectorFor(id), QStringLiteral("LyricsStyles"));
    QCOMPARE(styles.size(), 2); // coming on, and going off

    for (QQuickItem *row : styles) {
        const QByteArray way = row->property("way").toString().toLatin1();
        QVERIFY(way == "in" || way == "out");
        const QByteArray other = way == "in" ? "out" : "in";
        // Something in every setting, for a style that leaves one of them as it was.
        const std::initializer_list<std::pair<const char *, QVariant>> settings{
            {"Time", 2.5}, {"Pieces", "words"}, {"Overlap", 0.9}, {"Order", "random"}, {"Fade", false},
            {"SlideX", 0.3}, {"SlideY", 0.3}, {"Zoom", 2.0}, {"Turn", 90.0}, {"Blur", 0.04},
            {"Movement", "overshoot"}};
        for (const auto &[name, value] : settings)
            QVERIFY2(node->setProperty(way + name, value), name);
        QCoreApplication::processEvents();
        QCOMPARE(litStyles(row), QString());
        const Snapshot before = Snapshot::of(graph);

        const QList<QQuickItem *> buttons = itemsOf(row, QStringLiteral("Button"));
        QVERIFY(buttons.size() >= 7);
        for (QQuickItem *button : buttons) {
            const QString key = button->objectName();
            QVERIFY(QMetaObject::invokeMethod(button, "click"));
            QCOMPARE(litStyles(row), key);
            // Nothing is left of what was there, whichever settings the style is about.
            QCOMPARE(node->property(way + "SlideX").toDouble(), 0.0);
            QCOMPARE(node->property(way + "Turn").toDouble(), 0.0);
            QVERIFY2(node->property(way + "Order").toString() != QLatin1String("random"), qPrintable(key));
            QVERIFY2(node->property(way + "Time").toDouble() < 2.0, qPrintable(key));
            QCOMPARE(node->property(other + "Time").toDouble(), 0.2); // it is not about the other
            QCoreApplication::processEvents();
            history().undo();
            QVERIFY2(Snapshot::of(graph) == before, qPrintable(key));
            QCoreApplication::processEvents();
        }
        for (const auto &[name, value] : settings)
            node->setProperty(way + name, graph.defaultValue(QStringLiteral("lyrics"), QString::fromLatin1(way + name)));
    }
    NO_QML_WARNINGS();
}

void TestUi::theLyricStyleThatMatchesIsLit()
{
    NodeGraph &graph = m_editor->nodeGraph;
    const int id = graph.addNode(QStringLiteral("lyrics"), 0, 0);
    Node *node = graph.nodeById(id);
    const auto styles = itemsOf(inspectorFor(id), QStringLiteral("LyricsStyles"));
    QCOMPARE(styles.size(), 2);
    for (QQuickItem *row : styles) {
        // A new node fades, both ways.
        QCOMPARE(litStyles(row), QStringLiteral("fade"));
        const QByteArray way = row->property("way").toString().toLatin1();
        QVERIFY(QMetaObject::invokeMethod(styleButton(row, QStringLiteral("typewriter")), "click"));
        QCOMPARE(litStyles(row), QStringLiteral("typewriter"));
        QCOMPARE(node->property(way + "Pieces").toString(), QStringLiteral("letters"));
        node->setProperty(way + "Overlap", 0.4);
        QCOMPARE(litStyles(row), QString());
    }
    NO_QML_WARNINGS();
}

void TestUi::everyParticleStyleIsOneUndo()
{
    NodeGraph &graph = m_editor->nodeGraph;
    const int id = graph.addNode(QStringLiteral("particles"), 0, 0);
    Node *node = graph.nodeById(id);
    QQuickItem *styles = itemsOf(inspectorFor(id), QStringLiteral("ParticleStyles")).value(0);
    QVERIFY(styles);
    QCOMPARE(litStyles(styles), QStringLiteral("dust")); // a new node is one

    // Something in every setting, for a style that leaves one of them as it was. What a style is not
    // about stays: the colours above all, which belong to the picture behind.
    const QSet<QString> kept{"name", "graphX", "graphY", "layerVisible", "layerOpacity", "posX", "posY",
                             "sizeW", "sizeH", "layerRotation", "wiggleX", "wiggleY", "wiggleRotation",
                             "wiggleSpeed", "wiggleSeed", "seed", "colorA", "colorB", "push", "edgeFade"};
    QHash<QString, QVariant> odd;
    const QMetaObject *meta = node->metaObject();
    for (int i = QObject::staticMetaObject.propertyCount(); i < meta->propertyCount(); ++i) {
        const QMetaProperty property = meta->property(i);
        const QString name = QString::fromLatin1(property.name());
        const QVariant was = property.read(node);
        if (!property.isWritable() || name == QLatin1String("name"))
            continue;
        const QVariant to = was.typeId() == QMetaType::Double ? QVariant(was.toDouble() + 0.37)
                          : was.typeId() == QMetaType::Int    ? QVariant(was.toInt() + 7)
                          : was.typeId() == QMetaType::QColor ? QVariant(QColor(12, 34, 56))
                          : name == QLatin1String("blendMode") ? QVariant(QStringLiteral("screen"))
                          : name == QLatin1String("motion")    ? QVariant(QStringLiteral("flight"))
                          : name == QLatin1String("shape")     ? QVariant(QStringLiteral("star"))
                                                               : was;
        QVERIFY2(property.write(node, to), property.name());
        odd.insert(name, to);
    }
    QCoreApplication::processEvents();
    QCOMPARE(litStyles(styles), QString());
    const Snapshot before = Snapshot::of(graph);

    const QList<QQuickItem *> buttons = itemsOf(styles, QStringLiteral("Button"));
    QCOMPARE(buttons.size(), 9);
    for (QQuickItem *button : buttons) {
        const QString key = button->objectName();
        QVERIFY(QMetaObject::invokeMethod(button, "click"));
        QCOMPARE(litStyles(styles), key); // and no other is the same thing
        for (auto it = odd.cbegin(); it != odd.cend(); ++it) {
            const bool same = node->property(qPrintable(it.key())) == it.value();
            if (kept.contains(it.key()))
                QVERIFY2(same, qPrintable(key + QLatin1Char(' ') + it.key()));
            else if (it.value().typeId() == QMetaType::Double || it.value().typeId() == QMetaType::Int)
                QVERIFY2(!same, qPrintable(key + QLatin1Char(' ') + it.key()));
        }
        QCoreApplication::processEvents();
        history().undo();
        QVERIFY2(Snapshot::of(graph) == before, qPrintable(key));
        QCoreApplication::processEvents();
    }
    NO_QML_WARNINGS();
}

void TestUi::aRemixSaysWhatItDoes()
{
    AudioNode *track = m_editor->nodeGraph.audioNode();
    QQuickItem *inspector = inspectorFor(track->nodeId());
    QQuickItem *note = itemsOf(inspector, QStringLiteral("InspectorNote")).value(0);
    QVERIFY(note);
    QVERIFY(!note->isVisible());

    track->setProperty("speed", 1.25);
    QTRY_VERIFY(note->isVisible());
    QCOMPARE(note->property("text").toString(), QStringLiteral("Sounds 3.9 semitones higher."));
    track->setProperty("pitch", -6.0);
    QCOMPARE(note->property("text").toString(), QStringLiteral("Sounds 2.1 semitones lower."));
    track->setProperty("pitch", 0.0);
    track->setProperty("keepPitch", true);
    QCOMPARE(note->property("text").toString(), QStringLiteral("Sounds as high as the original."));

    if (!ffmpeg::isAvailable())
        return;
    QTemporaryDir dir;
    const QString file = dir.filePath(QStringLiteral("tone.wav"));
    QProcess make;
    make.start(ffmpeg::ffmpegPath(), {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-f"),
                                      QStringLiteral("lavfi"), QStringLiteral("-i"),
                                      QStringLiteral("sine=440:d=100"), file});
    QVERIFY(make.waitForFinished());
    m_editor->audioEngine.importFile(QUrl::fromLocalFile(file));
    QTRY_COMPARE(note->property("text").toString(),
                 QStringLiteral("Sounds as high as the original. Plays in 1:20 instead of 1:40."));
    NO_QML_WARNINGS();
}

void TestUi::aSpeedCannotLeaveItsRange()
{
    AudioNode *track = m_editor->nodeGraph.audioNode();
    QQuickItem *row = rowFor(inspectorFor(track->nodeId()), QStringLiteral("speed"));
    auto *field = row->property("control").value<QQuickItem *>();
    // Further than a drag goes, and no further than there is a sound for.
    for (const auto &[typed, held] : {std::pair("3", 3.0), std::pair("0", 0.25), std::pair("100", 4.0)}) {
        QVERIFY(QMetaObject::invokeMethod(field, "pasteText", Q_ARG(QString, QString::fromLatin1(typed))));
        QCOMPARE(track->property("speed").toDouble(), held);
    }
}

void TestUi::theTimelineFitsAtAnyWidth()
{
    waitForThePanels();
    if (ffmpeg::isAvailable()) {
        // With a title longer than the panel, and the widest the button gets.
        QTemporaryDir dir;
        const QString file = dir.filePath(QString(120, u'M') + QStringLiteral(".wav"));
        QProcess make;
        make.start(ffmpeg::ffmpegPath(), {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-f"),
                                          QStringLiteral("lavfi"), QStringLiteral("-i"),
                                          QStringLiteral("sine=440:d=2"), file});
        QVERIFY(make.waitForFinished());
        m_editor->nodeGraph.audioNode()->setProperty("speed", 1.25);
        m_editor->audioEngine.importFile(QUrl::fromLocalFile(file));
        QTRY_VERIFY(m_editor->audioEngine.hasTrack());
    }
    QQuickItem *timeline = item(QStringLiteral("TimelinePanel"));
    QQuickItem *dockPanel = timeline->parentItem();
    QQuickItem holder(m_window->contentItem());
    holder.setHeight(160);
    timeline->setParentItem(&holder);
    const auto putBack = qScopeGuard([&] { timeline->setParentItem(dockPanel); });
    auto *button = timeline->findChild<QQuickItem *>(QStringLiteral("remixButton"));
    QVERIFY(button);
    if (m_editor->audioEngine.hasTrack()) {
        // The title is all there when there is room for it, and only then.
        QQuickItem *title = itemsOf(itemsOf(timeline, QStringLiteral("Tag")).value(0), QStringLiteral("Label")).value(0);
        QVERIFY(title);
        holder.setWidth(4000);
        QTRY_VERIFY2(!title->property("truncated").toBool(),
                     qPrintable(QStringLiteral("%1 wide, in a tag %2 wide, needs %3 and %4")
                                    .arg(title->width()).arg(title->parentItem()->width())
                                    .arg(title->implicitWidth()).arg(title->parentItem()->implicitWidth())));
        holder.setWidth(420);
        QTRY_VERIFY(title->property("truncated").toBool());
    }
    // 420 is the narrowest the dock makes it.
    for (const qreal width : {420.0, 539.0, 540.0, 700.0, 1400.0}) {
        holder.setWidth(width);
        QTest::qWait(30);
        QCOMPARE(timeline->width(), width);
        QList<QQuickItem *> row = button->parentItem()->childItems();
        std::sort(row.begin(), row.end(), [](QQuickItem *a, QQuickItem *b) { return a->x() < b->x(); });
        qreal last = 0;
        for (const QQuickItem *part : std::as_const(row)) {
            if (!part->isVisible() || part->width() <= 0)
                continue;
            QVERIFY2(part->x() >= last - 0.5,
                     qPrintable(QStringLiteral("%1 px wide: a %2 at %3 is over something")
                                    .arg(width).arg(qmlType(part)).arg(part->x())));
            last = part->x() + part->width();
        }
        QVERIFY2(last <= button->parentItem()->width() + 0.5,
                 qPrintable(QStringLiteral("%1 px wide: %2 > %3").arg(width).arg(last)
                                .arg(button->parentItem()->width())));
    }
    NO_QML_WARNINGS();
}

void TestUi::everyCommandWithKeysHasItsShortcut()
{
    QObject *all = commands();
    QVERIFY(all);

    QList<QObject *> listed;
    const QQmlListReference list(all, "all");
    for (qsizetype i = 0; i < list.count(); ++i)
        listed << list.at(i);

    QSet<QKeySequence> taken;
    for (int i = QObject::staticMetaObject.propertyCount(); i < all->metaObject()->propertyCount(); ++i) {
        const QMetaProperty property = all->metaObject()->property(i);
        auto *command = property.read(all).value<QObject *>();
        if (!command || qmlType(command) != QLatin1String("Command"))
            continue;
        const QVariantList keys = command->property("keys").toList();
        QCOMPARE(listed.contains(command), !keys.isEmpty());

        // Two commands on one key and Qt fires neither.
        for (const QVariant &key : keys) {
            const auto sequences = key.typeId() == QMetaType::QString
                ? QList<QKeySequence>{QKeySequence(key.toString())}
                : QKeySequence::keyBindings(QKeySequence::StandardKey(key.toInt()));
            for (const QKeySequence &sequence : sequences) {
                QVERIFY2(!taken.contains(sequence), qPrintable(sequence.toString()));
                taken << sequence;
            }
        }
    }
    QVERIFY(!taken.isEmpty());
}

void TestUi::keysTypedIntoAFieldStayThere()
{
    NodeGraph &graph = m_editor->nodeGraph;
    const int id = graph.addNode(QStringLiteral("text"), 0, 0);
    const auto rows = rowsIn(inspectorFor(id));

    // A text field, and a number field -- which is not a text input until the first key
    // turns it into one, so that first key is the dangerous one.
    for (const QString &name : {QStringLiteral("text"), QStringLiteral("posX")}) {
        for (QQuickItem *row : rows) {
            if (row->property("name") != name)
                continue;
            row->property("control").value<QQuickItem *>()->forceActiveFocus(Qt::TabFocusReason);
            QVERIFY(m_window->activeFocusItem());
            QTest::keyClick(m_window, Qt::Key_Delete);
            QTest::keyClick(m_window, Qt::Key_Space);
            QVERIFY2(graph.nodeById(id), qPrintable(name));
        }
    }
    NO_QML_WARNINGS();
}

void TestUi::deleteRemovesTheNodeOnShow()
{
    NodeGraph &graph = m_editor->nodeGraph;
    const int id = graph.addNode(QStringLiteral("text"), 0, 0);
    QVERIFY(inspectorFor(id));

    // A click on the graph is what takes the keyboard back out of a field.
    QQuickItem *canvas = item(QStringLiteral("GraphCanvas"));
    QVERIFY(canvas);
    canvas->forceActiveFocus(Qt::MouseFocusReason);
    QTest::keyClick(m_window, Qt::Key_Delete);
    QVERIFY(!graph.nodeById(id));

    // The Output is not deletable, by key or otherwise.
    const int output = nodeOfType(QStringLiteral("output"));
    QVERIFY(inspectorFor(output));
    canvas->forceActiveFocus(Qt::MouseFocusReason);
    QTest::keyClick(m_window, Qt::Key_Delete);
    QVERIFY(graph.nodeById(output));
    QTest::qWait(30);
    NO_QML_WARNINGS();
}

void TestUi::renamingOpensTheGraphPanel()
{
    const int id = m_editor->nodeGraph.addNode(QStringLiteral("text"), 0, 0);
    inspectorFor(id);
    QQuickItem *graphPanel = panel(QStringLiteral("graph"));
    QMetaObject::invokeMethod(graphPanel, "close");
    QTest::qWait(300);
    QVERIFY(!graphPanel->property("isOpen").toBool());

    panel(QStringLiteral("canvas"))->forceActiveFocus(Qt::MouseFocusReason);
    QTest::keyClick(m_window, Qt::Key_F2);
    QTest::qWait(300);
    QVERIFY(graphPanel->property("isOpen").toBool());

    // The old name is selected, so typing replaces it; Return is OK.
    for (const char letter : {'L', 'y', 'r', 'i', 'c', 's'})
        QTest::keyClick(m_window, letter);
    QTest::keyClick(m_window, Qt::Key_Return);
    QCOMPARE(m_editor->nodeGraph.nodeById(id)->property("name").toString(), QStringLiteral("Lyrics"));
    NO_QML_WARNINGS();
}

// ------------------------------------------------------------------------ undo

void TestUi::everyEditInTheInspectorIsOneUndo_data()
{
    everyPropertyHasARow_data();
}

void TestUi::everyEditInTheInspectorIsOneUndo()
{
    QFETCH(QString, type);

    NodeGraph &graph = m_editor->nodeGraph;
    const int id = nodeOfType(type);
    const auto rows = rowsIn(inspectorFor(id));
    QVERIFY(!rows.isEmpty());
    for (QQuickItem *row : rows) {
        const QByteArray name = row->property("name").toString().toLatin1();
        const Snapshot before = Snapshot::of(graph);
        changeValue(row);
        if (QTest::currentTestFailed())
            return;
        const QVariant other = row->property("held");
        QVERIFY2(Snapshot::of(graph) != before, name);
        QCoreApplication::processEvents();
        history().undo();
        QVERIFY2(Snapshot::of(graph) == before, name);

        // And one that takes its time, whatever kind of control it is: the row passes on the
        // start and the end that all of Quilt's controls announce. The move stands in for the
        // values on the way, which a check box does not have.
        auto *field = row->property("control").value<QQuickItem *>();
        QVERIFY2(QMetaObject::invokeMethod(field, "editStarted"), name);
        Node *node = graph.nodeById(id);
        node->setProperty("graphX", node->property("graphX").toDouble() + 1.0);
        QCoreApplication::processEvents();
        const QVariant old = row->property("held");
        node->setProperty(name, other);
        QVERIFY2(row->property("held") != old, name);
        QCoreApplication::processEvents();
        QVERIFY2(QMetaObject::invokeMethod(field, "editFinished", Q_ARG(bool, true)), name);
        QCoreApplication::processEvents();
        history().undo();
        QVERIFY2(Snapshot::of(graph) == before, name);
    }
    NO_QML_WARNINGS();
}

void TestUi::aDragInTheInspectorIsOneUndo()
{
    NodeGraph &graph = m_editor->nodeGraph;
    const int transform = graph.addNode(QStringLiteral("transform"), 0, 0);
    Drive *drive = graph.addDrive(graph.audioNode()->nodeId(), transform, QStringLiteral("scale"));
    drive->setProperty("quietAt", 0.3);
    drive->setProperty("loudAt", 0.8);
    QQuickItem *inspector = inspectorFor(transform);
    const Snapshot before = Snapshot::of(graph);

    // By the label, which is dragged sideways to scrub the number beside it.
    QQuickItem *row = rowFor(inspector, QStringLiteral("rotation"));
    QVERIFY(row);
    const auto along = [&](double x) { return row->mapToScene(QPointF(20 + x, 12)); };
    drag({along(0), along(10), along(20), along(30), along(40)});
    QVERIFY(graph.nodeById(transform)->property("rotation").toDouble() != 0.0);
    history().undo();
    QVERIFY(Snapshot::of(graph) == before);

    // A handle of the volume range, which is Krave's own and writes two numbers at a time.
    QQuickItem *range = itemsOf(inspector, QStringLiteral("VolumeRange")).value(0);
    auto *track = range->property("track").value<QQuickItem *>();
    const auto at = [&](double value) {
        return track->mapToScene(QPointF(value * track->width(), track->height() / 2));
    };
    drag({at(0.3), at(0.35), at(0.4), at(0.5), at(0.6)});
    QVERIFY2(qAbs(drive->quietAt() - 0.6) < 0.03, qPrintable(QString::number(drive->quietAt())));
    history().undo();
    QVERIFY(Snapshot::of(graph) == before);
    QCOMPARE(range->property("quietAt").toDouble(), 0.3);
    NO_QML_WARNINGS();
}

void TestUi::draggingACardIsOneUndo()
{
    NodeGraph &graph = m_editor->nodeGraph;
    waitForThePanels();
    QVERIFY(!history().canUndo());
    const Snapshot before = Snapshot::of(graph);
    const int id = nodeOfType(QStringLiteral("background"));

    QQuickItem *card = cardOf(id);
    QVERIFY(card);
    const QPointF rest = card->position();
    const QPointF from = card->mapToScene(QPointF(card->width() / 2, card->height() / 2));
    drag({from, from + QPointF(7, 5), from + QPointF(20, 9), from + QPointF(43, 31),
          from + QPointF(81, 58)});
    QVERIFY(Snapshot::of(graph) != before);

    history().undo();
    QVERIFY(Snapshot::of(graph) == before);
    // The snap to the grid on letting go is part of it.
    QVERIFY(!history().canUndo());
    // And the card is where its node is, not where the mouse left it.
    QCOMPARE(card->position(), rest);
    NO_QML_WARNINGS();
}

void TestUi::movingAPipeIsOneUndo_data()
{
    QTest::addColumn<double>("zoom");
    QTest::newRow("as it opens") << 0.0;
    QTest::newRow("zoomed out") << 0.5;
}

void TestUi::movingAPipeIsOneUndo()
{
    QFETCH(double, zoom);
    NodeGraph &graph = m_editor->nodeGraph;
    waitForThePanels();
    const Snapshot before = Snapshot::of(graph);
    const int background = nodeOfType(QStringLiteral("background"));
    const int spectrum = nodeOfType(QStringLiteral("spectrum"));
    const int output = nodeOfType(QStringLiteral("output"));

    QQuickItem *canvas = graphCanvas();
    const auto input = [&](int id) { return portOf(id, QStringLiteral("visual")); };
    const auto centre = [](QQuickItem *dot) {
        return dot->mapToScene(QPointF(dot->width() / 2, dot->height() / 2));
    };
    if (zoom > 0.0)
        lookAt(spectrum, zoom);

    // Off the spectrum's input and onto the output's: one pipe taken out, one put in, and the
    // one that was there replaced.
    const QPointF from = centre(input(spectrum));
    const QPointF to = centre(input(output));
    drag({from, from + QPointF(20, 20), (from + to) / 2, to - QPointF(2, 2), to});
    QCOMPARE(graph.nodeById(output)->sourceId(QStringLiteral("visual")), background);
    QCOMPARE(graph.nodeById(spectrum)->sourceId(QStringLiteral("visual")), 0);

    history().undo();
    QVERIFY(Snapshot::of(graph) == before);
    QVERIFY(!history().canUndo());
    QCOMPARE(itemsOf(canvas, QStringLiteral("EdgeLink")).size(), before.edges.size());
    QVERIFY(input(spectrum)->property("connected").toBool());
    NO_QML_WARNINGS();
}

void TestUi::ctrlZBelongsToWhateverIsBeingTyped()
{
    NodeGraph &graph = m_editor->nodeGraph;
    const int id = graph.addNode(QStringLiteral("text"), 0, 0);
    Node *node = graph.nodeById(id);
    node->setProperty("text", QStringLiteral("before"));
    QQuickItem *inspector = inspectorFor(id);
    node->setProperty("graphX", 160.0);
    QTest::qWait(20);

    const auto focus = [&](const char *setting) {
        rowFor(inspector, QString::fromLatin1(setting))
            ->property("control").value<QQuickItem *>()->forceActiveFocus(Qt::TabFocusReason);
    };
    const auto type = [this](const char *keys) {
        for (const char *key = keys; *key; ++key) {
            QTest::keyClick(m_window, *key);
            QTest::qWait(5);
        }
    };
    const auto ctrlZ = [this] {
        QTest::keyClick(m_window, Qt::Key_Z, Qt::ControlModifier);
        QTest::qWait(20);
    };

    // In the middle of a word it is the field's. The node was moved just before, and must
    // not jump back because of a typo.
    focus("text");
    type("after");
    QCOMPARE(node->property("text").toString(), QStringLiteral("after"));
    ctrlZ();
    QVERIFY(node->property("text").toString() != QStringLiteral("after"));
    QCOMPARE(node->property("graphX").toDouble(), 160.0);

    // Once it is entered it is the project's, and one step for the whole word.
    const QString named = node->name();
    focus("name");
    type("Lyrics");
    QTest::keyClick(m_window, Qt::Key_Return);
    QTest::qWait(20);
    QCOMPARE(node->name(), QStringLiteral("Lyrics"));
    const QString typed = node->property("text").toString();
    ctrlZ();
    QCOMPARE(node->name(), named);
    QCOMPARE(node->property("text").toString(), typed);
    // The project's own undo, and not the field taking its letters back, which would be
    // one more edit and leave every step before it out of reach.
    QVERIFY(history().canRedo());

    // A number field keeps the keyboard after Return, and any key would start typing in it.
    focus("posX");
    type("0.25");
    QTest::keyClick(m_window, Qt::Key_Return);
    QTest::qWait(20);
    QCOMPARE(node->property("posX").toDouble(), 0.25);
    ctrlZ();
    QCOMPARE(node->property("posX").toDouble(), 0.5);
    // Ctrl+Shift+Z, and Ctrl+Y for whoever comes from Windows.
    QTest::keyClick(m_window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
    QTest::qWait(20);
    QCOMPARE(node->property("posX").toDouble(), 0.25);
    ctrlZ();
    QTest::keyClick(m_window, Qt::Key_Y, Qt::ControlModifier);
    QTest::qWait(20);
    QCOMPARE(node->property("posX").toDouble(), 0.25);
    NO_QML_WARNINGS();
}

void TestUi::ctrlZUndoesADelete()
{
    NodeGraph &graph = m_editor->nodeGraph;
    const int separator = nodeOfType(QStringLiteral("separator"));
    const int transform = graph.addNode(QStringLiteral("transform"), 0, 0);
    QVERIFY(graph.addDrive(separator, transform, QStringLiteral("scale")));
    QVERIFY(inspectorFor(separator));
    const Snapshot before = Snapshot::of(graph);

    QQuickItem *canvas = item(QStringLiteral("GraphCanvas"));
    canvas->forceActiveFocus(Qt::MouseFocusReason);
    QTest::keyClick(m_window, Qt::Key_Delete);
    QTest::qWait(60);
    QVERIFY(!graph.nodeById(separator));
    const auto cards = itemsOf(canvas, QStringLiteral("NodeCard")).size();

    QTest::keyClick(m_window, Qt::Key_Z, Qt::ControlModifier);
    QTest::qWait(60);
    QVERIFY(Snapshot::of(graph) == before);
    QCOMPARE(itemsOf(canvas, QStringLiteral("NodeCard")).size(), cards + 1);
    QCOMPARE(itemsOf(canvas, QStringLiteral("DriveLine")).size(), 1);
    // Back on show, with its settings beside it.
    QCOMPARE(graph.selectedNodeId(), separator);
    QVERIFY(item(QStringLiteral("PropertyPanel"))->property("inspector").value<QQuickItem *>());

    QTest::keyClick(m_window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
    QTest::qWait(60);
    QVERIFY(!graph.nodeById(separator));
    NO_QML_WARNINGS();
}

/// The cards that lie on this one, itself aside.
static int cardsOn(QQuickItem *canvas, QQuickItem *card)
{
    const auto box = [](QQuickItem *item) {
        return QRectF(item->position(), item->size()).adjusted(1, 1, -1, -1);
    };
    int count = 0;
    for (QQuickItem *other : itemsOf(canvas, QStringLiteral("NodeCard")))
        count += other != card && box(other).intersects(box(card));
    return count;
}

void TestUi::ctrlCAndCtrlVCopyNodes()
{
    QGuiApplication::clipboard()->clear();
    NodeGraph &graph = m_editor->nodeGraph;
    waitForThePanels();
    QObject *paste = commands()->property("pasteNodes").value<QObject *>();
    QObject *copy = commands()->property("copyNodes").value<QObject *>();
    QVERIFY(!paste->property("enabled").toBool());

    // The Output is not to be copied.
    graph.setSelectedNodeId(nodeOfType(QStringLiteral("output")));
    QVERIFY(!copy->property("enabled").toBool());

    const int spectrum = nodeOfType(QStringLiteral("spectrum"));
    click(cardOf(spectrum));
    const Snapshot before = Snapshot::of(graph);
    QTest::keyClick(m_window, Qt::Key_C, Qt::ControlModifier);
    QVERIFY(paste->property("enabled").toBool());

    // Each selects its copy, so that the next thing is about that.
    QSet<int> seen{spectrum};
    for (int i = 0; i < 3; ++i) {
        QTest::keyClick(m_window, Qt::Key_V, Qt::ControlModifier);
        QTest::qWait(40);
        QCOMPARE(graph.count(), 6 + i);
        const int id = graph.selectedNodeId();
        QVERIFY(id && !seen.contains(id));
        seen << id;
        QVERIFY(cardOf(id));
        QCOMPARE(cardsOn(graphCanvas(), cardOf(id)), 0);
    }
    for (int i = 0; i < 3; ++i)
        history().undo();
    QVERIFY(Snapshot::of(graph) == before);
    NO_QML_WARNINGS();
}

void TestUi::aPasteFindsRoom()
{
    NodeGraph &graph = m_editor->nodeGraph;
    waitForThePanels();
    QQuickItem *canvas = graphCanvas();
    const auto inView = [&](int id) {
        QQuickItem *card = cardOf(id);
        return canvas->boundingRect().contains(card->mapRectToItem(canvas, card->boundingRect()));
    };

    for (const char *look : {"names", "small", "big"}) {
        canvas->setProperty("look", QString::fromLatin1(look));
        QTest::qWait(20);

        // All of it: how the copies lie to each other is how the originals do.
        graph.selectAll();
        const QList<int> originals = graph.selectedIds();
        trigger("copyNodes");
        trigger("pasteNodes");
        QTest::qWait(40);
        const QList<int> pasted = graph.selectedIds();
        QCOMPARE(pasted.size(), originals.size() - 2);
        QVERIFY(inView(pasted.constFirst()));
        QList<QPointF> moved;
        for (const int id : pasted) {
            QCOMPARE(cardsOn(canvas, cardOf(id)), 0);
            // The Output and the Audio node are not among them.
            for (const int old : originals) {
                if (graph.nodeById(old)->typeId() == graph.nodeById(id)->typeId())
                    moved << cardOf(id)->position() - cardOf(old)->position();
            }
        }
        for (const QPointF &by : moved)
            QVERIFY((by - moved.constFirst()).manhattanLength() < 0.01);
        QVERIFY(graph.removeNodes(pasted));

        // Copied somewhere that has since been scrolled away from.
        graph.setSelectedNodeId(nodeOfType(QStringLiteral("background")));
        trigger("copyNodes");
        QMetaObject::invokeMethod(canvas, "pan", Q_ARG(QVariant, 5000), Q_ARG(QVariant, 3000));
        QObject *content = canvas->property("content").value<QObject *>();
        const double x = content->property("x").toDouble();
        trigger("pasteNodes");
        QTest::qWait(40);
        QVERIFY(inView(graph.selectedNodeId()));
        // It came to the view, not the view to it.
        QCOMPARE(content->property("x").toDouble(), x);
        QVERIFY(graph.removeNodes(graph.selectedIds()));
        QMetaObject::invokeMethod(canvas, "fit");
    }
    NO_QML_WARNINGS();
}

void TestUi::pastingHereIsWhereTheMenuWas()
{
    QGuiApplication::clipboard()->clear();
    NodeGraph &graph = m_editor->nodeGraph;
    waitForThePanels();
    QQuickItem *canvas = graphCanvas();
    QObject *menu = declared(QStringLiteral("GraphMenu"));
    const QPointF corner = canvas->mapToScene(QPointF(200, canvas->height() - 60));
    const auto open = [&] {
        QTest::mouseClick(m_window, Qt::RightButton, {}, corner.toPoint());
        QTRY_VERIFY(menu->property("opened").toBool());
    };

    open();
    QQuickItem *here = menuItem(menu, QStringLiteral("Paste here"));
    QVERIFY(here);
    QVERIFY(!here->property("enabled").toBool());
    QMetaObject::invokeMethod(menu, "close");
    QTRY_VERIFY(!menu->property("visible").toBool());

    graph.setSelectedNodeId(nodeOfType(QStringLiteral("background")));
    trigger("copyNodes");
    open();
    click(here);
    QTRY_VERIFY(!menu->property("visible").toBool());
    QCOMPARE(graph.count(), 6);

    // To the nearest step of the grid.
    const QVariantMap look = canvas->property("metrics").toMap();
    const double zoom = canvas->property("zoom").toDouble();
    const QPointF off = cardOf(graph.selectedNodeId())->mapToScene(QPointF(0, 0)) - corner;
    QVERIFY(qAbs(off.x()) <= look.value(QStringLiteral("stepX")).toDouble() / 2 * zoom + 1);
    QVERIFY(qAbs(off.y()) <= look.value(QStringLiteral("stepY")).toDouble() / 2 * zoom + 1);
    NO_QML_WARNINGS();
}

void TestUi::ctrlCInANumberFieldIsTheNumbers()
{
    NodeGraph &graph = m_editor->nodeGraph;
    const int id = graph.addNode(QStringLiteral("text"), 0, 0);
    QQuickItem *inspector = inspectorFor(id);
    trigger("copyNodes");
    const int count = graph.count();

    // Only focused, which is how a field is left after a number has been entered.
    const auto focus = [&](const char *setting) {
        rowFor(inspector, QString::fromLatin1(setting))
            ->property("control").value<QQuickItem *>()->forceActiveFocus(Qt::TabFocusReason);
    };
    for (const char *setting : {"posX", "text"}) {
        focus(setting);
        QTest::keyClick(m_window, Qt::Key_V, Qt::ControlModifier);
        QTest::qWait(20);
        QCOMPARE(graph.count(), count);
    }
    focus("posX");
    QTest::keyClick(m_window, Qt::Key_C, Qt::ControlModifier);
    QVERIFY(QGuiApplication::clipboard()->mimeData()->hasText());
    NO_QML_WARNINGS();
}

void TestUi::portsSayWhetherTheyAreConnected()
{
    // An input with nothing in it is drawn hollow, and with a warning around it if the node
    // needs one. That has to follow the pipes however they came and went: by hand, with an
    // undo, or with a whole new project, whose cards are there before its pipes are.
    NodeGraph &graph = m_editor->nodeGraph;
    QQuickItem *canvas = item(QStringLiteral("GraphCanvas"));
    const auto wrong = [&]() -> QString {
        const auto dots = itemsOf(canvas, QStringLiteral("PortDot"));
        for (QQuickItem *dot : dots) {
            const auto *node = dot->property("node").value<Node *>();
            if (!dot->isVisible() || !node || dot->property("isOutput").toBool())
                continue;
            const QString port
                = dot->property("port").toMap().value(QStringLiteral("name")).toString();
            if (dot->property("connected").toBool() != (node->sourceId(port) != 0))
                return node->name() + QLatin1Char('.') + port;
        }
        return dots.isEmpty() ? QStringLiteral("no ports at all") : QString();
    };
    QTest::qWait(30);
    QCOMPARE(wrong(), QString());

    m_editor->project.newProject();
    QTest::qWait(30);
    QCOMPARE(wrong(), QString());

    const int separator = nodeOfType(QStringLiteral("separator"));
    QVERIFY(graph.removeNode(separator));
    QTest::qWait(30);
    QCOMPARE(wrong(), QString());
    history().undo();
    QTest::qWait(30);
    QCOMPARE(wrong(), QString());
    graph.unlink(separator, QStringLiteral("audio"));
    QCOMPARE(wrong(), QString());
    NO_QML_WARNINGS();
}

void TestUi::undoIsOffDuringAnExport()
{
    auto *undo = commands()->property("undo").value<QObject *>();
    auto *redo = commands()->property("redo").value<QObject *>();
    QVERIFY(undo && redo);
    QVERIFY(!undo->property("enabled").toBool());

    Node *node = m_editor->nodeGraph.nodeById(nodeOfType(QStringLiteral("background")));
    node->setProperty("graphX", 160.0);
    QVERIFY(undo->property("enabled").toBool());
    QTest::qWait(20);
    QMetaObject::invokeMethod(undo, "trigger");
    QVERIFY(!undo->property("enabled").toBool());
    QVERIFY(redo->property("enabled").toBool());

    if (!ffmpeg::isAvailable())
        QSKIP("no ffmpeg on this machine");
    node->setProperty("graphX", 160.0);
    QTemporaryDir dir;
    const QString track = dir.filePath(QStringLiteral("tone.wav"));
    writeTone(track, 1);
    m_editor->audioEngine.importFile(QUrl::fromLocalFile(track));
    QTRY_VERIFY(m_editor->audioEngine.hasTrack());
    ExportController &exporter = m_editor->exportController;
    exporter.setProperty("width", 320);
    exporter.setProperty("height", 180);
    exporter.setProperty("videoCodec", QStringLiteral("prores"));
    if (!exporter.start(QUrl::fromLocalFile(dir.filePath(QStringLiteral("out.mov")))))
        QSKIP(qPrintable(QStringLiteral("cannot export here: ") + exporter.lastError()));
    QVERIFY(!undo->property("enabled").toBool());
    QTRY_VERIFY_WITH_TIMEOUT(!exporter.isExporting(), 60000);
    QVERIFY(undo->property("enabled").toBool());
}

// ----------------------------------------------------------------- graph panel

void TestUi::pipesAndLinksMeetTheirPorts()
{
    // Pipes are drawn from numbers and ports by the cards, in two places. Neither knows about
    // the other, so every look and every zoom level has to agree by itself.
    loadExample(QStringLiteral("syrex-visualizer.krv"));
    QQuickItem *canvas = graphCanvas();
    const auto centre = [](QQuickItem *one) {
        return one->mapToScene(one->boundingRect().center());
    };
    const auto near = [](QPointF a, QPointF b) { return QLineF(a, b).length() < 0.5; };
    const auto where = [](QPointF a, QPointF b) {
        return qPrintable(QStringLiteral("%1,%2 and %3,%4")
                              .arg(a.x()).arg(a.y()).arg(b.x()).arg(b.y()));
    };

    for (const char *look : {"names", "small", "big"}) {
        QVERIFY(canvas->setProperty("look", QString::fromLatin1(look)));
        for (const double zoom : {0.5, 1.0, 2.0}) {
            QMetaObject::invokeMethod(canvas, "zoomAt", Q_ARG(QVariant, zoom),
                                      Q_ARG(QVariant, 100), Q_ARG(QVariant, 100));
            QTest::qWait(20);
            const auto pipes = itemsOf(canvas, QStringLiteral("EdgeLink"));
            QCOMPARE(pipes.size(), m_editor->nodeGraph.connections().size());
            for (QQuickItem *pipe : pipes) {
                const QVariantMap edge = pipe->property("edge").toMap();
                const QPointF p1 = pipe->mapToScene(pipe->property("p1").toPointF());
                const QPointF p2 = pipe->mapToScene(pipe->property("p2").toPointF());
                const QPointF out = centre(portOf(edge.value(QStringLiteral("fromId")).toInt(),
                                                  QStringLiteral("out")));
                const QPointF in = centre(portOf(edge.value(QStringLiteral("toId")).toInt(),
                                                 edge.value(QStringLiteral("port")).toString()));
                QVERIFY2(near(p1, out), where(p1, out));
                QVERIFY2(near(p2, in), where(p2, in));
            }

            const auto links = itemsOf(canvas, QStringLiteral("DriveLine"));
            QVERIFY(!links.isEmpty());
            for (QQuickItem *link : links) {
                const QVariantMap line = link->property("line").toMap();
                for (const char *end : {"1", "2"}) {
                    const QByteArray p = QByteArray("p") + end;
                    const QPointF at = link->mapToScene(link->property(p).toPointF());
                    QQuickItem *card = cardOf(
                        line.value(QLatin1String(*end == '1' ? "fromId" : "toId")).toInt());
                    const QRectF box = card->mapRectToScene(card->boundingRect());
                    const QPointF left(box.left(), box.center().y());
                    const QPointF right(box.right(), box.center().y());
                    QVERIFY2(near(at, left) || near(at, right), where(at, left));
                }
            }
        }
    }
    NO_QML_WARNINGS();
}

void TestUi::looksAndZoomLeaveTheProjectAlone()
{
    const QDir examples(QStringLiteral(MV_EXAMPLES_DIR));
    const QStringList files = examples.entryList({QStringLiteral("*.krv")}, QDir::Files);
    QVERIFY(!files.isEmpty());
    QQuickItem *canvas = graphCanvas();
    for (const QString &file : files) {
        loadExample(file);
        const Snapshot before = Snapshot::of(m_editor->nodeGraph);
        for (const char *look : {"small", "big", "names"}) {
            QVERIFY(canvas->setProperty("look", QString::fromLatin1(look)));
            for (const char *view : {"fit", "zoomToFull", "fit"})
                QVERIFY(QMetaObject::invokeMethod(canvas, view));
            wheel(canvas->mapToScene(canvas->boundingRect().center()), {0, 240},
                  Qt::ControlModifier);
        }
        QVERIFY2(Snapshot::of(m_editor->nodeGraph) == before, qPrintable(file));
        QVERIFY2(!m_editor->project.isModified(), qPrintable(file));
        QVERIFY2(!history().canUndo(), qPrintable(file));
    }
    NO_QML_WARNINGS();
}

void TestUi::openingAProjectFitsIt()
{
    const QDir examples(QStringLiteral(MV_EXAMPLES_DIR));
    QQuickItem *canvas = graphCanvas();
    auto *content = canvas->property("content").value<QQuickItem *>();
    const auto outside = [&]() -> QString {
        const auto cards = itemsOf(canvas, QStringLiteral("NodeCard"));
        for (QQuickItem *card : cards) {
            if (!canvas->boundingRect().contains(
                    card->mapRectToItem(canvas, card->boundingRect())))
                return card->property("node").value<Node *>()->name();
        }
        return cards.isEmpty() ? QStringLiteral("no cards") : QString();
    };
    const auto zoom = [canvas] { return canvas->property("zoom").toDouble(); };

    // The one that is there when the editor starts, before there was any size to fit it to.
    waitForThePanels();
    QCOMPARE(outside(), QString());
    for (const QString &file : examples.entryList({QStringLiteral("*.krv")}, QDir::Files)) {
        // Whatever the view was left at.
        wheel(canvas->mapToScene(QPointF(50, 50)), {0, 360}, Qt::ControlModifier);
        loadExample(file);
        QVERIFY2(outside().isEmpty(), qPrintable(file + QLatin1Char(' ') + outside()));
        QVERIFY2(zoom() <= 1.25, qPrintable(file));
    }

    // Until somebody moves the view, it stays fitted. The panel is still settling when a
    // project opens, and gets another size when it is popped out.
    const double before = zoom();
    const double width = canvas->width();
    m_window->resize(1300, 700);
    QTRY_VERIFY(canvas->width() != width);
    waitForThePanels();
    QCOMPARE(outside(), QString());
    QVERIFY(zoom() != before);

    wheel(canvas->mapToScene(QPointF(50, 50)), {0, -120});
    const QPointF moved = content->position();
    m_window->resize(1500, 940);
    QTRY_COMPARE(canvas->width(), width);
    waitForThePanels();
    QCOMPARE(content->position(), moved);
    NO_QML_WARNINGS();
}

void TestUi::ctrlScrollZoomsAroundThePointer()
{
    waitForThePanels();
    QQuickItem *canvas = graphCanvas();
    auto *content = canvas->property("content").value<QQuickItem *>();
    QMetaObject::invokeMethod(canvas, "zoomToFull");
    const auto zoom = [canvas] { return canvas->property("zoom").toDouble(); };
    QCOMPARE(zoom(), 1.0);

    // Over a card, which must not keep the wheel for itself.
    QQuickItem *card = cardOf(nodeOfType(QStringLiteral("spectrum")));
    const QPointF pointer
        = card->mapToScene(card->boundingRect().center() + QPointF(17, 3)).toPoint();
    const QPointF under = content->mapFromScene(pointer);
    wheel(pointer, {0, 120}, Qt::ControlModifier);
    QVERIFY2(qAbs(zoom() - 1.2) < 0.01, qPrintable(QString::number(zoom())));
    QVERIFY(QLineF(content->mapFromScene(pointer), under).length() < 0.01);
    wheel(pointer, {0, -120}, Qt::ControlModifier);
    QVERIFY(qAbs(zoom() - 1.0) < 0.001);

    // At either end it stops, and does not slide away instead.
    for (const auto &[angle, end] : {std::pair(1200, 2.5), std::pair(-2400, 0.2)}) {
        wheel(pointer, {0, angle}, Qt::ControlModifier);
        QCOMPARE(zoom(), end);
        const QPointF there = content->position();
        wheel(pointer, {0, angle}, Qt::ControlModifier);
        QCOMPARE(zoom(), end);
        QCOMPARE(content->position(), there);
    }
    NO_QML_WARNINGS();
}

void TestUi::scrollingMovesTheView()
{
    waitForThePanels();
    QQuickItem *canvas = graphCanvas();
    auto *content = canvas->property("content").value<QQuickItem *>();
    const QPointF pointer = canvas->mapToScene(QPointF(40, 40));
    const auto moved = [&](QPoint angle, Qt::KeyboardModifiers modifiers) {
        const QPointF before = content->position();
        wheel(pointer, angle, modifiers);
        return content->position() - before;
    };

    const QPointF down = moved({0, -120}, Qt::NoModifier);
    QVERIFY2(down.x() == 0.0 && down.y() < 0.0,
             qPrintable(QStringLiteral("%1,%2").arg(down.x()).arg(down.y())));
    const QPointF right = moved({0, -120}, Qt::ShiftModifier);
    QVERIFY(right.x() < 0.0 && right.y() == 0.0);
    QCOMPARE(right.x(), down.y());
    // A trackpad's own sideways scroll, and the platforms that turn Shift+wheel into one
    // before it gets here: the same distance, not twice it.
    QCOMPARE(moved({-120, 0}, Qt::NoModifier), right);
    QCOMPARE(moved({-120, 0}, Qt::ShiftModifier), right);

    // The middle button takes hold of the view, also with a card under it.
    const int id = nodeOfType(QStringLiteral("spectrum"));
    QMetaObject::invokeMethod(canvas, "fit");
    m_editor->nodeGraph.setSelectedNodeId(0);
    const Snapshot before = Snapshot::of(m_editor->nodeGraph);
    QQuickItem *card = cardOf(id);
    const QPoint from = card->mapToScene(card->boundingRect().center()).toPoint();
    const QPointF start = content->position();
    QTest::mousePress(m_window, Qt::MiddleButton, {}, from);
    QTest::mouseMove(m_window, from + QPoint(20, 10));
    QTest::qWait(20);
    QTest::mouseMove(m_window, from + QPoint(60, -25));
    QTest::mouseRelease(m_window, Qt::MiddleButton, {}, from + QPoint(60, -25));
    QCOMPARE(content->position() - start, QPointF(60, -25));
    QVERIFY(Snapshot::of(m_editor->nodeGraph) == before);
    QVERIFY(m_editor->nodeGraph.selectedIds().isEmpty());
    NO_QML_WARNINGS();
}

void TestUi::aCardCanBeGrabbedAtAnyZoom()
{
    // The ports keep their reach on screen while the card between them shrinks to six pixels.
    NodeGraph &graph = m_editor->nodeGraph;
    const int id = nodeOfType(QStringLiteral("spectrum"));
    QQuickItem *canvas = graphCanvas();
    waitForThePanels();
    for (const double zoom : {0.2, 0.5, 1.0, 2.5}) {
        lookAt(id, zoom);
        graph.setSelectedNodeId(0);
        QQuickItem *card = cardOf(id);
        const QPoint centre = card->mapToScene(card->boundingRect().center()).toPoint();
        QTest::mousePress(m_window, Qt::LeftButton, {}, centre);
        QVERIFY2(!canvas->property("linking").toBool(), qPrintable(QString::number(zoom)));
        QCOMPARE(graph.selectedNodeId(), id);
        QTest::mouseRelease(m_window, Qt::LeftButton, {}, centre);
        QTest::qWait(20);
    }

    // And a port that is four pixels across can still be hit from beside it.
    lookAt(id, 0.5);
    const QPointF port = portOf(id, QStringLiteral("out"))->mapToScene(QPointF(0, 0));
    for (const QPointF &off : {QPointF(0, 0), QPointF(7, 0), QPointF(-7, 1), QPointF(0, 6)}) {
        const QPoint at = (port + off).toPoint();
        QTest::mousePress(m_window, Qt::LeftButton, {}, at);
        QVERIFY2(canvas->property("linking").toBool(),
                 qPrintable(QStringLiteral("%1,%2").arg(off.x()).arg(off.y())));
        QTest::mouseRelease(m_window, Qt::LeftButton, {}, at);
        QTest::qWait(20);
        QVERIFY(!canvas->property("linking").toBool());
    }
    NO_QML_WARNINGS();
}

void TestUi::namesStayReadable()
{
    const int id = nodeOfType(QStringLiteral("spectrum"));
    waitForThePanels();
    const auto name = [&]() -> QQuickItem * {
        return cardOf(id)->property("nameLabel").value<QQuickItem *>();
    };
    QVERIFY(name());
    for (const double zoom : {0.35, 0.5, 0.8, 1.0, 2.0}) {
        lookAt(id, zoom);
        const double size = name()->property("font").value<QFont>().pixelSize() * zoom;
        QVERIFY2(size >= 8.5 && size < 23, qPrintable(QStringLiteral("%1: %2").arg(zoom).arg(size)));
        QVERIFY(name()->isVisible());
    }
    // Two lines where there is room for two, and never past the edge of the card.
    Node *node = m_editor->nodeGraph.nodeById(id);
    node->setProperty("name", QStringLiteral("Low mids: sway to the side and back"));
    for (const double zoom : {0.35, 0.5, 0.71, 0.8, 1.0, 1.25}) {
        lookAt(id, zoom);
        const int lines = name()->property("lineCount").toInt();
        QCOMPARE(lines, zoom < 0.7 ? 1 : 2);
        if (lines > 1)
            QVERIFY2(name()->property("lineHeight").toDouble() * lines <= cardOf(id)->height() - 2,
                     qPrintable(QString::number(zoom)));
    }
    // Six pixels high. A name there would be a smear, or stick out of its card.
    lookAt(id, 0.2);
    QVERIFY(!name()->isVisible());
    NO_QML_WARNINGS();
}

void TestUi::aBoxSelectsWhatItTouches()
{
    NodeGraph &graph = m_editor->nodeGraph;
    waitForThePanels();
    const int background = nodeOfType(QStringLiteral("background"));
    const int separator = nodeOfType(QStringLiteral("separator"));
    const int audio = nodeOfType(QStringLiteral("audio"));
    // These two in a column of their own, with the rest to the left of them.
    int row = 0;
    for (const int id : {audio, background, separator, nodeOfType(QStringLiteral("spectrum")),
                         nodeOfType(QStringLiteral("output"))}) {
        const bool apart = id == background || id == separator;
        graph.nodeById(id)->setProperty("graphX", apart ? 264.0 : 40.0);
        graph.nodeById(id)->setProperty("graphY", 40.0 + 150.0 * row++);
    }
    QMetaObject::invokeMethod(graphCanvas(), "fit");
    QTest::qWait(30);
    const auto box = [this](int id) {
        return cardOf(id)->mapRectToScene(cardOf(id)->boundingRect());
    };
    const auto selected = [&] {
        const QList<int> ids = graph.selectedIds();
        return QSet<int>(ids.begin(), ids.end());
    };
    graph.setSelectedNodeId(audio);
    const Snapshot before = Snapshot::of(graph);

    // From beside them to just inside the second: touching a card is enough.
    const QRectF both = box(background).united(box(separator));
    QVERIFY(!both.adjusted(-10, -5, 10, 5).intersects(box(audio)));
    const QPointF topLeft = both.topLeft() - QPointF(8, 4);
    const QPointF bottomRight = both.bottomRight() + QPointF(8, 4) - QPointF(40, 12);

    QSignalSpy changes(&graph, &NodeGraph::selectionChanged);
    drag({topLeft, topLeft + QPointF(20, 5), both.center(), bottomRight});
    QCOMPARE(selected(), QSet<int>({background, separator}));
    // Once, when it is let go: the settings on show would otherwise be built and thrown away
    // for every card the box runs over.
    QCOMPARE(changes.size(), 1);

    // The other way round, right to left and upwards.
    graph.setSelectedNodeId(0);
    drag({bottomRight + QPointF(0, 12), both.center(), topLeft + QPointF(10, 10)});
    QCOMPARE(selected(), QSet<int>({background, separator}));

    // With Shift the ones there were stay.
    graph.setSelectedNodeId(audio);
    drag({topLeft, both.center(), bottomRight}, Qt::ShiftModifier);
    QCOMPARE(selected(), QSet<int>({audio, background, separator}));

    // The cards say so while it is being drawn, and a box that is given up changes nothing.
    graph.setSelectedNodeId(audio);
    QTest::mousePress(m_window, Qt::LeftButton, {}, topLeft.toPoint());
    QTest::mouseMove(m_window, both.center().toPoint());
    QTest::qWait(20);
    QVERIFY(cardOf(background)->property("selected").toBool());
    QVERIFY(!cardOf(audio)->property("selected").toBool());
    QTest::keyClick(m_window, Qt::Key_Escape);
    QVERIFY(!cardOf(background)->property("selected").toBool());
    QTest::mouseRelease(m_window, Qt::LeftButton, {}, both.center().toPoint());
    QTest::qWait(20);
    QCOMPARE(selected(), QSet<int>{audio});

    // Esc, and a click on nothing, select nothing.
    QTest::keyClick(m_window, Qt::Key_Escape);
    QVERIFY(selected().isEmpty());
    graph.selectAll();
    QTest::mouseClick(m_window, Qt::LeftButton, {}, topLeft.toPoint());
    QVERIFY(selected().isEmpty());
    // None of it was an edit.
    QVERIFY(Snapshot::of(graph) == before);
    NO_QML_WARNINGS();
}

void TestUi::ctrlClickAddsAndTakesOut()
{
    NodeGraph &graph = m_editor->nodeGraph;
    waitForThePanels();
    const int background = nodeOfType(QStringLiteral("background"));
    const int separator = nodeOfType(QStringLiteral("separator"));
    const auto clickWith = [this](int id, Qt::KeyboardModifiers modifiers) {
        QQuickItem *card = cardOf(id);
        QTest::mouseClick(m_window, Qt::LeftButton, modifiers,
                          card->mapToScene(card->boundingRect().center()).toPoint());
        QTest::qWait(20);
    };
    clickWith(background, Qt::NoModifier);
    for (const Qt::KeyboardModifier modifier : {Qt::ControlModifier, Qt::ShiftModifier}) {
        clickWith(separator, modifier);
        QCOMPARE(graph.selectedIds(), QList<int>({background, separator}));
        clickWith(separator, modifier);
        QCOMPARE(graph.selectedIds(), QList<int>{background});
    }
    // Down to none.
    clickWith(background, Qt::ControlModifier);
    QVERIFY(graph.selectedIds().isEmpty());
    NO_QML_WARNINGS();
}

void TestUi::clickingOneOfSeveralSelectsIt()
{
    // Not on the press: that may be the start of moving them all.
    NodeGraph &graph = m_editor->nodeGraph;
    waitForThePanels();
    graph.selectAll();
    const int id = nodeOfType(QStringLiteral("spectrum"));
    const QPoint at = cardOf(id)->mapToScene(cardOf(id)->boundingRect().center()).toPoint();
    QTest::mousePress(m_window, Qt::LeftButton, {}, at);
    QCOMPARE(graph.selectedIds().size(), graph.count());
    QTest::mouseRelease(m_window, Qt::LeftButton, {}, at);
    QCOMPARE(graph.selectedIds(), QList<int>{id});
    NO_QML_WARNINGS();
}

void TestUi::aSelectionMovesTogether()
{
    NodeGraph &graph = m_editor->nodeGraph;
    waitForThePanels();
    const int held = nodeOfType(QStringLiteral("spectrum"));
    const QList<int> moved{nodeOfType(QStringLiteral("background")), held,
                           nodeOfType(QStringLiteral("output"))};
    // Neither on the grid nor lined up with each other.
    graph.nodeById(moved.at(0))->setProperty("graphX", 47.3);
    graph.nodeById(moved.at(2))->setProperty("graphY", 511.9);
    QTest::qWait(20);
    const auto positions = [&] {
        QHash<int, QPointF> at;
        for (const Node *node : graph.nodes())
            at.insert(node->nodeId(), {node->property("graphX").toDouble(),
                                       node->property("graphY").toDouble()});
        return at;
    };
    const auto before = positions();
    const Snapshot state = Snapshot::of(graph);
    graph.setSelectedIds(moved);

    QSignalSpy topology(&graph, &NodeGraph::topologyChanged);
    QQuickItem *card = cardOf(held);
    const QPointF from = card->mapToScene(card->boundingRect().center());
    drag({from, from + QPointF(12, 3), from + QPointF(55, 48), from + QPointF(97, 81)});

    const auto after = positions();
    const QPointF by = after.value(held) - before.value(held);
    QVERIFY(by.x() > 0 && by.y() > 0);
    for (const Node *node : graph.nodes()) {
        const int id = node->nodeId();
        const QPointF went = after.value(id) - before.value(id);
        const QPointF expected = moved.contains(id) ? by : QPointF(0, 0);
        QVERIFY2(QLineF(went, expected).length() < 1e-6, qPrintable(node->name()));
    }
    // The one that was held is on the grid.
    const QVariantMap look = graphCanvas()->property("metrics").toMap();
    for (const double steps : {card->x() / look.value(QStringLiteral("stepX")).toDouble(),
                               card->y() / look.value(QStringLiteral("stepY")).toDouble()})
        QVERIFY2(qAbs(steps - std::round(steps)) < 1e-6, qPrintable(QString::number(steps)));
    QCOMPARE(topology.size(), 0);
    QCOMPARE(graph.selectedIds().size(), 3);

    history().undo();
    QVERIFY(Snapshot::of(graph) == state);
    NO_QML_WARNINGS();
}

void TestUi::aClickMovesNothing()
{
    // Not onto the grid either, and not by the pixel or two a hand moves while it clicks.
    NodeGraph &graph = m_editor->nodeGraph;
    waitForThePanels();
    const int id = nodeOfType(QStringLiteral("spectrum"));
    graph.nodeById(id)->setProperty("graphX", 51.7);
    QTest::qWait(20);
    const Snapshot before = Snapshot::of(graph);
    const QPointF at = cardOf(id)->mapToScene(cardOf(id)->boundingRect().center());
    drag({at, at + QPointF(1, 1), at + QPointF(2, 1), at + QPointF(1, 0)});
    QVERIFY(Snapshot::of(graph) == before);
    QCOMPARE(graph.selectedNodeId(), id);
    NO_QML_WARNINGS();
}

void TestUi::aDragSurvivesItsNodeGoing()
{
    NodeGraph &graph = m_editor->nodeGraph;
    waitForThePanels();
    QQuickItem *canvas = graphCanvas();
    const int other = nodeOfType(QStringLiteral("background"));

    // By Delete, by an undo of the node's own making, and with two in hand of which only one
    // goes; and the same with a pipe being pulled out of it.
    for (const char *how : {"delete", "undo", "one of two", "pipe"}) {
        const bool pipe = qstrcmp(how, "pipe") == 0;
        QTest::qWait(20);
        const int id = graph.addNode(QStringLiteral("text"), 40, 900);
        QMetaObject::invokeMethod(canvas, "fit");
        QTest::qWait(40);
        graph.setSelectedNodeId(id);
        if (qstrcmp(how, "one of two") == 0)
            graph.setSelectedIds({id, other});

        QQuickItem *hold = pipe ? portOf(id, QStringLiteral("out")) : cardOf(id);
        const QPoint from = hold->mapToScene(hold->boundingRect().center()).toPoint();
        QTest::mousePress(m_window, Qt::LeftButton, {}, from);
        QTest::mouseMove(m_window, from + QPoint(10, -10));
        QTest::qWait(20);
        QTest::mouseMove(m_window, from + QPoint(20, -20));
        QTest::qWait(20);
        QCOMPARE(canvas->property("linking").toBool(), pipe);

        if (qstrcmp(how, "undo") == 0) {
            history().undo(); // the move so far
            history().undo(); // the node
        } else {
            QVERIFY(graph.removeNode(id));
        }
        QVERIFY2(!graph.nodeById(id), how);
        QTest::qWait(40);
        QVERIFY2(!canvas->property("linking").toBool(), how);
        const Snapshot gone = Snapshot::of(graph);
        QTest::mouseMove(m_window, from + QPoint(40, -40));
        QTest::qWait(20);
        QTest::mouseRelease(m_window, Qt::LeftButton, {}, from + QPoint(40, -40));
        QTest::qWait(20);
        QVERIFY2(Snapshot::of(graph) == gone, how);

        // And the next one is a drag like any other, and one step to undo.
        const QPointF at = cardOf(other)->mapToScene(cardOf(other)->boundingRect().center());
        drag({at, at + QPointF(15, 9), at + QPointF(80, 60)});
        QVERIFY2(Snapshot::of(graph) != gone, how);
        history().undo();
        QVERIFY2(Snapshot::of(graph) == gone, how);
    }
    NO_QML_WARNINGS();
}

void TestUi::theBackgroundMenuDoesWhatItSays()
{
    NodeGraph &graph = m_editor->nodeGraph;
    waitForThePanels();
    QQuickItem *canvas = graphCanvas();
    canvas->setProperty("look", QStringLiteral("names")); // small enough to fit at the limit
    QObject *settings = graphSingleton("GraphSettings");
    QVERIFY(settings);
    QObject *menu = declared(QStringLiteral("GraphMenu"));
    QVERIFY(menu);
    const auto rightClick = [this](QPointF at) {
        QTest::mouseClick(m_window, Qt::RightButton, {}, at.toPoint());
        QTest::qWait(40);
    };
    const QPointF empty = canvas->mapToScene(QPointF(9, 60));
    const auto choose = [&](const QString &text) {
        rightClick(empty);
        QTRY_VERIFY(menu->property("opened").toBool());
        click(menuItem(menu, text));
        QTRY_VERIFY(!menu->property("visible").toBool());
    };

    // Not on a card: what is in it is about the background.
    QQuickItem *card = cardOf(nodeOfType(QStringLiteral("spectrum")));
    rightClick(card->mapToScene(card->boundingRect().center()));
    QVERIFY(!menu->property("visible").toBool());

    for (const auto &[text, name, first] :
         {std::tuple("Snap to grid", "snap", true), std::tuple("Squared pipes", "squaredPipes", false),
          std::tuple("Overview map", "overviewMap", true)}) {
        QCOMPARE(settings->property(name).toBool(), first);
        for (const bool expected : {!first, first}) {
            choose(QString::fromLatin1(text));
            QCOMPARE(settings->property(name).toBool(), expected);
            QCOMPARE(menuItem(menu, QString::fromLatin1(text))->property("checked").toBool(),
                     expected);
        }
    }

    choose(QStringLiteral("Zoom to 100%"));
    QCOMPARE(canvas->property("zoom").toDouble(), 1.0);
    choose(QStringLiteral("Fit all"));
    QCOMPARE(canvas->property("zoom").toDouble(), 1.25);

    // A new node, where the menu was opened and not in the middle of the view.
    const QPointF corner = canvas->mapToScene(QPointF(200, canvas->height() - 60));
    rightClick(corner);
    QTRY_VERIFY(menu->property("opened").toBool());
    QQuickItem *add = menuItem(menu, QStringLiteral("Add node"));
    QVERIFY(add);
    click(add);
    QObject *types = add->property("subMenu").value<QObject *>();
    QVERIFY(types);
    QTRY_VERIFY(types->property("opened").toBool());
    const int before = graph.count();
    click(menuItem(types, QStringLiteral("Text")));
    QCOMPARE(graph.count(), before + 1);
    // A click while it is still fading out only finishes that.
    QTRY_VERIFY(!menu->property("visible").toBool() && !types->property("visible").toBool());
    const int added = graph.selectedNodeId();
    QCOMPARE(graph.nodeById(added)->typeId(), QStringLiteral("text"));
    // To the nearest step of the grid.
    const QVariantMap look = canvas->property("metrics").toMap();
    const QPointF off = cardOf(added)->mapToScene(QPointF(0, 0)) - corner;
    QVERIFY2(qAbs(off.x()) <= look.value(QStringLiteral("stepX")).toDouble() / 2 * 1.25 + 1
                 && qAbs(off.y()) <= look.value(QStringLiteral("stepY")).toDouble() / 2 * 1.25 + 1,
             qPrintable(QStringLiteral("%1,%2").arg(off.x()).arg(off.y())));

    graph.nodeById(added)->setProperty("graphX", 3000.0);
    choose(QStringLiteral("Arrange in rows"));
    QVERIFY(graph.nodeById(added)->property("graphX").toDouble() < 1000.0);
    NO_QML_WARNINGS();
}

void TestUi::graphSettingsAreRemembered()
{
    for (const char *name : {"snap", "squaredPipes", "overviewMap"}) {
        const bool first = graphSingleton("GraphSettings")->property(name).toBool();
        QVERIFY(graphSingleton("GraphSettings")->setProperty(name, !first));
        open();
        QCOMPARE(graphSingleton("GraphSettings")->property(name).toBool(), !first);
    }
    // On this computer, and not in the project.
    QVERIFY(!m_editor->project.isModified());
    NO_QML_WARNINGS();
}

void TestUi::snappingCanBeTurnedOff()
{
    NodeGraph &graph = m_editor->nodeGraph;
    waitForThePanels();
    QMetaObject::invokeMethod(graphCanvas(), "zoomToFull");
    graphSingleton("GraphSettings")->setProperty("snap", false);
    const int id = nodeOfType(QStringLiteral("spectrum"));
    QQuickItem *card = cardOf(id);
    const QPointF rest = card->position();
    const QPointF from = card->mapToScene(card->boundingRect().center());
    drag({from, from + QPointF(9, 2), from + QPointF(21, 13)});
    QVERIFY(QLineF(card->position(), rest + QPointF(21, 13)).length() < 0.01);

    // Nor is a new one put anywhere but where it was asked for.
    const QPointF asked(133, 77);
    QMetaObject::invokeMethod(item(QStringLiteral("NodeGraphPanel")), "addNodeAt",
                              Q_ARG(QVariant, QStringLiteral("text")), Q_ARG(QVariant, asked));
    QTest::qWait(20);
    QQuickItem *added = cardOf(graph.selectedNodeId());
    QVERIFY(QLineF(added->mapToItem(graphCanvas(), QPointF(0, 0)), asked).length() < 0.01);
    NO_QML_WARNINGS();
}

void TestUi::squaredPipesGoStraightDownIntoTheirPorts()
{
    QObject *layout = graphSingleton("GraphLayout");
    const QVariant look = layout->property("looks").toMap().value(QStringLiteral("names"));
    const QPointF from(100, 50);
    // Below, right below, barely below, level, above, and above in the same column.
    for (const QPointF &to : {QPointF(300, 200), QPointF(100, 200), QPointF(180, 63),
                              QPointF(400, 50), QPointF(-80, -90), QPointF(100, -200)}) {
        QVariant path;
        QVERIFY(QMetaObject::invokeMethod(layout, "pipePath", Q_RETURN_ARG(QVariant, path),
                                          Q_ARG(QVariant, from), Q_ARG(QVariant, to),
                                          Q_ARG(QVariant, true), Q_ARG(QVariant, look)));
        const QStringList words = path.toString().split(QLatin1Char(' '), Qt::SkipEmptyParts);
        const auto point = [&words](int i) {
            return QPointF(words.value(i).toDouble(), words.value(i + 1).toDouble());
        };
        QCOMPARE(point(1), from);
        QPointF at = from;
        QList<QPointF> lines;
        for (int i = 3; i < words.size();) {
            const bool corner = words.at(i) == QLatin1String("Q");
            QVERIFY2(corner || words.at(i) == QLatin1String("L"), qPrintable(path.toString()));
            const QPointF next = point(corner ? i + 3 : i + 1);
            if (!corner && next != at)
                lines << next - at;
            at = next;
            i += corner ? 5 : 3;
        }
        QCOMPARE(at, to);
        QVERIFY(!lines.isEmpty());
        for (const QPointF &line : std::as_const(lines))
            QVERIFY2(line.x() == 0.0 || line.y() == 0.0, qPrintable(path.toString()));
        // Out of the bottom of one card and into the top of the other, always.
        QVERIFY2(lines.first().x() == 0.0 && lines.first().y() > 0.0, qPrintable(path.toString()));
        QVERIFY2(lines.last().x() == 0.0 && lines.last().y() > 0.0, qPrintable(path.toString()));
    }

    // And on screen, without a word of complaint from the renderer.
    graphSingleton("GraphSettings")->setProperty("squaredPipes", true);
    loadExample(QStringLiteral("syrex-visualizer.krv"));
    const auto pipes = itemsOf(graphCanvas(), QStringLiteral("EdgeLink"));
    QVERIFY(!pipes.isEmpty());
    NO_QML_WARNINGS();
}

void TestUi::aStepOfTheGridIsAboutHalfANode()
{
    // A little more than half: two steps to the side and there is a gap between two cards.
    const QVariantMap looks = graphSingleton("GraphLayout")->property("looks").toMap();
    QCOMPARE(looks.size(), 3);
    for (auto it = looks.cbegin(); it != looks.cend(); ++it) {
        const QVariantMap look = it->toMap();
        const auto of = [&look](const char *name) {
            return look.value(QLatin1String(name)).toDouble();
        };
        const double part = of("stepX") / of("width");
        QVERIFY2(part > 0.5 && part < 0.65, qPrintable(it.key() + QString::number(part)));
        // And one down clears it, or two where the card is a high one.
        QVERIFY2(of("stepY") * 2 > of("height"), qPrintable(it.key()));
        // Arrange puts cards on it too, so one that is moved lines up with the rest again.
        QCOMPARE(std::fmod(of("column"), of("stepX")), 0.0);
        QCOMPARE(std::fmod(of("row"), of("stepY")), 0.0);
    }

    // Not only on paper.
    waitForThePanels();
    QQuickItem *canvas = graphCanvas();
    const int id = nodeOfType(QStringLiteral("spectrum"));
    for (auto it = looks.cbegin(); it != looks.cend(); ++it) {
        QMetaObject::invokeMethod(canvas, "setLook", Q_ARG(QVariant, it.key()));
        lookAt(id, 1.0);
        QQuickItem *card = cardOf(id);
        const QPointF rest = card->position();
        const QPointF step(it->toMap().value(QStringLiteral("stepX")).toDouble(),
                           it->toMap().value(QStringLiteral("stepY")).toDouble());
        const QPointF from = card->mapToScene(card->boundingRect().center());
        const QPointF by(step.x() * 0.7, step.y() * -0.6);
        drag({from, from + by / 2, from + by});
        QVERIFY2(QLineF(card->position(), rest + QPointF(step.x(), -step.y())).length() < 0.01,
                 qPrintable(it.key()));
        history().undo();
    }
    NO_QML_WARNINGS();
}

void TestUi::theSquaresLineUpWithTheCards_data()
{
    QTest::addColumn<QString>("look");
    for (const char *look : {"names", "small", "big"})
        QTest::newRow(look) << QString::fromLatin1(look);
}

void TestUi::theSquaresLineUpWithTheCards()
{
    // What makes them a grid to put nodes on and not a pattern behind them.
    QFETCH(QString, look);
    waitForThePanels();
    QQuickItem *canvas = graphCanvas();
    QQuickItem *grid = item(QStringLiteral("GraphGrid"));
    QVERIFY(grid);
    canvas->setProperty("look", look);
    m_editor->nodeGraph.autoLayout();
    for (const double zoom : {0.3, 1.0, 2.0}) {
        lookAt(nodeOfType(QStringLiteral("separator")), zoom);
        QList<double> xs;
        QList<double> ys;
        for (QQuickItem *line : itemsOf(grid, QStringLiteral("QQuickRectangle"))) {
            if (line->isVisible())
                (line->width() < line->height() ? xs : ys) << (line->width() < line->height()
                                                                   ? line->x() : line->y());
        }
        const auto onALine = [](const QList<double> &lines, double at) {
            return std::any_of(lines.begin(), lines.end(),
                               [at](double line) { return qAbs(line - at) <= 1.0; });
        };
        int seen = 0;
        for (QQuickItem *card : itemsOf(canvas, QStringLiteral("NodeCard"))) {
            const QPointF corner = card->mapToItem(canvas, QPointF(0, 0));
            if (!canvas->boundingRect().contains(corner))
                continue;
            ++seen;
            QVERIFY2(onALine(xs, corner.x()) && onALine(ys, corner.y()),
                     qPrintable(QStringLiteral("%1,%2 at %3").arg(corner.x()).arg(corner.y()).arg(zoom)));
        }
        QVERIFY(seen > 0);
    }
    NO_QML_WARNINGS();
}

void TestUi::audioLinksLightUpWithTheirNodes()
{
    // A project full of them is a web of dashed lines and labels over everything else, so they
    // stay in the background until one of their nodes is the one being looked at.
    NodeGraph &graph = m_editor->nodeGraph;
    waitForThePanels();
    const int separator = nodeOfType(QStringLiteral("separator"));
    const int background = nodeOfType(QStringLiteral("background"));
    const int transform = graph.addNode(QStringLiteral("transform"), 264, 490);
    QVERIFY(graph.addDrive(separator, transform, QStringLiteral("scale")));
    QMetaObject::invokeMethod(graphCanvas(), "fit");
    QTest::qWait(30);
    QQuickItem *line = itemsOf(graphCanvas(), QStringLiteral("DriveLine")).value(0);
    QVERIFY(line);
    QQuickItem *label = itemsOf(line, QStringLiteral("Tag")).value(0);

    graph.setSelectedNodeId(background);
    QVERIFY(!label->isVisible());
    for (const int id : {separator, transform}) {
        graph.setSelectedNodeId(id);
        QVERIFY(label->isVisible());
        graph.setSelectedNodeId(0);
        QVERIFY(!label->isVisible());
        // The same for the pointer resting on it.
        const QPoint on = cardOf(id)->mapToScene(cardOf(id)->boundingRect().center()).toPoint();
        QTest::mouseMove(m_window, on);
        QTRY_VERIFY(label->isVisible());
        QTest::mouseMove(m_window, graphCanvas()->mapToScene(QPointF(4, 4)).toPoint());
        QTRY_VERIFY(!label->isVisible());
    }

    // Readable however far out.
    graph.setSelectedNodeId(separator);
    lookAt(separator, 0.3);
    const double height = label->mapRectToScene(label->boundingRect()).height();
    QVERIFY2(height >= label->height() * 0.85, qPrintable(QString::number(height)));
    NO_QML_WARNINGS();
}

void TestUi::fAndOneAreKeys()
{
    waitForThePanels();
    QQuickItem *canvas = graphCanvas();
    const auto zoom = [canvas] { return canvas->property("zoom").toDouble(); };
    canvas->forceActiveFocus(Qt::MouseFocusReason);
    const double fitted = zoom();
    QVERIFY(fitted != 1.0);
    QTest::keyClick(m_window, Qt::Key_1);
    QCOMPARE(zoom(), 1.0);
    QTest::keyClick(m_window, Qt::Key_F);
    QCOMPARE(zoom(), fitted);

    // In a field they are a letter and a digit.
    const int id = m_editor->nodeGraph.addNode(QStringLiteral("text"), 40, 640);
    QQuickItem *inspector = inspectorFor(id);
    rowFor(inspector, QStringLiteral("text"))
        ->property("control").value<QQuickItem *>()->forceActiveFocus(Qt::TabFocusReason);
    for (const Qt::Key key : {Qt::Key_1, Qt::Key_F}) {
        QTest::keyClick(m_window, key);
        QTest::qWait(10);
    }
    QCOMPARE(m_editor->nodeGraph.nodeById(id)->property("text").toString().toLower(),
             QStringLiteral("1f"));
    QCOMPARE(zoom(), fitted);
    NO_QML_WARNINGS();
}

void TestUi::theMapShowsOnlyWhenSomethingIsOutOfView()
{
    loadExample(QStringLiteral("syrex-visualizer.krv"));
    waitForThePanels();
    QQuickItem *canvas = graphCanvas();
    QQuickItem *map = item(QStringLiteral("OverviewMap"));
    QVERIFY(map);
    QVERIFY(!map->isVisible());

    QMetaObject::invokeMethod(canvas, "zoomToFull");
    QVERIFY(map->isVisible());
    // A corner of the panel at most, whatever shape the project has.
    QVERIFY(map->width() <= 170 && map->height() <= 140);
    QVERIFY(canvas->boundingRect().contains(map->mapRectToItem(canvas, map->boundingRect())));

    QObject *settings = graphSingleton("GraphSettings");
    settings->setProperty("overviewMap", false);
    QVERIFY(!map->isVisible());
    settings->setProperty("overviewMap", true);
    QMetaObject::invokeMethod(canvas, "fit");
    QVERIFY(!map->isVisible());

    // A node carried out of sight brings it, and so does one that is added there.
    Node *node = m_editor->nodeGraph.nodeById(nodeOfType(QStringLiteral("text")));
    const double x = node->property("graphX").toDouble();
    node->setProperty("graphX", x + 6000.0);
    QTRY_VERIFY(map->isVisible());
    node->setProperty("graphX", x);
    QTRY_VERIFY(!map->isVisible());
    NO_QML_WARNINGS();
}

void TestUi::theMapMovesTheView()
{
    loadExample(QStringLiteral("syrex-visualizer.krv"));
    waitForThePanels();
    NodeGraph &graph = m_editor->nodeGraph;
    QQuickItem *canvas = graphCanvas();
    QQuickItem *map = item(QStringLiteral("OverviewMap"));
    QVERIFY(map);
    QMetaObject::invokeMethod(canvas, "zoomToFull");
    QList<QQuickItem *> blocks;
    for (QQuickItem *child : map->childItems()) {
        if (child->property("node").value<Node *>())
            blocks << child;
    }
    QCOMPARE(blocks.size(), graph.count());
    const Snapshot before = Snapshot::of(graph);

    const auto middleOf = [&](QQuickItem *block) {
        QQuickItem *card = cardOf(block->property("node").value<Node *>()->nodeId());
        return card->mapToItem(canvas, card->boundingRect().center());
    };
    // Each block is where its card is: pressing it puts that card in the middle.
    for (int i : {0, 5, int(blocks.size()) - 1}) {
        click(blocks.at(i));
        const double off = QLineF(middleOf(blocks.at(i)), canvas->boundingRect().center()).length();
        // A pixel on the map is several on the graph.
        QVERIFY2(off < 12, qPrintable(QString::number(off)));
    }

    // Dragging on it carries the view along, and past its edge as well.
    const auto on = [](QQuickItem *block) {
        return block->mapToScene(block->boundingRect().center());
    };
    drag({on(blocks.at(0)), (on(blocks.at(0)) + on(blocks.last())) / 2, on(blocks.last())});
    QVERIFY(QLineF(middleOf(blocks.last()), canvas->boundingRect().center()).length() < 12);
    QCOMPARE(canvas->property("zoom").toDouble(), 1.0);

    // Selected ones stand out, and nothing done here has touched the project.
    const int id = blocks.at(3)->property("node").value<Node *>()->nodeId();
    const QColor plain = blocks.at(3)->property("color").value<QColor>();
    graph.setSelectedIds({id});
    QVERIFY(blocks.at(3)->property("color").value<QColor>() != plain);
    QVERIFY(Snapshot::of(graph) == before);
    NO_QML_WARNINGS();
}

// ------------------------------------------------------------- unsaved changes

void TestUi::leavingAsksOnlyWhenThereAreChanges()
{
    QObject *dialog = declared(QStringLiteral("UnsavedDialog"));
    QVERIFY(dialog);
    // Quitting for real would end the test program along with the editor.
    QObject::disconnect(m_engine.get(), &QQmlEngine::quit, nullptr, nullptr);
    QSignalSpy quit(m_engine.get(), &QQmlEngine::quit);
    Node *node = m_editor->nodeGraph.nodeById(nodeOfType(QStringLiteral("background")));

    trigger("newProject");
    QVERIFY(!dialog->property("visible").toBool());
    trigger("quit");
    QVERIFY(!dialog->property("visible").toBool());
    QCOMPARE(quit.size(), 1);
    quit.clear();
    open(); // that editor believes it is on its way out
    QObject::disconnect(m_engine.get(), &QQmlEngine::quit, nullptr, nullptr);
    QSignalSpy quitAgain(m_engine.get(), &QQmlEngine::quit);
    dialog = declared(QStringLiteral("UnsavedDialog"));

    node = m_editor->nodeGraph.nodeById(nodeOfType(QStringLiteral("background")));
    node->setProperty("graphX", 160.0);
    for (const char *command : {"newProject", "open", "quit"}) {
        trigger(command);
        QVERIFY2(dialog->property("visible").toBool(), command);
        answer("cancel");
        if (QTest::currentTestFailed())
            return;
        QCOMPARE(m_editor->nodeGraph.nodeById(node->nodeId()), node);
        QCOMPARE(node->property("graphX").toDouble(), 160.0);
        QVERIFY2(m_editor->project.isModified(), command);
    }
    QCOMPARE(quitAgain.size(), 0);

    // The window's own cross, and Esc for an answer.
    m_window->close();
    QTRY_VERIFY(dialog->property("opened").toBool());
    QVERIFY(m_window->isVisible());
    QTest::keyClick(m_window, Qt::Key_Escape);
    QTRY_VERIFY(!dialog->property("visible").toBool());
    QVERIFY(m_window->isVisible());
    QCOMPARE(node->property("graphX").toDouble(), 160.0);

    // Undone, there is nothing to lose.
    QTest::qWait(20);
    history().undo();
    m_window->close();
    QVERIFY(!dialog->property("visible").toBool());
    QVERIFY(!m_window->isVisible());
    NO_QML_WARNINGS();
}

void TestUi::dontSaveGoesOn()
{
    QObject::disconnect(m_engine.get(), &QQmlEngine::quit, nullptr, nullptr);
    QSignalSpy quit(m_engine.get(), &QQmlEngine::quit);
    const int text = m_editor->nodeGraph.addNode(QStringLiteral("text"), 0, 0);
    trigger("newProject");
    QVERIFY(m_editor->nodeGraph.nodeById(text));
    answer("discard");
    QVERIFY(!m_editor->nodeGraph.nodeById(text));
    QVERIFY(!m_editor->project.isModified());

    m_editor->nodeGraph.addNode(QStringLiteral("text"), 0, 0);
    trigger("quit");
    QCOMPARE(quit.size(), 0);
    answer("discard");
    QCOMPARE(quit.size(), 1);

    open();
    m_editor->nodeGraph.addNode(QStringLiteral("text"), 0, 0);
    m_window->close();
    QVERIFY(m_window->isVisible());
    answer("discard");
    QTRY_VERIFY(!m_window->isVisible());
    NO_QML_WARNINGS();
}

void TestUi::saveSavesAndGoesOn()
{
    QTemporaryDir dir;
    const QUrl file = QUrl::fromLocalFile(dir.filePath(QStringLiteral("mine.krv")));
    QVERIFY(m_editor->project.save(file));
    const int text = m_editor->nodeGraph.addNode(QStringLiteral("text"), 0, 0);

    trigger("newProject");
    // Return is Save, the one answer that loses nothing.
    QObject *dialog = declared(QStringLiteral("UnsavedDialog"));
    QTRY_VERIFY(dialog->property("opened").toBool());
    QTest::keyClick(m_window, Qt::Key_Return);
    QTRY_VERIFY(!dialog->property("visible").toBool());
    QCOMPARE(m_editor->project.filePath(), QString());
    QVERIFY(!m_editor->nodeGraph.nodeById(text));

    NodeGraph saved;
    Project reader;
    reader.setGraph(&saved);
    QVERIFY(reader.load(file));
    QVERIFY(saved.nodeById(text));
    NO_QML_WARNINGS();
}

void TestUi::savingAProjectWithNoFileAsksWhere()
{
    // The three file dialogs are of one type, so by what they are for.
    QObject *files = nullptr;
    const auto objects = m_window->findChildren<QObject *>();
    for (QObject *object : objects) {
        if (object->property("defaultSuffix").toString() == QLatin1String("krv"))
            files = object;
    }
    QVERIFY(files);
    // What a desktop's own dialog does when a file has been picked in it. The one Qt draws
    // where there is none cannot be told a name: it takes what is in its text field.
    const auto pick = [files](const QString &path) {
        files->setProperty("selectedFile", QUrl::fromLocalFile(path));
        QCOMPARE(files->property("selectedFile").toUrl(), QUrl::fromLocalFile(path));
        QMetaObject::invokeMethod(files, "accepted");
        QMetaObject::invokeMethod(files, "close");
    };
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("mine.krv"));
    const int text = m_editor->nodeGraph.addNode(QStringLiteral("text"), 0, 0);

    // Backing out of that one backs out of the whole thing.
    trigger("newProject");
    answer("save");
    QTRY_VERIFY(files->property("visible").toBool());
    QMetaObject::invokeMethod(files, "reject");
    QTRY_VERIFY(!files->property("visible").toBool());
    QVERIFY(m_editor->nodeGraph.nodeById(text));
    QVERIFY(m_editor->project.isModified());

    // And is not remembered by the next save, which is only a save.
    trigger("saveAs");
    pick(path);
    QTRY_VERIFY(QFile::exists(path));
    QVERIFY(m_editor->nodeGraph.nodeById(text));

    m_editor->project.newProject();
    const int another = m_editor->nodeGraph.addNode(QStringLiteral("text"), 0, 0);
    trigger("newProject");
    answer("save");
    QTRY_VERIFY(files->property("visible").toBool());
    QVERIFY(m_editor->nodeGraph.nodeById(another));
    pick(dir.filePath(QStringLiteral("b.krv")));
    QTRY_VERIFY(!m_editor->nodeGraph.nodeById(another));
    QVERIFY(QFile::exists(dir.filePath(QStringLiteral("b.krv"))));
    QVERIFY(!m_editor->project.isModified());
}

void TestUi::projectsCalledMvprojCanStillBeOpened()
{
    // What a .krv was called before. The dialog is what decides: load() takes any name.
    QStringList open;
    QStringList save;
    const auto objects = m_window->findChildren<QObject *>();
    for (QObject *object : objects) {
        const QString title = object->property("title").toString();
        if (title == QLatin1String("Open visualizer project"))
            open = object->property("nameFilters").toStringList();
        else if (title == QLatin1String("Save visualizer project"))
            save = object->property("nameFilters").toStringList();
    }
    QCOMPARE(open.size(), 1);
    QVERIFY2(open.first().contains(QLatin1String("*.krv ")), qPrintable(open.first()));
    QVERIFY2(open.first().contains(QLatin1String("*.mvproj ")), qPrintable(open.first()));
    QCOMPARE(save, QStringList{QStringLiteral("Visualizer projects (*.krv)")});

    // And a save writes it back where it was, rather than leaving a second one beside it.
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("old.mvproj"));
    QVERIFY(m_editor->project.save(QUrl::fromLocalFile(path)));
    QVERIFY(m_editor->project.load(QUrl::fromLocalFile(path)));
    m_editor->nodeGraph.addNode(QStringLiteral("text"), 0, 0);
    trigger("save");
    QVERIFY(!m_editor->project.isModified());
    QCOMPARE(QDir(dir.path()).entryList(QDir::Files), QStringList{QStringLiteral("old.mvproj")});
}

void TestUi::aSaveThatFailsLeavesTheProject()
{
    QTemporaryDir dir;
    QVERIFY(m_editor->project.save(
        QUrl::fromLocalFile(dir.filePath(QStringLiteral("mine.krv")))));
    const int text = m_editor->nodeGraph.addNode(QStringLiteral("text"), 0, 0);
    QVERIFY(dir.remove());

    trigger("newProject");
    answer("save");
    QObject *note = declared(QStringLiteral("NoteDialog"));
    QVERIFY(note);
    QTRY_VERIFY(note->property("opened").toBool());
    QVERIFY(!note->property("message").toString().isEmpty());
    QVERIFY(m_editor->nodeGraph.nodeById(text));
    QVERIFY(m_editor->project.isModified());
    NO_QML_WARNINGS();
}

// ---------------------------------------------------------------------- panels

void TestUi::closedPanelsCanBeBroughtBack()
{
    const QStringList closable{QStringLiteral("graph"), QStringLiteral("properties"),
                               QStringLiteral("timeline")};
    for (const QString &id : closable) {
        QVERIFY(panel(id)->property("closable").toBool());
        QMetaObject::invokeMethod(panel(id), "close");
    }
    QVERIFY(!panel(QStringLiteral("canvas"))->property("closable").toBool());
    QTest::qWait(400);

    // The next launch comes up the way this one was left: nothing but the canvas.
    open();
    for (const QString &id : closable)
        QVERIFY2(!panel(id)->property("isOpen").toBool(), qPrintable(id));
    QVERIFY(panel(QStringLiteral("canvas"))->property("isOpen").toBool());

    // Adding a node needs the graph, and brings it back by itself.
    const int before = m_editor->nodeGraph.count();
    QMetaObject::invokeMethod(item(QStringLiteral("EditorTitleBar")), "addNodeRequested",
                              Q_ARG(QString, QStringLiteral("text")));
    QCOMPARE(m_editor->nodeGraph.count(), before + 1);
    QVERIFY(panel(QStringLiteral("graph"))->property("isOpen").toBool());

    // And the View menu's reset brings back the rest.
    QMetaObject::invokeMethod(item(QStringLiteral("DockArea")), "resetLayout");
    QTest::qWait(400);
    for (const QString &id : closable)
        QVERIFY2(panel(id)->property("isOpen").toBool(), qPrintable(id));
    NO_QML_WARNINGS();
}

void TestUi::theCanvasSurvivesBeingPoppedOut()
{
    // The blur node is the one with textures and shaders of its own, which do not move
    // between windows by themselves.
    const QString example = QStringLiteral(MV_EXAMPLES_DIR "/arc-bars.krv");
    QVERIFY(m_editor->project.load(QUrl::fromLocalFile(example)));
    // Its picture is not in the repository, and would be asked for again for the cards.
    for (Node *node : m_editor->nodeGraph.nodes()) {
        if (node->typeId() == QLatin1String("image"))
            node->setProperty("source", QUrl());
    }
    QTest::qWait(60);
    takeMessages();

    QQuickItem *stagePanel = panel(QStringLiteral("canvas"));
    QQuickItem *canvas = itemsOf(stagePanel, QStringLiteral("VisualizerCanvas")).value(0);
    QVERIFY(canvas);

    QMetaObject::invokeMethod(stagePanel, "popOut");
    QTRY_VERIFY(stagePanel->property("isPoppedOut").toBool());
    QQuickWindow *window = stagePanel->window();
    QVERIFY(window && window != m_window);
    QTest::qWait(200);
    QCOMPARE(canvas->window(), window);
    QVERIFY(canvas->width() > 50 && canvas->height() > 50);

    // It has the shortcuts too.
    const int id = m_editor->nodeGraph.addNode(QStringLiteral("text"), 0, 0);
    m_editor->nodeGraph.setSelectedNodeId(id);
    window->requestActivate();
    QVERIFY(QTest::qWaitForWindowActive(window));
    QTest::keyClick(window, Qt::Key_Delete);
    QVERIFY(!m_editor->nodeGraph.nodeById(id));

    // Closing the window puts the panel back rather than taking the canvas with it.
    window->close();
    QTRY_VERIFY(!stagePanel->property("isPoppedOut").toBool());
    QTRY_COMPARE(canvas->window(), m_window);
    QVERIFY(stagePanel->property("isOpen").toBool());
    QTest::qWait(200);
    NO_QML_WARNINGS();
}

void TestUi::poppedOutPanelsAreLockedDuringAnExport()
{
    if (!ffmpeg::isAvailable())
        QSKIP("no ffmpeg on this machine");

    // Two seconds of a rising tone. Something has to be playing for there to be an export.
    QTemporaryDir dir;
    const QString track = dir.filePath(QStringLiteral("tone.wav"));
    writeTone(track, 2);
    m_editor->audioEngine.importFile(QUrl::fromLocalFile(track));
    QTRY_VERIFY(m_editor->audioEngine.hasTrack());

    QQuickItem *graphPanel = panel(QStringLiteral("graph"));
    QMetaObject::invokeMethod(graphPanel, "popOut");
    QTRY_VERIFY(graphPanel->property("isPoppedOut").toBool());
    QQuickItem *graph = itemsOf(graphPanel, QStringLiteral("NodeGraphPanel")).value(0);
    QVERIFY(graph && graph->isEnabled());

    const int id = m_editor->nodeGraph.addNode(QStringLiteral("text"), 0, 0);
    m_editor->nodeGraph.setSelectedNodeId(id);

    ExportController &exporter = m_editor->exportController;
    exporter.setProperty("width", 320);
    exporter.setProperty("height", 180);
    // What the dialog offers first, on any ffmpeg that can make it.
    const bool h264 = !ffmpeg::h264Arguments(18, QSize(320, 180)).isEmpty();
    exporter.setProperty("videoCodec", h264 ? QStringLiteral("h264") : QStringLiteral("prores"));
    const QString output = dir.filePath(h264 ? QStringLiteral("out.mp4") : QStringLiteral("out.mov"));
    if (!exporter.start(QUrl::fromLocalFile(output)))
        QSKIP(qPrintable(QStringLiteral("cannot export here: ") + exporter.lastError()));
    QVERIFY(exporter.isExporting());

    // The dialog covers the main window only. This one is not behind it.
    QVERIFY(!graph->isEnabled());
    QTest::keyClick(graphPanel->window(), Qt::Key_Delete);
    QVERIFY(m_editor->nodeGraph.nodeById(id));

    QTRY_VERIFY_WITH_TIMEOUT(!exporter.isExporting(), 60000);
    QCOMPARE(exporter.lastError(), QString());
    QVERIFY(QFile(output).size() > 1000);
    QVERIFY(graph->isEnabled());
    NO_QML_WARNINGS();
}

/// A full disk, say. The exporter stops rendering while ffmpeg catches up, and an ffmpeg
/// that is gone never does: that used to leave the dialog at "Rendering…" for good.
void TestUi::anExportEndsWhenFfmpegDies()
{
#ifdef Q_OS_WIN
    QSKIP("the stand-in ffmpeg is a shell script");
#endif
    if (!ffmpeg::isAvailable())
        QSKIP("no ffmpeg on this machine");

    QTemporaryDir dir;
    const QString track = dir.filePath(QStringLiteral("tone.wav"));
    writeTone(track, 2);
    m_editor->audioEngine.importFile(QUrl::fromLocalFile(track));
    QTRY_VERIFY(m_editor->audioEngine.hasTrack());

    // Reads nothing, so that the exporter is waiting by the time it dies.
    const QString script = dir.filePath(QStringLiteral("ffmpeg"));
    QFile file(script);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("#!/bin/sh\nsleep 1\necho 'No space left on device' >&2\nexit 1\n");
    file.close();
    QVERIFY(file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
    qputenv("MV_FFMPEG", script.toUtf8());
    ffmpeg::resetCache();
    const auto restore = qScopeGuard([] {
        qunsetenv("MV_FFMPEG");
        ffmpeg::resetCache();
    });

    ExportController &exporter = m_editor->exportController;
    exporter.setProperty("width", 1280);
    exporter.setProperty("height", 720);
    exporter.setProperty("videoCodec", QStringLiteral("prores"));
    if (!exporter.start(QUrl::fromLocalFile(dir.filePath(QStringLiteral("out.mov")))))
        QSKIP(qPrintable(QStringLiteral("cannot export here: ") + exporter.lastError()));

    QTRY_VERIFY_WITH_TIMEOUT(!exporter.isExporting(), 10000);
    QVERIFY2(exporter.lastError().contains(QStringLiteral("No space left on device")),
             qPrintable(exporter.lastError()));
    NO_QML_WARNINGS();
}

void TestUi::anExportCarriesTheRemix_data()
{
    QTest::addColumn<double>("speed");
    QTest::addColumn<QString>("codec");
    QTest::newRow("remixed, ProRes") << 2.0 << QStringLiteral("prores");
    QTest::newRow("remixed, H.264") << 2.0 << QStringLiteral("h264");
    QTest::newRow("as it is") << 1.0 << QStringLiteral("prores");
}

void TestUi::anExportCarriesTheRemix()
{
    QFETCH(double, speed);
    QFETCH(QString, codec);
    if (!ffmpeg::isAvailable())
        QSKIP("no ffmpeg on this machine");

    // Two seconds of 440 Hz and two of 880. Twice as fast that is 880, then 1760.
    QTemporaryDir dir;
    const QString track = dir.filePath(QStringLiteral("tone.wav"));
    QProcess make;
    make.start(ffmpeg::ffmpegPath(),
               {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-f"),
                QStringLiteral("lavfi"), QStringLiteral("-i"),
                QStringLiteral("aevalsrc=0.4*sin(2*PI*440*t*(1+gte(t\\,2))):s=48000:d=4"), track});
    QVERIFY(make.waitForFinished());
    AudioEngine &audio = m_editor->audioEngine;
    audio.importFile(QUrl::fromLocalFile(track));
    QTRY_VERIFY(audio.hasTrack());

    // And exported at once, without waiting for it to be heard.
    m_editor->nodeGraph.audioNode()->setProperty("speed", speed);
    ExportController &exporter = m_editor->exportController;
    exporter.setProperty("width", 320);
    exporter.setProperty("height", 180);
    exporter.setProperty("videoCodec", codec);
    const QString video = dir.filePath(QStringLiteral("out.") + exporter.suggestedExtension());
    if (!exporter.start(QUrl::fromLocalFile(video)))
        QSKIP(qPrintable(QStringLiteral("cannot export here: ") + exporter.lastError()));
    QCOMPARE(exporter.totalFrames(), int(std::ceil(4.0 / speed * 30)));
    QSignalSpy finished(&exporter, &ExportController::finished);
    QTRY_VERIFY_WITH_TIMEOUT(!exporter.isExporting(), 60000);
    QVERIFY2(finished.value(0).value(0).toBool(), qPrintable(exporter.lastError()));

    // Read back the way any track is.
    AudioEngine heard;
    heard.importFile(QUrl::fromLocalFile(video));
    QTRY_VERIFY(heard.hasTrack());
    const double length = 4.0 / speed;
    QVERIFY2(std::abs(heard.duration() - length) < 0.1, qPrintable(QString::number(heard.duration())));
    const auto pitchAt = [&heard](double from) {
        const QVector<float> &samples = heard.buffer().samples();
        const int channels = heard.buffer().channels();
        int crossings = 0;
        for (int i = int(from * 48000); i < int((from + 0.5) * 48000); ++i)
            crossings += samples.at(i * channels) < 0 && samples.at((i + 1) * channels) >= 0;
        return crossings / 0.5;
    };
    QVERIFY2(std::abs(pitchAt(length * 0.1) - 440 * speed) < 6, qPrintable(QString::number(pitchAt(length * 0.1))));
    QVERIFY2(std::abs(pitchAt(length * 0.6) - 880 * speed) < 6, qPrintable(QString::number(pitchAt(length * 0.6))));
    NO_QML_WARNINGS();
}

// ---------------------------------------------------------------------- links

void TestUi::aLinkMovesThePictureWithoutTouchingTheProject()
{
    NodeGraph &graph = m_editor->nodeGraph;
    SpectrumEngine &engine = m_editor->spectrumEngine;
    const int transform = graph.addNode(QStringLiteral("transform"), 0, 0);
    Node *node = graph.nodeById(transform);
    Drive *drive = graph.addDrive(graph.audioNode()->nodeId(), transform, QStringLiteral("scale"));
    QVERIFY(drive);
    drive->setProperty("loudest", 1.5);
    drive->setProperty("fallMs", 300.0);

    QTemporaryDir dir;
    QVERIFY(m_editor->project.save(QUrl::fromLocalFile(dir.filePath(QStringLiteral("a.krv")))));
    QVERIFY(!m_editor->project.property("modified").toBool());

    engine.stop();
    engine.setBuffer(toneThenSilence(1));
    const auto render = [&] {
        engine.resetExportState();
        QList<qreal> seen;
        for (int f = 0; f < 20; ++f) {
            engine.renderFrameSync(0.7 + f / 30.0, 1.0 / 30.0); // across the end of the tone
            seen << node->live()->value(QStringLiteral("scale")).toReal();
        }
        return seen;
    };
    const QList<qreal> first = render();
    QVERIFY2(first.at(5) > 1.001, qPrintable(QString::number(first.at(5))));
    QVERIFY(first.last() < first.at(5));
    // From rest both times, whatever the last run left behind.
    QCOMPARE(render(), first);

    QCOMPARE(node->property("scale").toReal(), 1.0);
    QVERIFY(!m_editor->project.property("modified").toBool());
    NO_QML_WARNINGS();
}

void TestUi::aFrameFromBeforeASeekLeavesNothingBehind()
{
    // The preview's analysis runs on a thread, so at the moment of a seek there may be a
    // frame from the old position still to arrive. Taken in after the reset, it would swell
    // a link with a long fall as if the seek had not happened.
    NodeGraph &graph = m_editor->nodeGraph;
    SpectrumEngine &engine = m_editor->spectrumEngine;
    const int transform = graph.addNode(QStringLiteral("transform"), 0, 0);
    Node *node = graph.nodeById(transform);
    Drive *drive = graph.addDrive(graph.audioNode()->nodeId(), transform, QStringLiteral("scale"));
    QVERIFY(drive);
    drive->setProperty("loudest", 2.0);
    drive->setProperty("loudAt", 0.01); // one tone is quiet, measured over the whole range
    drive->setProperty("fallMs", 100000.0);
    const auto scale = [node] { return node->live()->value(QStringLiteral("scale")).toReal(); };

    engine.stop();
    engine.setBuffer(toneThenSilence(1));
    double position = 0.5;
    bool seek = false;
    engine.setTimeSource([&] {
        const double asked = position;
        if (seek) {
            // Queued from here it runs after this frame is sent off and before the result
            // of it can be delivered.
            seek = false;
            position = 1.5;
            QMetaObject::invokeMethod(&engine, [&engine] { engine.reset(); }, Qt::QueuedConnection);
        }
        return asked;
    });
    engine.start();
    QTRY_VERIFY2(scale() > 1.9, qPrintable(QString::number(graph.audioNode()->level())));

    seek = true;
    QTRY_VERIFY(!seek);
    // As long as it takes: the stale frame shows until the next one, and on a busy machine that
    // can be a while. Had it been kept, the fall from it would take a hundred seconds.
    QTRY_COMPARE(scale(), 1.0);
}

void TestUi::scrubbingKeepsThePictureMoving()
{
    // Dragging the playhead seeks on every mouse move, so there may never be a frame that
    // was not asked for before the latest one. They still have to be shown, bars and links
    // both, or the picture stands still for as long as the drag goes on.
    NodeGraph &graph = m_editor->nodeGraph;
    SpectrumEngine &engine = m_editor->spectrumEngine;
    const int transform = graph.addNode(QStringLiteral("transform"), 0, 0);
    Node *node = graph.nodeById(transform);
    Drive *drive = graph.addDrive(graph.audioNode()->nodeId(), transform, QStringLiteral("scale"));
    QVERIFY(drive);
    drive->setProperty("loudest", 2.0);
    drive->setProperty("loudAt", 0.01);

    engine.stop();
    engine.setBuffer(toneThenSilence(1));
    engine.setTimeSource([&engine] {
        // Between this frame being sent off and coming back, every time.
        QMetaObject::invokeMethod(&engine, [&engine] { engine.reset(); }, Qt::QueuedConnection);
        return 0.5;
    });
    engine.start();
    QTRY_VERIFY_WITH_TIMEOUT(graph.audioNode()->level() > 0.0, 1000);
    QTRY_VERIFY_WITH_TIMEOUT(node->live()->value(QStringLiteral("scale")).toReal() > 1.9, 1000);
    engine.stop();
    engine.setTimeSource({});
}

void TestUi::aPausedLinkHolds()
{
    NodeGraph &graph = m_editor->nodeGraph;
    SpectrumEngine &engine = m_editor->spectrumEngine;
    const int transform = graph.addNode(QStringLiteral("transform"), 0, 0);
    Node *node = graph.nodeById(transform);
    Drive *drive = graph.addDrive(graph.audioNode()->nodeId(), transform, QStringLiteral("scale"));
    QVERIFY(drive);
    drive->setProperty("loudest", 2.0);
    drive->setProperty("loudAt", 0.01);
    drive->setProperty("fallMs", 1000.0);
    const auto scale = [node] { return node->live()->value(QStringLiteral("scale")).toReal(); };
    const auto frames = [&engine](int count) {
        QSignalSpy applied(&engine, &SpectrumEngine::frameApplied);
        QTRY_VERIFY(applied.count() >= count);
    };

    // Played from the tone into the silence after it, and paused there on the way down.
    engine.stop();
    engine.setBuffer(toneThenSilence(1));
    double position = 0.6;
    engine.setTimeSource([&position] { return position = qMin(position + 0.02, 1.7); });
    engine.start();
    QTRY_COMPARE(position, 1.7);
    frames(3);
    const qreal paused = scale();
    QVERIFY2(paused > 1.2 && paused < 1.99, qPrintable(QString::number(paused)));
    frames(20);
    QCOMPARE(scale(), paused);

    // A seek is a jump and not a pause: with nothing playing it still has to get to where
    // the new place puts it, and with a slow Rise that takes more than one frame.
    drive->setProperty("riseMs", 400.0);
    engine.setTimeSource([] { return 0.5; });
    engine.reset();
    frames(2); // the first may have been on its way already
    QVERIFY2(scale() < 1.8, qPrintable(QString::number(scale())));
    QTRY_VERIFY2(scale() > 1.95, qPrintable(QString::number(scale())));
    engine.stop();
    engine.setTimeSource({});
}

void TestUi::anExportStartsFromRest()
{
    // A fall this long never ends, so anything an export inherits is still there to see.
    NodeGraph &graph = m_editor->nodeGraph;
    SpectrumEngine &engine = m_editor->spectrumEngine;
    const int transform = graph.addNode(QStringLiteral("transform"), 0, 0);
    Node *node = graph.nodeById(transform);
    Drive *drive = graph.addDrive(graph.audioNode()->nodeId(), transform, QStringLiteral("scale"));
    QVERIFY(drive);
    drive->setProperty("loudest", 2.0);
    drive->setProperty("loudAt", 0.01);
    drive->setProperty("fallMs", 100000.0);
    const auto scale = [node] { return node->live()->value(QStringLiteral("scale")).toReal(); };
    constexpr double tone = 0.5;
    constexpr double silence = 1.5;

    // The preview is loud, and its own runner stays that way.
    engine.stop();
    engine.setBuffer(toneThenSilence(1));
    engine.setTimeSource([] { return tone; });
    engine.start();
    QTRY_VERIFY(scale() > 1.9);
    engine.stop();
    engine.setTimeSource({});

    engine.resetExportState();
    engine.renderFrameSync(silence, 1.0 / 30.0);
    QCOMPARE(scale(), 1.0);

    // And so did the export before this one.
    engine.renderFrameSync(tone, 1.0 / 30.0);
    QVERIFY2(scale() > 1.9, qPrintable(QString::number(scale())));
    engine.resetExportState();
    engine.renderFrameSync(silence, 1.0 / 30.0);
    QCOMPARE(scale(), 1.0);
}

void TestUi::aWiggleGoesByTheTrackNotTheClock()
{
    NodeGraph &graph = m_editor->nodeGraph;
    SpectrumEngine &engine = m_editor->spectrumEngine;
    auto *node = qobject_cast<PlacedNode *>(
        graph.nodeById(graph.addNode(QStringLiteral("transform"), 0, 0)));
    QVERIFY(node);
    // And so do particles.
    auto *particles = qobject_cast<ParticlesNode *>(
        graph.nodeById(graph.addNode(QStringLiteral("particles"), 0, 0)));
    QVERIFY(particles);
    particles->setProperty("speed", 0.2);

    engine.stop();
    engine.setBuffer(toneThenSilence(1));
    engine.setTimeSource([] { return 1.25; });
    QSignalSpy applied(&engine, &SpectrumEngine::frameApplied);
    engine.start();
    QTRY_VERIFY(applied.count() >= 3);
    const QVector3D preview = node->wiggle();
    QVERIFY(!preview.isNull());
    QCOMPARE(particles->travel(), 0.25);

    // Paused, so it stands still.
    QSignalSpy moved(node, &PlacedNode::wiggled);
    applied.clear();
    QTRY_VERIFY(applied.count() >= 5);
    QCOMPARE(moved.count(), 0);
    engine.stop();
    engine.setTimeSource({});

    // An export finds it in the same place, whichever way it gets to that frame.
    engine.resetExportState();
    engine.renderFrameSync(0.0, 1.0 / 24.0);
    QVERIFY(node->wiggle() != preview);
    QCOMPARE(particles->travel(), 0.0);
    engine.renderFrameSync(1.25, 1.0 / 24.0);
    QCOMPARE(node->wiggle(), preview);
    QCOMPARE(particles->travel(), 0.25);
}

void TestUi::anEditShowsWhilePaused()
{
    NodeGraph &graph = m_editor->nodeGraph;
    SpectrumEngine &engine = m_editor->spectrumEngine;
    auto *node = qobject_cast<LyricsNode *>(
        graph.nodeById(graph.addNode(QStringLiteral("lyrics"), 0, 0)));
    QVERIFY(node);
    engine.stop();
    engine.setTimeSource([] { return 2.0; });
    engine.start();
    node->setProperty("lyrics", QStringLiteral("[00:01.00]once"));
    QTRY_COMPARE(node->line(), QStringLiteral("once"));
    node->setProperty("lyrics", QStringLiteral("[00:01.00]twice"));
    QTRY_COMPARE(node->line(), QStringLiteral("twice"));
    history().undo();
    QTRY_COMPARE(node->line(), QStringLiteral("once"));
    node->setProperty("delay", 3.0);
    QTRY_COMPARE(node->line(), QString());
    engine.stop();
    engine.setTimeSource({});
}

void TestUi::theLineIsTheOneBeingHeard()
{
    // The speed is set at once and heard later, when the new sound is made. In between, the line
    // has to go by what is heard, or it jumps away and back.
    if (!ffmpeg::isAvailable())
        QSKIP("no ffmpeg on this machine");
    QTemporaryDir dir;
    const QString track = dir.filePath(QStringLiteral("tone.wav"));
    QProcess make;
    make.start(ffmpeg::ffmpegPath(), {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-f"),
                                      QStringLiteral("lavfi"), QStringLiteral("-i"),
                                      QStringLiteral("sine=440:d=60"), track});
    QVERIFY(make.waitForFinished());
    AudioEngine &audio = m_editor->audioEngine;
    audio.importFile(QUrl::fromLocalFile(track));
    QTRY_VERIFY(audio.hasTrack());

    NodeGraph &graph = m_editor->nodeGraph;
    auto *node = qobject_cast<LyricsNode *>(
        graph.nodeById(graph.addNode(QStringLiteral("lyrics"), 0, 0)));
    node->setProperty("lyrics", QStringLiteral("[00:10.00]before\n[00:20.00]sung\n[00:21.00]after"));
    audio.seek(20.5);
    m_editor->spectrumEngine.start();
    QTRY_COMPARE(node->line(), QStringLiteral("sung"));

    QStringList shown;
    connect(&m_editor->spectrumEngine, &SpectrumEngine::frameApplied, node,
            [&] { shown << node->line(); });
    QSignalSpy swapped(&audio, &AudioEngine::soundChanged);
    graph.audioNode()->setProperty("speed", 1.25);
    QTRY_VERIFY(swapped.count() > 0);
    QCOMPARE(audio.speed(), 1.25);
    QVERIFY(std::abs(audio.position() - 20.5 / 1.25) < 0.01);
    const qsizetype before = shown.size();
    QTRY_VERIFY(shown.size() > before + 5);
    shown.removeDuplicates();
    QCOMPARE(shown, QStringList{QStringLiteral("sung")});
    m_editor->spectrumEngine.stop();
    NO_QML_WARNINGS();
}

void TestUi::anExportShowsTheSameLines()
{
    NodeGraph &graph = m_editor->nodeGraph;
    SpectrumEngine &engine = m_editor->spectrumEngine;
    auto *node = qobject_cast<LyricsNode *>(
        graph.nodeById(graph.addNode(QStringLiteral("lyrics"), 0, 0)));
    node->setProperty("lyrics", QStringLiteral("[00:00.50]one\n[00:01.00]two\n[00:01.60]"));
    engine.stop();
    engine.setBuffer(toneThenSilence(1), 1.25);

    // 0.4 s is half a second into the song.
    QList<double> times;
    for (int i = 0; i < 10; ++i)
        times << 0.35 + i * 0.1;
    double now = 0.0;
    engine.setTimeSource([&now] { return now; });
    QSignalSpy applied(&engine, &SpectrumEngine::frameApplied);
    QList<std::pair<QString, QList<qreal>>> preview;
    engine.start();
    for (const double time : std::as_const(times)) {
        now = time;
        applied.clear();
        QTRY_VERIFY(applied.count() >= 3);
        preview.append({node->line(), node->amounts()});
    }
    engine.stop();
    engine.setTimeSource({});
    QCOMPARE(preview.at(0).first, QString());
    QCOMPARE(preview.at(1).first, QStringLiteral("one"));
    QCOMPARE(preview.at(5).first, QStringLiteral("two"));

    engine.resetExportState();
    for (int i = 0; i < times.size(); ++i) {
        engine.renderFrameSync(times.at(i), 1.0 / 30.0);
        QCOMPARE(node->line(), preview.at(i).first);
        QCOMPARE(node->amounts(), preview.at(i).second);
    }
}

void TestUi::anExportShowsTheSameEffects()
{
    NodeGraph &graph = m_editor->nodeGraph;
    SpectrumEngine &engine = m_editor->spectrumEngine;
    auto *node = qobject_cast<TextNode *>(
        graph.nodeById(graph.addNode(QStringLiteral("text"), 0, 0)));
    QVERIFY(node);
    node->setProperty("glitchEnabled", true);
    node->setProperty("sweepEnabled", true);
    const auto shown = [node] {
        return QList<qreal>{node->glitchChance(), node->streak()} + node->glitchSlices();
    };
    engine.stop();
    // Sped up, which must not matter: these are times of the video.
    engine.setBuffer(toneThenSilence(1), 1.25);

    const QList<double> times{0.1, 0.62, 2.0, 4.3, 0.1};
    double now = 0.0;
    engine.setTimeSource([&now] { return now; });
    QSignalSpy applied(&engine, &SpectrumEngine::frameApplied);
    QList<QList<qreal>> preview;
    engine.start();
    for (const double time : times) {
        now = time;
        applied.clear();
        QTRY_VERIFY(applied.count() >= 3);
        preview.append(shown());
    }
    engine.stop();
    engine.setTimeSource({});
    QCOMPARE(preview.at(0).at(1), 0.1);
    QCOMPARE(preview.at(2).at(1), -1.0);
    QCOMPARE(preview.at(4), preview.at(0));
    QVERIFY(preview.at(1) != preview.at(0));

    engine.resetExportState();
    for (int i = 0; i < times.size(); ++i) {
        engine.renderFrameSync(times.at(i), 1.0 / 30.0);
        QCOMPARE(shown(), preview.at(i));
    }
}

void TestUi::everyDrivableSettingOffersALink_data()
{
    everyPropertyHasARow_data();
}

void TestUi::everyDrivableSettingOffersALink()
{
    QFETCH(QString, type);
    const int id = nodeOfType(type);
    QQuickItem *inspector = inspectorFor(id);
    const QStringList drivable = m_editor->nodeGraph.nodeById(id)->drivableSettings();
    auto *names = m_engine->singletonInstance<QObject *>("krave", "NodeTypes");
    QVERIFY(names);

    int offered = 0;
    for (QQuickItem *row : itemsOf(inspector, QStringLiteral("NumberRow"))) {
        const QString name = row->property("name").toString();
        QVERIFY2(row->property("drivable").isValid(), qPrintable(name));
        QCOMPARE(row->property("drivable").toBool(), drivable.contains(name));
        if (!drivable.contains(name))
            continue;
        ++offered;
        // The dashed line names a setting without the row there to read it from, so the
        // name is written down a second time. This is what keeps the two alike.
        QVariant label;
        QMetaObject::invokeMethod(names, "settingLabel", Q_RETURN_ARG(QVariant, label),
                                  Q_ARG(QVariant, name));
        QCOMPARE(label.toString(), row->property("label").toString());
    }
    QCOMPARE(offered, int(drivable.size()));
    NO_QML_WARNINGS();
}

void TestUi::theLinkButtonMakesALinkAndTheCrossRemovesIt()
{
    // The whole road, by mouse: the button on the row, a source in the menu, the cross.
    NodeGraph &graph = m_editor->nodeGraph;
    const int transform = graph.addNode(QStringLiteral("transform"), 0, 0);
    QQuickItem *inspector = inspectorFor(transform);
    QQuickItem *row = rowFor(inspector, QStringLiteral("scale"));
    QVERIFY(row);
    QCOMPARE(itemsOf(inspector, QStringLiteral("DriveRows")).size(), 0);

    click(itemsOf(row, QStringLiteral("IconButton")).value(0));
    QTest::qWait(200); // the menu fades in
    QQuickItem *root = m_window->contentItem()->parentItem() ? m_window->contentItem()->parentItem()
                                                             : m_window->contentItem();
    QQuickItem *entry = nullptr;
    for (QQuickItem *candidate : itemsOf(root, QStringLiteral("MenuItem"))) {
        if (candidate->property("text").toString().startsWith(QLatin1String("Audio")))
            entry = candidate;
    }
    QVERIFY(entry);
    click(entry);

    const Drive *drive = graph.driveFor(transform, QStringLiteral("scale"));
    QVERIFY(drive);
    QCOMPARE(drive->sourceId(), graph.audioNode()->nodeId());
    QTest::qWait(200);
    QQuickItem *rows = itemsOf(inspector, QStringLiteral("DriveRows")).value(0);
    QVERIFY(rows);

    click(itemsOf(rows, QStringLiteral("IconButton")).value(0));
    QVERIFY(graph.drives().isEmpty());
    QTest::qWait(30);
    QCOMPARE(itemsOf(inspector, QStringLiteral("DriveRows")).size(), 0);
    NO_QML_WARNINGS();
}

void TestUi::aLinkOpensUnderItsRowAndLeavesWithItsSource()
{
    NodeGraph &graph = m_editor->nodeGraph;
    const int transform = graph.addNode(QStringLiteral("transform"), 0, 0);
    const int separator = graph.addNode(QStringLiteral("separator"), 0, 0);
    QQuickItem *inspector = inspectorFor(transform);
    QQuickItem *row = rowFor(inspector, QStringLiteral("scale"));
    const double bare = row->height();

    QVERIFY(graph.addDrive(separator, transform, QStringLiteral("scale")));
    QTest::qWait(60);
    QCOMPARE(itemsOf(inspector, QStringLiteral("DriveRows")).size(), 1);
    QVERIFY(row->height() > bare);
    // Nothing is plugged into it yet, and the link has to say so.
    QQuickItem *note = itemsOf(row, QStringLiteral("InspectorNote")).value(0);
    QVERIFY(note);
    QVERIFY(note->isVisible());
    QVERIFY(graph.link(graph.audioNode()->nodeId(), separator, QStringLiteral("audio")));
    QVERIFY(!note->isVisible());

    QVERIFY(graph.removeNode(separator));
    QTest::qWait(30);
    QCOMPARE(itemsOf(inspector, QStringLiteral("DriveRows")).size(), 0);
    QCOMPARE(row->height(), bare);

    // And another project opening while a link is on show.
    QVERIFY(graph.addDrive(graph.audioNode()->nodeId(), transform, QStringLiteral("scale")));
    QTest::qWait(30);
    QCOMPARE(itemsOf(inspector, QStringLiteral("DriveRows")).size(), 1);
    m_editor->project.newProject();
    QTest::qWait(30);
    NO_QML_WARNINGS();
}

void TestUi::editingALinkReachesTheDrive()
{
    NodeGraph &graph = m_editor->nodeGraph;
    const int transform = graph.addNode(QStringLiteral("transform"), 0, 0);
    const Drive *drive =
        graph.addDrive(graph.audioNode()->nodeId(), transform, QStringLiteral("scale"));
    QQuickItem *inspector = inspectorFor(transform);
    QQuickItem *rows = itemsOf(inspector, QStringLiteral("DriveRows")).value(0);
    QVERIFY(rows);

    const struct
    {
        const char *label;
        const char *property;
        double value;
    } fields[] = {{"At loudest", "loudest", 1.12}, {"Rise", "riseMs", 15}, {"Fall", "fallMs", 200}};
    for (const auto &field : fields) {
        QQuickItem *control = nullptr;
        for (QQuickItem *row : itemsOf(rows, QStringLiteral("EditRow"))) {
            if (row->property("label").toString() == QLatin1String(field.label)) {
                control = row->property("control").value<QQuickItem *>();
                QVERIFY2(!row->property("description").toString().isEmpty(), field.label);
            }
        }
        QVERIFY2(control, field.label);
        QVERIFY(QMetaObject::invokeMethod(control, "pasteText",
                                          Q_ARG(QString, QString::number(field.value))));
        QCOMPARE(drive->property(field.property).toDouble(), field.value);
    }
    QCOMPARE(graph.nodeById(transform)->property("scale").toDouble(), 1.0);
    NO_QML_WARNINGS();
}

void TestUi::theHandlesOfAVolumeRangeCannotCross()
{
    NodeGraph &graph = m_editor->nodeGraph;
    const int transform = graph.addNode(QStringLiteral("transform"), 0, 0);
    Drive *drive = graph.addDrive(graph.audioNode()->nodeId(), transform, QStringLiteral("scale"));
    drive->setProperty("quietAt", 0.3);
    drive->setProperty("loudAt", 0.8);
    QQuickItem *range =
        itemsOf(inspectorFor(transform), QStringLiteral("VolumeRange")).value(0);
    QVERIFY(range);

    const auto move = [&](const char *handle, double to) {
        QMetaObject::invokeMethod(range, handle, Q_ARG(QVariant, to));
        return QList<double>{drive->quietAt(), drive->loudAt()};
    };
    QCOMPARE(move("moveQuiet", 0.4), QList<double>({0.4, 0.8}));
    QCOMPARE(move("moveQuiet", 0.9), QList<double>({0.8, 0.8}));
    QCOMPARE(move("moveLoud", 0.1), QList<double>({0.8, 0.8}));
    QCOMPARE(move("moveQuiet", -1.0), QList<double>({0.0, 0.8}));
    QCOMPARE(move("moveLoud", 7.0), QList<double>({0.0, 1.0}));

    // By mouse: a press takes the nearer of the two handles.
    QQuickItem *track = range->property("track").value<QQuickItem *>();
    QVERIFY(track);
    const auto at = [&](double value) {
        return track->mapToScene(QPointF(value * track->width(), track->height() / 2)).toPoint();
    };
    QTest::mousePress(m_window, Qt::LeftButton, {}, at(0.1));
    QTest::mouseMove(m_window, at(0.25));
    QTest::mouseRelease(m_window, Qt::LeftButton, {}, at(0.25));
    QVERIFY2(qAbs(drive->quietAt() - 0.25) < 0.03, qPrintable(QString::number(drive->quietAt())));
    QCOMPARE(drive->loudAt(), 1.0);

    // Both at the top end, where only one of them has anywhere to go.
    drive->setProperty("quietAt", 1.0);
    QTest::mousePress(m_window, Qt::LeftButton, {}, at(1.0) - QPoint(1, 0));
    QTest::mouseMove(m_window, at(0.5));
    QTest::mouseRelease(m_window, Qt::LeftButton, {}, at(0.5));
    QVERIFY2(qAbs(drive->quietAt() - 0.5) < 0.03, qPrintable(QString::number(drive->quietAt())));
    NO_QML_WARNINGS();
}

void TestUi::sourcesWithOneNameCanBeToldApart()
{
    NodeGraph &graph = m_editor->nodeGraph;
    const double ranges[2][2] = {{-72, 150}, {200, 900}};
    QList<int> ids{graph.audioNode()->nodeId()};
    // The one a new project comes with is not part of this.
    graph.removeNode(nodeOfType(QStringLiteral("separator")));
    for (const auto &range : ranges) {
        const int id = graph.addNode(QStringLiteral("separator"), 0, 0);
        graph.nodeById(id)->setName(QStringLiteral("Bass"));
        graph.nodeById(id)->setProperty("minHz", range[0]);
        graph.nodeById(id)->setProperty("maxHz", range[1]);
        ids << id;
    }

    QQmlComponent component(m_engine.get());
    component.loadFromModule("krave", "SourceMenu");
    const std::unique_ptr<QObject> menu(component.create());
    QVERIFY2(menu, qPrintable(component.errorString()));
    QMetaObject::invokeMethod(menu.get(), "refresh");

    QStringList texts;
    QList<int> offered;
    const QVariantList sources = menu->property("sources").toList();
    for (const QVariant &source : sources) {
        texts << source.toMap().value(QStringLiteral("text")).toString();
        offered << source.toMap().value(QStringLiteral("id")).toInt();
    }
    QCOMPARE(offered, ids);
    QCOMPARE(texts, QStringList({QStringLiteral("Audio · whole track"),
                                 QStringLiteral("Bass · 0–150 Hz"),
                                 QStringLiteral("Bass · 200–900 Hz")}));
    NO_QML_WARNINGS();
}

void TestUi::dashedLinesFollowTheirNodes()
{
    NodeGraph &graph = m_editor->nodeGraph;
    graphCanvas()->setProperty("look", QStringLiteral("names"));
    // Well below the nodes a new project has, so that only these two are in play.
    const int separator = graph.addNode(QStringLiteral("separator"), 0, 2000);
    const int transform = graph.addNode(QStringLiteral("transform"), 640, 2080);
    Drive *scale = graph.addDrive(separator, transform, QStringLiteral("scale"));
    QVERIFY(scale);
    QVERIFY(graph.addDrive(separator, transform, QStringLiteral("rotation")));
    QVERIFY(graph.addDrive(separator, transform, QStringLiteral("offsetY")));
    QTest::qWait(60);

    QQuickItem *canvas = item(QStringLiteral("GraphCanvas"));
    const auto lines = [canvas] { return itemsOf(canvas, QStringLiteral("DriveLine")); };
    QCOMPARE(lines().size(), 1);
    QQuickItem *line = lines().constFirst();
    QCOMPARE(line->property("text").toString(), QStringLiteral("scale, rotation +1"));

    // The line follows a node being dragged. Halfway along, it moves half as far. A column is
    // 224 in the project and 128 on screen.
    QMetaObject::invokeMethod(canvas, "zoomToFull");
    QQuickItem *label = itemsOf(line, QStringLiteral("Tag")).value(0);
    QVERIFY(label);
    const auto centre = [&] { return label->mapToItem(canvas, label->boundingRect().center()); };
    const QPointF before = centre();
    graph.nodeById(transform)->setProperty("graphX", 720.0);
    QVERIFY(qAbs(centre().x() - before.x() - 80 * 128.0 / 224 / 2) < 0.01);
    QCOMPARE(centre().y(), before.y());

    // Editing a link does not rebuild its line, or it would flicker under a slider.
    scale->setProperty("loudest", 1.5);
    QTest::qWait(30);
    QCOMPARE(lines().value(0), line);

    // Clicking the label shows the node that is being moved.
    graph.setSelectedNodeId(separator);
    lookAt(transform, 0.5);
    click(label);
    QCOMPARE(graph.selectedNodeId(), transform);

    // Side by side there is no room for a label between two cards, and they are drawn over
    // it. It has to be somewhere it can be read and clicked.
    graph.nodeById(transform)->setProperty("graphX", 224.0);
    graph.nodeById(transform)->setProperty("graphY", 2000.0);
    const QRectF labelBox = label->mapRectToItem(canvas, label->boundingRect());
    for (QQuickItem *card : itemsOf(canvas, QStringLiteral("NodeCard"))) {
        const QRectF cardBox = card->mapRectToItem(canvas, card->boundingRect());
        QVERIFY2(!cardBox.intersects(labelBox),
                 qPrintable(card->property("node").value<Node *>()->name()));
    }

    // Gone with the last of its drives.
    for (const char *setting : {"scale", "rotation", "offsetY"})
        graph.removeDrive(transform, QString::fromLatin1(setting));
    QTest::qWait(30);
    QCOMPARE(lines().size(), 0);
    NO_QML_WARNINGS();
}

void TestUi::cardsGetPictures()
{
    NEEDS_A_DISPLAY();
    NodeGraph &graph = m_editor->nodeGraph;
    ElementPictures &pictures = m_editor->elementPictures;
    const int fill = graph.addNode(QStringLiteral("background"), 0, 0);
    const int text = graph.addNode(QStringLiteral("text"), 0, 0);
    graph.nodeById(fill)->setProperty("color", QColor(Qt::red));
    QVERIFY(graph.link(fill, text, QStringLiteral("visual")));
    QVERIFY(graph.link(text, graph.outputNode()->nodeId(), QStringLiteral("visual")));

    const QPoint middle(ElementPictures::kCardPicture.width() / 2,
                        ElementPictures::kCardPicture.height() / 2);
    pictures.want(fill, true);
    QTRY_VERIFY(!pictureOf(fill).isNull());
    QCOMPARE(pictureOf(fill).pixelColor(middle), QColor(Qt::red));
    QVERIFY(!pictures.isAbsent(fill));

    // An edit shows, on a hidden node as well.
    graph.nodeById(fill)->setProperty("color", QColor(Qt::blue));
    QTRY_COMPARE(pictureOf(fill).pixelColor(middle), QColor(Qt::blue));
    graph.nodeById(fill)->setProperty("layerVisible", false);
    QTRY_VERIFY(pictures.isAbsent(fill));
    graph.nodeById(fill)->setProperty("color", QColor(Qt::green));
    QTRY_COMPARE(pictureOf(fill).pixelColor(middle), QColor(Qt::green));

    // And on one that is not connected at all.
    graph.nodeById(fill)->setProperty("layerVisible", true);
    QTRY_VERIFY(!pictures.isAbsent(fill));
    graph.unlink(text, QStringLiteral("visual"));
    QTRY_VERIFY(pictures.isAbsent(fill));
    graph.nodeById(fill)->setProperty("color", QColor(Qt::yellow));
    QTRY_COMPARE(pictureOf(fill).pixelColor(middle), QColor(Qt::yellow));

    // Nothing moves any more, so nothing is copied any more.
    const QObject *taker = item(QStringLiteral("PictureTaker"));
    QVERIFY(taker);
    QTRY_VERIFY(!taker->property("busy").toBool() && !taker->property("due").toBool());
    const int taken = taker->property("taken").toInt();
    QTest::qWait(1200);
    QCOMPARE(taker->property("taken").toInt(), taken);
    NO_QML_WARNINGS();
}

void TestUi::picturesComeFromACanvasNobodySees()
{
    NEEDS_A_DISPLAY();
    NodeGraph &graph = m_editor->nodeGraph;
    const int fill = graph.addNode(QStringLiteral("background"), 0, 0);
    graph.nodeById(fill)->setProperty("color", QColor(Qt::red));
    QVERIFY(graph.link(fill, graph.outputNode()->nodeId(), QStringLiteral("visual")));
    m_editor->elementPictures.want(fill, true);
    const QPoint middle(ElementPictures::kCardPicture.width() / 2,
                        ElementPictures::kCardPicture.height() / 2);
    const auto shows = [&](Qt::GlobalColor colour) {
        const QImage picture = pictureOf(fill);
        return !picture.isNull() && picture.pixelColor(middle) == QColor(colour);
    };
    QTRY_VERIFY(shows(Qt::red));

    // Behind another tab.
    QQuickItem *stage = item(QStringLiteral("CanvasStage"));
    stage->setVisible(false);
    graph.nodeById(fill)->setProperty("color", QColor(Qt::blue));
    QTRY_VERIFY(shows(Qt::blue));
    stage->setVisible(true);

    // In a window of its own, which it moves to with a copy under way.
    QQuickItem *canvasPanel = panel(QStringLiteral("canvas"));
    graph.nodeById(fill)->setProperty("color", QColor(Qt::green));
    QMetaObject::invokeMethod(canvasPanel, "popOut");
    QTRY_VERIFY(canvasPanel->property("isPoppedOut").toBool());
    QTRY_VERIFY(shows(Qt::green));
    graph.nodeById(fill)->setProperty("color", QColor(Qt::yellow));
    QTRY_VERIFY(shows(Qt::yellow));
    NO_QML_WARNINGS();
}

void TestUi::nothingIsCopiedForNoCard()
{
    const QObject *taker = item(QStringLiteral("PictureTaker"));
    QVERIFY(taker);
    graphCanvas()->setProperty("look", QStringLiteral("names"));
    QVERIFY(!m_editor->elementPictures.isWanted());
    QTest::qWait(300);
    const int taken = taker->property("taken").toInt();
    m_editor->nodeGraph.addNode(QStringLiteral("text"), 0, 0);
    QTest::qWait(300);
    QCOMPARE(taker->property("taken").toInt(), taken);
}

void TestUi::thePreviewEndsAtTheFrame()
{
    // Bars that reach past the frame used to be drawn over what is round it, and were not in
    // the export.
    NEEDS_A_DISPLAY();
    NodeGraph &graph = m_editor->nodeGraph;
    const int fill = graph.addNode(QStringLiteral("background"), 0, 0);
    graph.nodeById(fill)->setProperty("color", QColor(Qt::red));
    graph.nodeById(fill)->setProperty("sizeW", 3.0);
    graph.nodeById(fill)->setProperty("sizeH", 3.0);
    QVERIFY(graph.link(fill, graph.outputNode()->nodeId(), QStringLiteral("visual")));
    waitForThePanels();

    QQuickItem *stage = item(QStringLiteral("CanvasStage"));
    QQuickItem *canvas = itemsOf(stage, QStringLiteral("VisualizerCanvas")).value(0);
    QVERIFY(canvas && canvas->isVisible());
    const QRectF frame = canvas->mapRectToScene(canvas->boundingRect());
    QImage picture;
    const auto at = [&](QPointF p) { return picture.pixelColor(p.toPoint()); };
    QTRY_VERIFY((picture = m_window->grabWindow(), at(frame.center()) == QColor(Qt::red)));
    QCOMPARE(at(frame.topLeft() + QPointF(6, 6)), QColor(Qt::red));
    QVERIFY(at(frame.topLeft() - QPointF(6, -6)) != QColor(Qt::red));
    QVERIFY(at(frame.topLeft() - QPointF(-6, 6)) != QColor(Qt::red));
}

void TestUi::aNewProjectShowsSmallPictures()
{
    QCOMPARE(graphCanvas()->property("look").toString(), QStringLiteral("small"));
    const int id = m_editor->nodeGraph.addNode(QStringLiteral("text"), 0, 0);
    QVERIFY(itemsOf(cardOf(id), QStringLiteral("CardPicture")).size() == 1);
    graphCanvas()->setProperty("look", QStringLiteral("names"));
    QTRY_VERIFY(itemsOf(cardOf(id), QStringLiteral("CardPicture")).isEmpty());
    NO_QML_WARNINGS();
}

void TestUi::theLookIsKeptPerProject()
{
    QTemporaryDir dir;
    Project &project = m_editor->project;
    const auto look = [this] { return graphCanvas()->property("look").toString(); };
    const auto setLook = [this](const char *to) {
        QMetaObject::invokeMethod(graphCanvas(), "setLook",
                                  Q_ARG(QVariant, QString::fromLatin1(to)));
    };
    const auto file = [&dir](const char *name) {
        return QUrl::fromLocalFile(dir.filePath(QString::fromLatin1(name)));
    };

    // Chosen before there is a file: saving keeps it.
    setLook("big");
    QVERIFY(project.save(file("a.krv")));
    project.newProject();
    QCOMPARE(look(), QStringLiteral("small"));
    QVERIFY(project.save(file("b.krv")));
    setLook("names");
    QVERIFY(!project.isModified());

    QVERIFY(project.load(file("a.krv")));
    QCOMPARE(look(), QStringLiteral("big"));
    QVERIFY(project.load(file("b.krv")));
    QCOMPARE(look(), QStringLiteral("names"));
    // Save as takes it along, and leaves the old one as it was.
    QVERIFY(project.save(file("c.krv")));
    setLook("small");
    QVERIFY(project.load(file("b.krv")));
    QCOMPARE(look(), QStringLiteral("names"));

    // On this computer, which is not in the file and is still there next time.
    QFile saved(dir.filePath(QStringLiteral("a.krv")));
    QVERIFY(saved.open(QIODevice::ReadOnly));
    QVERIFY(!saved.readAll().contains("look"));
    open();
    QVERIFY(m_editor->project.load(file("a.krv")));
    QCOMPARE(look(), QStringLiteral("big"));
    QVERIFY(m_editor->project.load(file("c.krv")));
    QCOMPARE(look(), QStringLiteral("small"));
    NO_QML_WARNINGS();
}

void TestUi::theLookCanBeSwitchedTwoWays()
{
    waitForThePanels();
    QQuickItem *canvas = graphCanvas();
    QObject *menu = declared(QStringLiteral("GraphMenu"));
    QVERIFY(menu);
    const auto ticked = [&] {
        QStringList found;
        for (const char *text : {"Names only", "Small pictures", "Big pictures"}) {
            const QQuickItem *line = menuItem(menu, QString::fromLatin1(text));
            if (line && line->property("checked").toBool())
                found << QString::fromLatin1(text);
        }
        return found;
    };
    QCOMPARE(ticked(), QStringList{QStringLiteral("Small pictures")});
    QMetaObject::invokeMethod(menuItem(menu, QStringLiteral("Big pictures")), "triggered");
    QCOMPARE(canvas->property("look").toString(), QStringLiteral("big"));
    QCOMPARE(ticked(), QStringList{QStringLiteral("Big pictures")});

    QQuickItem *buttons = itemsOf(item(QStringLiteral("NodeGraphPanel")),
                                  QStringLiteral("SegmentedButton")).value(0);
    QVERIFY(buttons);
    QCOMPARE(buttons->property("currentIndex").toInt(), 2);
    const QPointF first = buttons->mapToScene(QPointF(buttons->width() / 6, buttons->height() / 2));
    QTest::mouseClick(m_window, Qt::LeftButton, {}, first.toPoint());
    QCOMPARE(canvas->property("look").toString(), QStringLiteral("names"));
    QCOMPARE(ticked(), QStringList{QStringLiteral("Names only")});
    QCOMPARE(buttons->property("currentIndex").toInt(), 0);
    // Choosing the one that is on does not turn it off.
    QMetaObject::invokeMethod(menuItem(menu, QStringLiteral("Names only")), "triggered");
    QCOMPARE(ticked(), QStringList{QStringLiteral("Names only")});
    NO_QML_WARNINGS();
}

void TestUi::switchingTheLookStaysWhereYouAre()
{
    waitForThePanels();
    loadExample(QStringLiteral("syrex-visualizer.krv"));
    const int id = m_editor->nodeGraph.nodes().last()->nodeId();
    lookAt(id, 1.0);
    QQuickItem *canvas = graphCanvas();
    const QPointF middle(canvas->width() / 2, canvas->height() / 2);
    for (const char *look : {"big", "names", "small"}) {
        QMetaObject::invokeMethod(canvas, "setLook", Q_ARG(QVariant, QString::fromLatin1(look)));
        const QQuickItem *card = cardOf(id);
        const QPointF at = card->mapToItem(canvas, QPointF(card->width() / 2, card->height() / 2));
        QVERIFY2(QLineF(at, middle).length() < 60,
                 qPrintable(QStringLiteral("%1: %2, %3").arg(QLatin1String(look)).arg(at.x()).arg(at.y())));
        QCOMPARE(canvas->property("zoom").toDouble(), 1.0);
    }
}

void TestUi::aCardInViewWantsItsPicture()
{
    waitForThePanels();
    NodeGraph &graph = m_editor->nodeGraph;
    const ElementPictures &pictures = m_editor->elementPictures;
    const int text = graph.addNode(QStringLiteral("text"), 40, 40);
    QVERIFY(graph.link(text, graph.outputNode()->nodeId(), QStringLiteral("visual")));
    lookAt(text, 1.0);
    QTRY_VERIFY(pictures.isWanted());

    // Out of view.
    QQuickItem *content = graphCanvas()->property("content").value<QQuickItem *>();
    const qreal x = content->x();
    content->setX(5000);
    QVERIFY(!pictures.isWanted());
    content->setX(x);
    QVERIFY(pictures.isWanted());
    // In a panel nobody sees.
    graphCanvas()->setVisible(false);
    QVERIFY(!pictures.isWanted());
    graphCanvas()->setVisible(true);
    QVERIFY(pictures.isWanted());

    graphCanvas()->setProperty("look", QStringLiteral("names"));
    QTRY_VERIFY(!pictures.isWanted());
    graphCanvas()->setProperty("look", QStringLiteral("big"));
    QTRY_VERIFY(pictures.isWanted());
    // Gone, and with it all that asked for it.
    graph.selectAll();
    trigger("deleteNodes");
    QCOMPARE(graph.count(), 2);
    QTRY_VERIFY(pictures.cells().isEmpty());
    NO_QML_WARNINGS();
}

void TestUi::theHeardRangeIsLit()
{
    NodeGraph &graph = m_editor->nodeGraph;
    const int separator = graph.addNode(QStringLiteral("separator"), 0, 0);
    const auto lit = [this](int id) {
        QList<int> found;
        const QQuickItem *bars = itemsOf(cardOf(id), QStringLiteral("HeardRange")).value(0);
        const int count = bars ? bars->property("count").toInt() : 0;
        for (int i = 0; i < count; ++i) {
            QVariant on;
            QMetaObject::invokeMethod(const_cast<QQuickItem *>(bars), "isLit",
                                      Q_RETURN_ARG(QVariant, on), Q_ARG(QVariant, i));
            if (on.toBool())
                found << i;
        }
        return found;
    };
    const QList<int> all = lit(graph.audioNode()->nodeId());
    QVERIFY(all.size() >= 10);

    Node *node = graph.nodeById(separator);
    node->setProperty("minHz", 20.0);
    node->setProperty("maxHz", 200.0);
    const QList<int> low = lit(separator);
    QVERIFY2(low.size() >= 3 && low.size() <= all.size() / 2,
             qPrintable(QString::number(low.size())));
    QCOMPARE(low.first(), 0);
    QCOMPARE(low.last(), int(low.size()) - 1);

    // Narrower than any bar is still somewhere.
    node->setProperty("minHz", 9000.0);
    node->setProperty("maxHz", 9100.0);
    QCOMPARE(lit(separator).size(), 1);
    QVERIFY(lit(separator).first() > all.size() / 2);
    QVERIFY(itemsOf(cardOf(graph.outputNode()->nodeId()), QStringLiteral("HeardRange")).isEmpty());
}

void TestUi::aNarrowBarKeepsItsButtons()
{
    waitForThePanels();
    // It fills whatever it is in, and 280 px is as narrow as the dock makes that.
    QQuickItem *graphPanel = item(QStringLiteral("NodeGraphPanel"));
    QQuickItem *dockPanel = graphPanel->parentItem();
    QQuickItem holder(m_window->contentItem());
    holder.setHeight(400);
    graphPanel->setParentItem(&holder);
    const auto putBack = qScopeGuard([&] { graphPanel->setParentItem(dockPanel); });
    for (const qreal width : {280.0, 330.0, 600.0}) {
        holder.setWidth(width);
        QTest::qWait(20);
        QCOMPARE(graphPanel->width(), width);
        qreal last = 0;
        for (const char *type : {"Button", "Label", "SegmentedButton", "IconButton"}) {
            for (const QQuickItem *part : itemsOf(graphPanel, QString::fromLatin1(type))) {
                if (!part->isVisible()
                    || part->mapToItem(graphPanel, QPointF()).y() < graphPanel->height() - 60)
                    continue;
                const qreal left = part->mapToItem(graphPanel, QPointF()).x();
                QVERIFY2(left >= last - 0.5,
                         qPrintable(QStringLiteral("%1 px wide: a %2 at %3 is over something")
                                        .arg(width).arg(QLatin1String(type)).arg(left)));
                last = left + part->width();
            }
        }
        QVERIFY2(last <= width, qPrintable(QStringLiteral("%1 > %2").arg(last).arg(width)));
    }
}

void TestUi::restingOnANodePointsToIt()
{
    waitForThePanels();
    QQuickItem *canvas = graphCanvas();
    const auto pointed = [canvas] { return canvas->property("pointedId").toInt(); };
    const QMetaProperty property
        = canvas->metaObject()->property(canvas->metaObject()->indexOfProperty("pointedId"));
    QVERIFY(property.isValid());
    const int first = nodeOfType(QStringLiteral("spectrum"));
    const int second = nodeOfType(QStringLiteral("separator"));
    const auto middle = [this](int id) {
        const QQuickItem *card = cardOf(id);
        return card->mapToScene(card->boundingRect().center()).toPoint();
    };
    const QPoint empty = canvas->mapToScene(QPointF(9, 60)).toPoint();

    QTest::mouseMove(m_window, empty);
    QTest::qWait(40);
    // Not on the way past.
    QElapsedTimer passing;
    passing.start();
    QTest::mouseMove(m_window, middle(first));
    QTest::qWait(60);
    // On a computer with too much to do it was not on its way past, but stayed.
    if (passing.elapsed() < 150)
        QCOMPARE(pointed(), 0);
    QTest::mouseMove(m_window, empty);
    QTest::qWait(300);
    QCOMPARE(pointed(), 0);

    QTest::mouseMove(m_window, middle(first));
    QTRY_COMPARE(pointed(), first);
    // On to the next without the picture coming back in between.
    QSignalSpy changes(canvas, property.notifySignal());
    QTest::mouseMove(m_window, middle(second));
    QTRY_COMPARE(pointed(), second);
    QCOMPARE(changes.count(), 1);
    QTest::mouseMove(m_window, empty);
    QTRY_COMPARE(pointed(), 0);

    // Not in the middle of something else.
    QTest::mouseMove(m_window, middle(first));
    QTRY_COMPARE(pointed(), first);
    const QPoint from = middle(first);
    QTest::mousePress(m_window, Qt::LeftButton, {}, from);
    QTest::mouseMove(m_window, from + QPoint(20, 10));
    QTest::qWait(30);
    QTest::mouseMove(m_window, from + QPoint(30, 12));
    QTRY_VERIFY(canvas->property("moving").isValid() && !canvas->property("moving").isNull());
    QCOMPARE(pointed(), 0);
    QTest::qWait(300);
    QCOMPARE(pointed(), 0);
    QTest::mouseRelease(m_window, Qt::LeftButton, {}, from + QPoint(30, 12));
    QTRY_COMPARE(pointed(), first);

    // The canvas hears of it, and of nothing while an export is running.
    QTRY_COMPARE(item(QStringLiteral("CanvasStage"))->property("pointedId").toInt(), first);
    NO_QML_WARNINGS();
}

int TestUi::fill(QColor colour, qreal x, qreal width, qreal height)
{
    const int id = m_editor->nodeGraph.addNode(QStringLiteral("background"), 0, 0);
    Node *node = m_editor->nodeGraph.nodeById(id);
    node->setProperty("color", colour);
    node->setProperty("posX", x);
    node->setProperty("sizeW", width);
    node->setProperty("sizeH", height);
    return id;
}

void TestUi::showOnly(const QList<int> &backToFront)
{
    NodeGraph &graph = m_editor->nodeGraph;
    m_editor->project.setProperty("canvasColor", QColor(Qt::black));
    int below = backToFront.value(0);
    for (int above : backToFront.mid(1)) {
        const int merge = graph.addNode(QStringLiteral("merge"), 0, 0);
        QVERIFY(graph.link(below, merge, QStringLiteral("background")));
        QVERIFY(graph.link(above, merge, QStringLiteral("foreground")));
        below = merge;
    }
    QVERIFY(graph.link(below, graph.outputNode()->nodeId(), QStringLiteral("visual")));
}

QColor TestUi::pictureAt(qreal x, qreal y, QPoint off)
{
    // In pixels of the screen, which are not the window's when the desktop is scaled.
    QQuickWindow *window = picturedCanvas()->window();
    const QImage seen = window->grabWindow();
    const QPoint at = onPicture(x, y) + off;
    return seen.pixelColor(at.x() * seen.width() / window->width(),
                           at.y() * seen.height() / window->height());
}

QString TestUi::pointedRows() const
{
    return item(QStringLiteral("CanvasMarks"))->property("pointed").toString();
}

void TestUi::pointingFadesTheRest()
{
    NEEDS_A_DISPLAY();
    const int red = fill(Qt::red, 0.25, 0.5, 1);
    const int green = fill(Qt::green, 0.75, 0.5, 1);
    showOnly({red, green});
    waitForThePanels();
    graphCanvas()->setProperty("pointedId", red);
    const auto near = [](int value, int wanted) { return qAbs(value - wanted) <= 10; };
    QTRY_VERIFY(near(pictureAt(0.75, 0.5).green(), 51));
    // It dips a little itself until the fade is over.
    QTRY_COMPARE(pictureAt(0.25, 0.5), QColor(Qt::red));

    graphCanvas()->setProperty("pointedId", green);
    QTRY_VERIFY(near(pictureAt(0.25, 0.5).red(), 51));
    QTRY_COMPARE(pictureAt(0.75, 0.5), QColor(Qt::green));

    graphCanvas()->setProperty("pointedId", 0);
    QTRY_COMPARE(pictureAt(0.25, 0.5), QColor(Qt::red));
    QCOMPARE(pictureAt(0.75, 0.5), QColor(Qt::green));
    NO_QML_WARNINGS();
}

void TestUi::whatIsNotInThePictureFadesNothing()
{
    NodeGraph &graph = m_editor->nodeGraph;
    const int below = fill(Qt::red, 0.25, 0.5, 1);
    const int above = fill(Qt::green, 0.75, 0.5, 1);
    const int loose = fill(Qt::blue, 0.5, 0.5, 1);
    showOnly({below, above});
    QQuickItem *canvas = graphCanvas();
    canvas->setProperty("pointedId", above);
    QCOMPARE(pointedRows(), QStringLiteral("1"));
    for (int id : {loose, graph.outputNode()->nodeId(), graph.audioNode()->nodeId()}) {
        canvas->setProperty("pointedId", id);
        QCOMPARE(pointedRows(), QString());
    }
    canvas->setProperty("pointedId", above);
    graph.nodeById(above)->setProperty("layerVisible", false);
    QCOMPARE(pointedRows(), QString());
    graph.nodeById(above)->setProperty("layerVisible", true);
    QCOMPARE(pointedRows(), QStringLiteral("1"));

    // The graph changes under the pointer: rewired, undone, gone.
    history().undo();
    QCOMPARE(pointedRows(), QString());
    history().redo();
    QCOMPARE(pointedRows(), QStringLiteral("1"));

    // A Merge is all that comes into it, and that is all there is: nothing to fade.
    const int merge = graph.nodeById(graph.outputNode()->nodeId())->input(0)->nodeId();
    canvas->setProperty("pointedId", merge);
    QCOMPARE(pointedRows(), QString());
    NO_QML_WARNINGS();
}

void TestUi::marksSurviveADeletedNode()
{
    NodeGraph &graph = m_editor->nodeGraph;
    const int below = fill(Qt::red, 0.25, 0.5, 1);
    const int above = fill(Qt::green, 0.75, 0.5, 1);
    const int third = fill(Qt::blue, 0.5, 0.2, 0.2);
    showOnly({below, above, third});
    const auto outlines = [this] {
        return itemsOf(item(QStringLiteral("CanvasMarks")), QStringLiteral("ElementOutline")).size();
    };
    graphCanvas()->setProperty("pointedId", above);
    graph.setSelectedIds({below, above});
    QTRY_COMPARE(outlines(), 2);
    QCOMPARE(pointedRows(), QStringLiteral("1"));

    // The row that is left moves up one.
    graph.removeNodes({below});
    QCOMPARE(pointedRows(), QStringLiteral("0"));
    QTRY_COMPARE(outlines(), 1);
    QTest::qWait(10); // a step for undo of its own
    graph.removeNodes({above});
    QCOMPARE(pointedRows(), QString());
    QTRY_COMPARE(outlines(), 0);
    QTest::qWait(10);
    history().undo();
    QCOMPARE(pointedRows(), QStringLiteral("0"));
    QTRY_COMPARE(outlines(), 1);

    // All of them at once, for others.
    graph.selectAll();
    loadExample(QStringLiteral("syrex-visualizer.krv"));
    QTRY_COMPARE(outlines(), 0);
    graph.selectAll();
    QTRY_VERIFY(outlines() > 0);
    m_editor->project.newProject();
    QTRY_COMPARE(outlines(), 0);
    NO_QML_WARNINGS();
}

void TestUi::selectingOutlinesTheElement_data()
{
    QTest::addColumn<QString>("blend");
    QTest::newRow("normal") << QStringLiteral("normal");
    // Light, with no opacity at all.
    QTest::newRow("add") << QStringLiteral("add");
}

void TestUi::selectingOutlinesTheElement()
{
    NEEDS_A_DISPLAY();
    QFETCH(QString, blend);
    const int behind = fill(QColor(0, 60, 0), 0.5, 1, 1);
    const int box = fill(QColor(150, 0, 0), 0.5, 0.4, 0.4);
    m_editor->nodeGraph.nodeById(box)->setProperty("blendMode", blend);
    showOnly({behind, box});
    waitForThePanels();
    QTRY_COMPARE(pictureAt(0.1, 0.5), QColor(0, 60, 0));

    // The brightest there is on the way out over the left edge of the box, by how far out.
    const auto lightest = [this](qreal edge, int from, int to) {
        int value = 0;
        for (int out = from; out <= to; ++out)
            value = qMax(value, pictureAt(edge, 0.5, QPoint(-out, 0)).blue());
        return value;
    };
    QVERIFY(lightest(0.3, -4, 6) < 20);
    m_editor->nodeGraph.setSelectedNodeId(box);
    QTRY_VERIFY(lightest(0.3, -1, 5) > 150);
    QVERIFY(lightest(0.3, 9, 14) < 20);
    // Nothing is faded.
    QCOMPARE(pictureAt(0.1, 0.5), QColor(0, 60, 0));
    QCOMPARE(pictureAt(0.5, 0.5), blend == QLatin1String("add") ? QColor(150, 60, 0)
                                                                : QColor(150, 0, 0));

    // All of the frame, so the line is just inside it, and inside the canvas's own hairline.
    m_editor->nodeGraph.setSelectedNodeId(behind);
    QTRY_VERIFY(lightest(0.0, -5, -1) > 150);
    QTRY_VERIFY(lightest(0.3, -1, 5) < 20);
    m_editor->nodeGraph.setSelectedIds({behind, box});
    QTRY_VERIFY(lightest(0.3, -1, 5) > 150);
    QVERIFY(lightest(0.0, -5, -1) > 150);
    m_editor->nodeGraph.setSelectedIds({});
    // On a scaled screen the hairline reaches this far in, and it is no more than 31.
    QTRY_VERIFY(lightest(0.0, -5, -1) < 60);
    NO_QML_WARNINGS();
}

void TestUi::anEditKeepsTheMarks()
{
    // Every edit of a node says that something about it changed, sixty times a second under a
    // slider. Building the outline anew each time would be a dozen textures a frame.
    const int id = fill(Qt::red, 0.5, 0.5, 0.5);
    const int other = fill(Qt::green, 0.5, 0.2, 0.2);
    showOnly({id, other});
    NodeGraph &graph = m_editor->nodeGraph;
    const auto outlines = [this] {
        return itemsOf(item(QStringLiteral("CanvasMarks")), QStringLiteral("ElementOutline"));
    };
    graph.setSelectedIds({id, other, graph.outputNode()->nodeId()});
    QTRY_COMPARE(outlines().size(), 2);
    const QList<QQuickItem *> before = outlines();
    graph.nodeById(id)->setProperty("posX", 0.3);
    graph.nodeById(id)->setProperty("graphX", 300.0);
    QTest::qWait(30);
    QCOMPARE(outlines(), before);

    // A Merge is one line round all that comes into it, and none when that has its own.
    const int merge = graph.outputNode()->input(0)->nodeId();
    graph.setSelectedIds({merge});
    QTRY_COMPARE(outlines().size(), 1);
    graph.setSelectedIds({merge, id});
    QTRY_COMPARE(outlines().size(), 2);
    graph.setSelectedIds({merge, id, other});
    QTest::qWait(10);
    QCOMPARE(outlines().size(), 2);
}

void TestUi::anExportedFrameHasNoMarks()
{
    NEEDS_A_DISPLAY();
    if (!ffmpeg::isAvailable())
        QSKIP("no ffmpeg on this machine");
    const int behind = fill(QColor(0, 60, 0), 0.5, 1, 1);
    const int box = fill(QColor(150, 0, 0), 0.5, 0.4, 0.4);
    showOnly({behind, box});
    QTemporaryDir dir;
    const QString track = dir.filePath(QStringLiteral("tone.wav"));
    writeTone(track, 1);
    m_editor->audioEngine.importFile(QUrl::fromLocalFile(track));
    QTRY_VERIFY(m_editor->audioEngine.hasTrack());
    ExportController &exporter = m_editor->exportController;
    exporter.setProperty("width", 320);
    exporter.setProperty("height", 180);
    exporter.setProperty("fps", 10);
    exporter.setProperty("videoCodec", QStringLiteral("prores"));

    // A sum over each decoded frame.
    const auto frames = [&](const char *name) {
        const QString path = dir.filePath(QString::fromLatin1(name));
        if (!exporter.start(QUrl::fromLocalFile(path)))
            return exporter.lastError().toLatin1();
        [&] { QTRY_VERIFY_WITH_TIMEOUT(!exporter.isExporting(), 60000); }();
        QProcess decode;
        decode.start(ffmpeg::ffmpegPath(), {QStringLiteral("-v"), QStringLiteral("error"),
                                            QStringLiteral("-i"), path, QStringLiteral("-map"),
                                            QStringLiteral("0:v"), QStringLiteral("-f"),
                                            QStringLiteral("framemd5"), QStringLiteral("-")});
        decode.waitForFinished();
        return decode.readAllStandardOutput();
    };
    const QByteArray plain = frames("plain.mov");
    QVERIFY2(plain.count('\n') > 10, plain);
    m_editor->nodeGraph.setSelectedIds({behind, box});
    graphCanvas()->setProperty("pointedId", box);
    QTRY_VERIFY(pictureAt(0.1, 0.5).green() < 30); // it is marked, to begin with
    QCOMPARE(frames("marked.mov"), plain);
    NO_QML_WARNINGS();
}

void TestUi::everyCanvasKnowsTheProjectsHeight()
{
    // Without it a canvas takes a corner radius for pixels of its own, which looks right in
    // every way until the video comes out with other corners. The second one is for the cards.
    const auto canvases = itemsOf(panel(QStringLiteral("canvas")), QStringLiteral("VisualizerCanvas"));
    QCOMPARE(canvases.size(), 2);
    for (const int height : {1080, 1920}) {
        m_editor->project.setProperty("canvasHeight", height);
        for (const QQuickItem *canvas : canvases)
            QCOMPARE(canvas->property("projectHeight").toInt(), height);
    }
    NO_QML_WARNINGS();
}

void TestUi::anExportRoundsCornersLikeThePreview()
{
    NEEDS_A_DISPLAY();
    if (!ffmpeg::isAvailable())
        QSKIP("no ffmpeg on this machine");
    // One bar, over the whole lower half: that is a spectrum with no Separator before it.
    NodeGraph &graph = m_editor->nodeGraph;
    const int id = graph.addNode(QStringLiteral("spectrum"), 0, 0);
    for (const auto &[name, value] : std::initializer_list<std::pair<const char *, QVariant>>{
             {"posX", 0.5}, {"posY", 0.5}, {"sizeW", 1.0}, {"sizeH", 1.0}, {"barWidthRatio", 1.0},
             {"minHeight", 0.5}, {"maxHeight", 0.5}, {"cornerRadius", 24.0},
             {"colorMode", QStringLiteral("solid")}, {"colorA", QColor(Qt::white)}}) {
        QVERIFY2(graph.nodeById(id)->setProperty(name, value), name);
    }
    QVERIFY(graph.link(graph.audioNode()->nodeId(), id, QStringLiteral("audio")));
    showOnly({id});
    QTemporaryDir dir;
    const QString track = dir.filePath(QStringLiteral("tone.wav"));
    writeTone(track, 1);
    m_editor->audioEngine.importFile(QUrl::fromLocalFile(track));
    QTRY_VERIFY(m_editor->audioEngine.hasTrack());

    // A sixth of the project's 1080, so 24 becomes 4.
    ExportController &exporter = m_editor->exportController;
    exporter.setProperty("width", 320);
    exporter.setProperty("height", 180);
    exporter.setProperty("fps", 10);
    exporter.setProperty("videoCodec", QStringLiteral("prores"));
    const QString video = dir.filePath(QStringLiteral("out.mov"));
    QVERIFY2(exporter.start(QUrl::fromLocalFile(video)), qPrintable(exporter.lastError()));
    QTRY_VERIFY_WITH_TIMEOUT(!exporter.isExporting(), 60000);
    const QString picture = dir.filePath(QStringLiteral("frame.png"));
    QProcess decode;
    decode.start(ffmpeg::ffmpegPath(), {QStringLiteral("-v"), QStringLiteral("error"),
                                        QStringLiteral("-i"), video, QStringLiteral("-frames:v"),
                                        QStringLiteral("1"), picture});
    QVERIFY(decode.waitForFinished());
    const QImage frame(picture);
    QCOMPARE(frame.size(), QSize(320, 180));
    QVERIFY(frame.pixelColor(160, 88).value() < 60);
    QVERIFY(frame.pixelColor(160, 92).value() > 200);
    QVERIFY(frame.pixelColor(0, 90).value() < 100);
    QVERIFY2(frame.pixelColor(3, 93).value() > 160,
             qPrintable(frame.pixelColor(3, 93).name()));
    NO_QML_WARNINGS();
}

void TestUi::anExportKeepsItsColours_data()
{
    QTest::addColumn<QString>("codec");
    QTest::newRow("H.264") << QStringLiteral("h264");
    QTest::newRow("ProRes") << QStringLiteral("prores");
}

/// Read the way a player reads a video of this size, which is as BT.709 whether or not the
/// file says so. ffmpeg's own guess for a file that says nothing is BT.601, the same wrong
/// one it makes when it writes one, so left to itself it would find nothing the matter.
void TestUi::anExportKeepsItsColours()
{
    NEEDS_A_DISPLAY();
    QFETCH(QString, codec);
    if (!ffmpeg::isAvailable())
        QSKIP("no ffmpeg on this machine");
    if (codec == QLatin1String("h264") && ffmpeg::h264Arguments(18, QSize(320, 180)).isEmpty())
        QSKIP("this ffmpeg has no H.264 encoder that works");

    // Side by side, a quarter of the picture each. The strong ones go furthest wrong.
    const QList<QColor> colours{QColor(255, 0, 0), QColor(0, 255, 0), QColor(0, 0, 255),
                                QColor(230, 110, 130)};
    QList<int> fills;
    for (int i = 0; i < colours.size(); ++i)
        fills.append(fill(colours.at(i), (i + 0.5) / colours.size(), 1.0 / colours.size(), 1));
    showOnly(fills);
    QTemporaryDir dir;
    const QString track = dir.filePath(QStringLiteral("tone.wav"));
    writeTone(track, 1);
    m_editor->audioEngine.importFile(QUrl::fromLocalFile(track));
    QTRY_VERIFY(m_editor->audioEngine.hasTrack());

    ExportController &exporter = m_editor->exportController;
    exporter.setProperty("width", 320);
    exporter.setProperty("height", 180);
    exporter.setProperty("fps", 10);
    exporter.setProperty("videoCodec", codec);
    const QString video = dir.filePath(QStringLiteral("out.") + exporter.suggestedExtension());
    QVERIFY2(exporter.start(QUrl::fromLocalFile(video)), qPrintable(exporter.lastError()));
    QTRY_VERIFY_WITH_TIMEOUT(!exporter.isExporting(), 60000);

    const QString picture = dir.filePath(QStringLiteral("frame.png"));
    QProcess decode;
    decode.start(ffmpeg::ffmpegPath(),
                 {QStringLiteral("-hide_banner"), QStringLiteral("-i"), video,
                  QStringLiteral("-frames:v"), QStringLiteral("1"), QStringLiteral("-vf"),
                  QStringLiteral("scale=in_color_matrix=bt709:in_range=tv,format=rgb24"), picture});
    QVERIFY(decode.waitForFinished());
    const QImage frame(picture);
    QCOMPARE(frame.size(), QSize(320, 180));
    for (int i = 0; i < colours.size(); ++i) {
        const QColor wanted = colours.at(i);
        const QColor got = frame.pixelColor(40 + 80 * i, 90);
        QVERIFY2(std::abs(got.red() - wanted.red()) <= 4 && std::abs(got.green() - wanted.green()) <= 4
                     && std::abs(got.blue() - wanted.blue()) <= 4,
                 qPrintable(wanted.name() + QStringLiteral(" came out ") + got.name()));
    }

    // And the file says so. ffmpeg writes the matrix, the primaries and the transfer as one
    // word when they agree, and as three when any of them is missing.
    const QString about = QString::fromUtf8(decode.readAllStandardError());
    QVERIFY2(about.contains(QRegularExpression(QStringLiteral("Video: .*\\(tv, bt709[,)]"))),
             qPrintable(about));
    NO_QML_WARNINGS();
}

QQuickItem *TestUi::picturedCanvas() const
{
    return itemsOf(panel(QStringLiteral("canvas")), QStringLiteral("VisualizerCanvas")).value(0);
}

QPoint TestUi::onPicture(qreal x, qreal y) const
{
    const QQuickItem *canvas = picturedCanvas();
    return canvas->mapToScene(QPointF(x * canvas->width(), y * canvas->height())).toPoint();
}

int TestUi::clickPicture(QPoint at)
{
    QObject *picker = itemsOf(panel(QStringLiteral("canvas")),
                              QStringLiteral("ElementPicker")).value(0);
    const int before = picker ? picker->property("answered").toInt() : 0;
    QTest::mouseClick(picturedCanvas()->window(), Qt::LeftButton, {}, at);
    // The answer comes back from the graphics card a frame or two later.
    [&] { QTRY_VERIFY(picker && picker->property("answered").toInt() > before); }();
    const QList<int> ids = m_editor->nodeGraph.selectedIds();
    return ids.size() == 1 ? ids.first() : 0;
}

QStringList TestUi::namesUnderTheClick() const
{
    QStringList names;
    for (const QQuickItem *button : itemsOf(item(QStringLiteral("CanvasCaption")),
                                            QStringLiteral("Button")))
        names.append(button->property("text").toString());
    return names;
}

void TestUi::aClickReachesEachElementInTurn()
{
    NEEDS_A_DISPLAY();
    loadExample(QStringLiteral("syrex-visualizer.krv"));
    waitForThePanels();
    const NodeGraph &graph = m_editor->nodeGraph;
    // Down on the hill, at the left of it: three spectrums draw it, over the picture.
    const QPoint hill = onPicture(0.2, 0.975);
    m_editor->spectrumEngine.start(); // main() does this, and there are no bars before it
    QTRY_VERIFY(pictureAt(0.2, 0.975).green() < 60 && pictureAt(0.2, 0.975).red() < 120);
    QStringList names;
    for (int click = 0; click < 12 && names.count(QStringLiteral("Bars")) < 2; ++click) {
        const int id = clickPicture(hill);
        QVERIFY(id);
        names.append(graph.nodeById(id)->name());
    }
    QCOMPARE(names.value(0), QStringLiteral("Bars")); // the one in front
    QCOMPARE(names.last(), QStringLiteral("Bars")); // and round again
    names.removeLast();
    QVERIFY2(names.contains(QStringLiteral("Rim")) && names.contains(QStringLiteral("Haze")),
             qPrintable(names.join(u' ')));
    QCOMPARE(QSet<QString>(names.begin(), names.end()).size(), names.size());

    // Somewhere else it starts from the front.
    clickPicture(hill);
    QVERIFY(graph.nodeById(clickPicture(hill))->name() != QStringLiteral("Bars"));
    QCOMPARE(graph.nodeById(clickPicture(onPicture(0.8, 0.975)))->name(), QStringLiteral("Bars"));
    NO_QML_WARNINGS();
}

void TestUi::aClickOnNothingSelectsNothing()
{
    NEEDS_A_DISPLAY();
    const int box = fill(Qt::red, 0.5, 0.4, 0.4);
    showOnly({box});
    waitForThePanels();
    QCOMPARE(clickPicture(onPicture(0.5, 0.5)), box);
    QCOMPARE(clickPicture(onPicture(0.1, 0.1)), 0);
    QVERIFY(m_editor->nodeGraph.selectedIds().isEmpty());
    // Beside the picture as well.
    QCOMPARE(clickPicture(onPicture(0.5, 0.5)), box);
    QCOMPARE(clickPicture(onPicture(0.5, 0) - QPoint(0, 12)), 0);
    QVERIFY(m_editor->nodeGraph.selectedIds().isEmpty());

    // One that is hidden is nothing.
    m_editor->nodeGraph.nodeById(box)->setProperty("layerVisible", false);
    QCOMPARE(clickPicture(onPicture(0.5, 0.5)), 0);
    NO_QML_WARNINGS();
}

void TestUi::seeThroughPartsAreNotHit()
{
    NEEDS_A_DISPLAY();
    // Its item is as large as the canvas, like every element's.
    const int behind = fill(QColor(0, 60, 0), 0.5, 1, 1);
    const int box = fill(Qt::red, 0.5, 0.4, 0.4);
    const int line = fill(Qt::blue, 0.5, 1, 0.002);
    m_editor->nodeGraph.nodeById(line)->setProperty("posY", 0.1);
    showOnly({behind, box, line});
    waitForThePanels();
    const QPoint edge = onPicture(0.3, 0.5);
    QCOMPARE(clickPicture(onPicture(0.5, 0.5)), box);
    QCOMPARE(clickPicture(edge - QPoint(12, 0)), behind);
    // A little slack, and more of it than a line is thick.
    QCOMPARE(clickPicture(edge - QPoint(3, 0)), box);
    QCOMPARE(clickPicture(onPicture(0.2, 0.1) + QPoint(0, 3)), line);
    QCOMPARE(clickPicture(onPicture(0.2, 0.1) + QPoint(0, 12)), behind);
}

void TestUi::theCaptionListsWhatIsUnderTheClick()
{
    NEEDS_A_DISPLAY();
    NodeGraph &graph = m_editor->nodeGraph;
    const int behind = fill(QColor(0, 60, 0), 0.5, 1, 1);
    const int box = fill(Qt::red, 0.5, 0.4, 0.4);
    graph.nodeById(behind)->setName(QStringLiteral("Meadow"));
    graph.nodeById(box)->setName(QStringLiteral("Barn"));
    showOnly({behind, box});
    waitForThePanels();
    const QSizeF size = picturedCanvas()->size();
    QCOMPARE(namesUnderTheClick(), QStringList());
    QCOMPARE(clickPicture(onPicture(0.5, 0.5)), box);
    const QStringList both{QStringLiteral("Barn"), QStringLiteral("Meadow")};
    QTRY_COMPARE(namesUnderTheClick(), both);
    // The picture does not jump when it appears.
    QCOMPARE(picturedCanvas()->size(), size);

    const auto button = [this](int which) {
        return itemsOf(item(QStringLiteral("CanvasCaption")), QStringLiteral("Button")).value(which);
    };
    QVERIFY(button(0)->property("checked").toBool());
    QVERIFY(!button(1)->property("checked").toBool());
    QTRY_VERIFY(button(1)->x() > button(0)->x()); // laid out by now
    QTest::qWait(50);
    QTest::mouseMove(m_window, button(0)->mapToScene(QPointF(5, 5)).toPoint());
    QTRY_COMPARE(pointedRows(), QStringLiteral("1"));
    QTest::mouseMove(m_window, button(1)->mapToScene(QPointF(5, 5)).toPoint());
    QTRY_COMPARE(pointedRows(), QStringLiteral("0"));
    click(button(1));
    QCOMPARE(graph.selectedNodeId(), behind);
    QCOMPARE(namesUnderTheClick(), both);
    QTRY_VERIFY(button(1)->property("checked").toBool());
    QTest::mouseMove(m_window, onPicture(0.5, 0.2));
    QTRY_COMPARE(pointedRows(), QString());

    // One of them goes. Then there is one, which the caption names anyway.
    graph.removeNodes({box});
    QTRY_COMPARE(namesUnderTheClick(), QStringList());
    history().undo();
    graph.setSelectedNodeId(behind);
    QCOMPARE(clickPicture(onPicture(0.5, 0.5)), box);
    QTRY_COMPARE(namesUnderTheClick(), both);
    // Something else is selected, and it is about that.
    graph.setSelectedNodeId(graph.outputNode()->nodeId());
    QTRY_COMPARE(namesUnderTheClick(), QStringList());
    graph.setSelectedNodeId(box);
    QTest::qWait(20);
    QCOMPARE(namesUnderTheClick(), QStringList());
    NO_QML_WARNINGS();
}

void TestUi::aPickedNodeIsBroughtIntoView()
{
    NEEDS_A_DISPLAY();
    const int box = fill(Qt::red, 0.5, 0.4, 0.4);
    showOnly({box});
    waitForThePanels();
    QQuickItem *canvas = graphCanvas();
    const qreal zoom = canvas->property("zoom").toReal();
    const auto inView = [&] {
        const QQuickItem *card = cardOf(box);
        return canvas->boundingRect().contains(canvas->mapRectFromItem(card, card->boundingRect()));
    };
    QMetaObject::invokeMethod(canvas, "pan", Q_ARG(QVariant, 3000), Q_ARG(QVariant, 200));
    QVERIFY(!inView());
    QCOMPARE(clickPicture(onPicture(0.5, 0.5)), box);
    QTRY_VERIFY(inView());
    QCOMPARE(canvas->property("zoom").toReal(), zoom);

    // It stays where it is when it can be seen.
    QMetaObject::invokeMethod(canvas, "pan", Q_ARG(QVariant, 20), Q_ARG(QVariant, 10));
    QVERIFY(inView());
    const QPointF at = cardOf(box)->mapToItem(canvas, QPointF());
    clickPicture(onPicture(0.1, 0.1));
    QCOMPARE(clickPicture(onPicture(0.5, 0.5)), box);
    QTest::qWait(30);
    QCOMPARE(cardOf(box)->mapToItem(canvas, QPointF()), at);
    NO_QML_WARNINGS();
}

void TestUi::allOfThisWorksInAWindowOfItsOwn()
{
    // Textures belong to a window. The clicks, the marks and the pictures all take theirs from
    // the canvas, and have to begin again when it is in another one.
    NEEDS_A_DISPLAY();
    const int red = fill(Qt::red, 0.25, 0.5, 1);
    const int green = fill(Qt::green, 0.75, 0.5, 1);
    showOnly({red, green});
    waitForThePanels();
    const auto lineBetweenThem = [this] {
        int light = 0;
        for (int across = -5; across <= 5; ++across)
            light = qMax(light, pictureAt(0.5, 0.5, QPoint(across, 0)).blue());
        return light;
    };
    const auto works = [&](const QColor &colour) {
        // It is the left half of the picture, and its card shows all of the frame.
        const QPoint left(ElementPictures::kCardPicture.width() / 4,
                          ElementPictures::kCardPicture.height() / 2);
        m_editor->nodeGraph.setSelectedIds({});
        m_editor->nodeGraph.nodeById(red)->setProperty("color", colour);
        QTRY_COMPARE(pictureOf(red).pixelColor(left), colour);
        QTRY_COMPARE(pictureAt(0.25, 0.5), colour);
        QCOMPARE(clickPicture(onPicture(0.75, 0.5)), green);
        QCOMPARE(clickPicture(onPicture(0.25, 0.5)), red);
        QTRY_VERIFY(lineBetweenThem() > 150);
        graphCanvas()->setProperty("pointedId", red);
        QTRY_VERIFY(pictureAt(0.75, 0.5).green() < 80);
        QTRY_COMPARE(pictureAt(0.25, 0.5), colour);
        graphCanvas()->setProperty("pointedId", 0);
        QTRY_COMPARE(pictureAt(0.75, 0.5), QColor(Qt::green));
    };
    m_editor->elementPictures.want(red, true);
    works(Qt::red);
    if (QTest::currentTestFailed())
        return;

    QQuickItem *stage = panel(QStringLiteral("canvas"));
    QMetaObject::invokeMethod(stage, "popOut");
    QTRY_VERIFY(stage->window() && stage->window() != m_window);
    QVERIFY(QTest::qWaitForWindowExposed(stage->window()));
    QTest::qWait(300);
    works(QColor(200, 0, 0));
    if (QTest::currentTestFailed())
        return;

    stage->window()->close();
    QTRY_COMPARE(stage->window(), m_window);
    QTest::qWait(300);
    works(QColor(150, 0, 0));
    NO_QML_WARNINGS();
}

void TestUi::draggingTheCanvasAtFullSizeStillScrolls()
{
    NEEDS_A_DISPLAY();
    const int behind = fill(QColor(0, 60, 0), 0.5, 1, 1);
    showOnly({behind});
    QQuickItem *stage = item(QStringLiteral("CanvasStage"));
    QMetaObject::invokeMethod(stage, "zoomToFull");
    waitForThePanels();
    const QPointF middle = stage->mapToScene(stage->boundingRect().center());
    const QPoint before = onPicture(0, 0);
    drag({middle, middle - QPointF(40, 30), middle - QPointF(120, 80)});
    QTRY_VERIFY(onPicture(0, 0).x() < before.x() - 50);
    QTest::qWait(100);
    QVERIFY(m_editor->nodeGraph.selectedIds().isEmpty());
    QCOMPARE(item(QStringLiteral("ElementPicker"))->property("answered").toInt(), 0);
    // And a click there is one, once it has stopped gliding: until then it stops that.
    const QQuickItem *view = picturedCanvas();
    while (view && !view->inherits("QQuickFlickable"))
        view = view->parentItem();
    QVERIFY(view);
    QTRY_VERIFY(!view->property("moving").toBool());
    // Up and to the left, where it was dragged to: it may have glided on until its corner is in
    // the middle.
    QCOMPARE(clickPicture((middle - QPointF(60, 60)).toPoint()), behind);
}

void TestUi::ctrlScrollZoomsTheCanvasAroundThePointer()
{
    waitForThePanels();
    QQuickItem *stage = item(QStringLiteral("CanvasStage"));
    const QQuickItem *canvas = picturedCanvas();
    const Snapshot before = Snapshot::of(m_editor->nodeGraph);
    const auto shown = [stage] { return stage->property("shown").toDouble(); };
    const auto fitted = [stage] { return stage->property("fitted").toBool(); };
    // Where in the picture a point of the window is, 0..1.
    const auto under = [canvas](QPointF at) {
        const QPointF there = canvas->mapFromScene(at);
        return QPointF(there.x() / canvas->width(), there.y() / canvas->height());
    };
    const auto isUnder = [&](QPointF at, QPointF place) {
        return QLineF(under(at), place).length() < 0.0005;
    };
    QVERIFY(fitted());
    const double fit = shown();

    // Without Ctrl there is nowhere to scroll to while all of it is in view.
    const QPoint corner = onPicture(0.1, 0.15);
    const QPointF place = under(corner);
    wheel(corner, {0, 120});
    QVERIFY(fitted());
    QCOMPARE(shown(), fit);

    // Near a corner, where the picture has to be let out of the middle of the panel for it.
    for (int notch = 1; notch <= 12; ++notch) {
        wheel(corner, {0, 120}, Qt::ControlModifier);
        QVERIFY(!fitted());
        QVERIFY2(qAbs(shown() / (fit * std::pow(1.2, notch)) - 1) < 0.001 || shown() == 8.0,
                 qPrintable(QString::number(shown())));
        QVERIFY2(isUnder(corner, place), qPrintable(QString::number(notch)));
    }
    // At either end it stops, and does not slide away instead.
    for (const auto &[angle, end] : {std::pair(2400, 8.0), std::pair(-4800, 0.1)}) {
        wheel(corner, {0, angle}, Qt::ControlModifier);
        QCOMPARE(shown(), end);
        const QPointF there = canvas->mapToScene({});
        wheel(corner, {0, angle}, Qt::ControlModifier);
        QCOMPARE(shown(), end);
        QVERIFY(QLineF(canvas->mapToScene({}), there).length() < 0.01);
    }

    // The two buttons over it are the way back.
    const QPointF middle = stage->mapToScene(stage->boundingRect().center());
    QMetaObject::invokeMethod(stage, "zoomToFull");
    QCOMPARE(shown(), 1.0);
    QMetaObject::invokeMethod(stage, "fit");
    QVERIFY(fitted());
    QCOMPARE(shown(), fit);
    QTRY_VERIFY(qAbs(under(middle).x() - 0.5) < 0.01);
    QCOMPARE(onPicture(0.1, 0.15), corner);

    // Where somebody is looking is not part of the project.
    QVERIFY(Snapshot::of(m_editor->nodeGraph) == before);
    QVERIFY(!m_editor->project.isModified());
    QVERIFY(!history().canUndo());
    NO_QML_WARNINGS();
}

void TestUi::theMiddleButtonMovesTheCanvas()
{
    waitForThePanels();
    QQuickItem *stage = item(QStringLiteral("CanvasStage"));
    const QQuickItem *canvas = picturedCanvas();
    const auto shown = [stage] { return stage->property("shown").toDouble(); };
    const auto pan = [&](QPoint from, QPoint by) {
        const QPointF before = canvas->mapToScene({});
        QTest::mousePress(m_window, Qt::MiddleButton, {}, from);
        QTest::mouseMove(m_window, from + by / 3);
        QTest::qWait(20);
        QTest::mouseMove(m_window, from + by);
        QTest::mouseRelease(m_window, Qt::MiddleButton, {}, from + by);
        QTest::qWait(20);
        return canvas->mapToScene({}) - before;
    };
    const auto near = [](QPointF moved, QPointF by) { return QLineF(moved, by).length() < 0.01; };
    const QPoint middle = onPicture(0.5, 0.5);

    // A press alone moves nothing, and leaves it fitted.
    const double fit = shown();
    QVERIFY(near(pan(middle, {}), {}));
    QVERIFY(stage->property("fitted").toBool());
    // Also when all of it is in view, and at the size it has.
    QVERIFY(near(pan(middle, {60, -25}), {60, -25}));
    QVERIFY(qAbs(shown() - fit) < 0.0001);

    // Far in, and it does not go on gliding afterwards as after a flick.
    wheel(middle, {0, 1200}, Qt::ControlModifier);
    QVERIFY(near(pan(middle, {-90, 45}), {-90, 45}));
    const QPointF there = canvas->mapToScene({});
    QTest::qWait(200);
    QCOMPARE(canvas->mapToScene({}), there);
    QVERIFY(m_editor->nodeGraph.selectedIds().isEmpty());

    // It cannot be lost: some of it is always in the middle or on its way there.
    QMetaObject::invokeMethod(stage, "fit");
    for (int again = 0; again < 8; ++again)
        pan(middle, {300, 0});
    QVERIFY(canvas->mapToScene({}).x() < stage->mapToScene(stage->boundingRect().center()).x() + 1);
    NO_QML_WARNINGS();
}

void TestUi::aMagnifiedCanvasIsLaidOutNoLargerThanTheVideo()
{
    // Every blur and every copy of an element is a texture as large as the canvas item. At 800%
    // of a 4K canvas each would be 30720 pixels wide, which no graphics card has.
    waitForThePanels();
    QQuickItem *stage = item(QStringLiteral("CanvasStage"));
    const QQuickItem *canvas = picturedCanvas();
    for (const QSize size : {QSize(1920, 1080), QSize(3840, 2160)}) {
        m_editor->project.setProperty("canvasWidth", size.width());
        m_editor->project.setProperty("canvasHeight", size.height());
        for (const double zoom : {0.5, 1.0, 3.0, 8.0}) {
            QMetaObject::invokeMethod(stage, "zoomAt", Q_ARG(QVariant, zoom), Q_ARG(QVariant, 10),
                                      Q_ARG(QVariant, 10));
            QVERIFY(qAbs(canvas->width() - size.width() * qMin(zoom, 1.0)) < 0.01);
            const QRectF seen = canvas->mapRectToScene(canvas->boundingRect());
            QVERIFY(qAbs(seen.width() - size.width() * zoom) < 0.01);
            QVERIFY(qAbs(seen.height() - size.height() * zoom) < 0.01);
        }
    }
    QTest::qWait(30);
    NO_QML_WARNINGS();
}

void TestUi::aClickOnAMagnifiedCanvasIsExact()
{
    NEEDS_A_DISPLAY();
    const int behind = fill(QColor(0, 60, 0), 0.5, 1, 1);
    const int box = fill(Qt::red, 0.5, 0.4, 0.4);
    showOnly({behind, box});
    waitForThePanels();
    QQuickItem *stage = item(QStringLiteral("CanvasStage"));
    // The left edge of the box, which stays under the pointer.
    wheel(onPicture(0.3, 0.5), {0, 1800}, Qt::ControlModifier);
    QVERIFY(stage->property("shown").toDouble() > 4);
    const QPoint edge = onPicture(0.3, 0.5);
    // The slack is in pixels of the screen, however large the ones of the picture are.
    QCOMPARE(clickPicture(edge - QPoint(12, 0)), behind);
    QCOMPARE(clickPicture(edge - QPoint(3, 0)), box);
    QCOMPARE(clickPicture(edge + QPoint(12, 0)), box);

    // So is the line round it: dark, light and dark again, some six pixels in all.
    const auto isPlain = [this](QPoint at, QColor colour) {
        const QColor seen = pictureAt(0.3, 0.5, at);
        return qAbs(seen.red() - colour.red()) < 6 && qAbs(seen.green() - colour.green()) < 6
            && qAbs(seen.blue() - colour.blue()) < 6;
    };
    int light = 0;
    QTRY_VERIFY([&] {
        for (int across = -24; across <= 24; ++across)
            light = qMax(light, pictureAt(0.3, 0.5, {across, 0}).blue());
        return light > 150;
    }());
    int drawn = 0;
    for (int across = -40; across <= 40; ++across)
        drawn += !isPlain({across, 0}, QColor(0, 60, 0)) && !isPlain({across, 0}, Qt::red);
    QVERIFY2(drawn > 2 && drawn <= 10, qPrintable(QString::number(drawn)));
    NO_QML_WARNINGS();
}

int main(int argc, char *argv[])
{
    // The editor remembers its panel layout and which sections are folded through
    // QSettings. Point that at an empty folder: a test must neither read the
    // developer's own layout nor write over it. Not QStandardPaths' test mode: that is one
    // folder for every run, and a panel closed by the last run would be closed in this one.
    QTemporaryDir config;
    qputenv("XDG_CONFIG_HOME", config.path().toLocal8Bit());
    qputenv("XDG_CACHE_HOME", config.path().toLocal8Bit());

    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(QStringLiteral("tst_ui"));
    QGuiApplication::setOrganizationName(QStringLiteral("kroma-tests"));
    QQuickStyle::setStyle(QStringLiteral("Basic"));
    // Some tests close the editor's window, and the ones after them still need the program.
    QGuiApplication::setQuitOnLastWindowClosed(false);

    TestUi test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_ui.moc"
