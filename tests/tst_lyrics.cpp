#include "Lyrics.h"
#include "Node.h"

#include <QFile>
#include <QSignalSpy>
#include <QStringEncoder>
#include <QTemporaryDir>
#include <QTest>

#include <algorithm>
#include <numeric>

using namespace mv;

namespace {

/// The lines as "start-end text", which is easier to read in a table and in a failure.
/// A row break is shown as "/", an end that is not known is left out.
QString toString(const Lyrics &lyrics)
{
    QStringList lines;
    for (const LyricLine &line : lyrics.lines) {
        QString text = line.text;
        text.replace(u'\n', u'/');
        lines << QStringLiteral("%1-%2 %3")
                     .arg(line.start, 0, 'f', 3)
                     .arg(line.end < 0 ? QString() : QString::number(line.end, 'f', 3), text);
    }
    if (lyrics.untimed)
        lines << QStringLiteral("untimed %1").arg(lyrics.untimed);
    return lines.join(QStringLiteral(" | "));
}

/// What a node shows at one moment, in a word: "one 0.50", "one 0.25 leaving", or "".
QString shownAt(LyricsNode &node, double seconds, double speed = 1.0)
{
    node.showAt(seconds, speed);
    if (node.line().isEmpty())
        return node.amounts().isEmpty() && node.pieces().isEmpty() ? QString()
                                                                   : QStringLiteral("something left over");
    QStringList amounts;
    for (const qreal amount : node.amounts())
        amounts << QString::number(amount, 'f', 2);
    return node.line() + u' ' + amounts.join(u' ')
        + (node.isLeaving() ? QStringLiteral(" leaving") : QString());
}

} // namespace

/// Lyrics, from the file to where each letter is at one moment. Headless: that it is drawn there
/// is tst_canvas's.
class TestLyrics : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void readsWhatFilesContain_data();
    void readsWhatFilesContain();
    void readsEveryEncoding_data();
    void readsEveryEncoding();
    void aFileThatIsNoLyricsIsRefused_data();
    void aFileThatIsNoLyricsIsRefused();

    void aLineIsOnFromItsTimeToItsEnd_data();
    void aLineIsOnFromItsTimeToItsEnd();
    void aLineComesOnAndGoesOff();
    void theSpeedMovesTheTimesAndNotTheFade();
    void aDelayIsInTheSongsTime();
    void aShortLineSharesItsTime();
    void wordsAndLetters_data();
    void wordsAndLetters();
    void piecesTakeTurns_data();
    void piecesTakeTurns();
    void everyPieceGetsThere();
    void everyOrderIsOneOfThePieces();
    void randomIsTheSameEveryTime();
    void movementsStartAndEndInPlace();
    void goingOffHasSettingsOfItsOwn();
    void anyOrderOfFramesGivesTheSame();
    void nothingIsSaidWhileNothingMoves();
    void theCapitalsAreTheSettings();
    void theNodeSaysWhatItRead();
    void aFileIsReadWholeOrNotAtAll();
};

void TestLyrics::readsWhatFilesContain_data()
{
    QTest::addColumn<QString>("lrc");
    QTest::addColumn<QString>("lines");
    const auto row = [](const char *name, const char *lrc, const char *lines) {
        QTest::newRow(name) << QString::fromUtf8(lrc) << QString::fromUtf8(lines);
    };

    row("nothing", "", "");
    row("only line ends", "\n\n\r\n", "");
    row("whole seconds", "[01:02]one", "62.000- one");
    row("tenths", "[00:01.5]one", "1.500- one");
    row("hundredths", "[00:01.05]one", "1.050- one");
    row("thousandths", "[00:01.005]one", "1.005- one");
    row("a colon for the point", "[00:01:50]one", "1.500- one");
    row("a comma for the point", "[00:01,50]one", "1.500- one");
    row("over an hour and a half", "[95:00.00]one", "5700.000- one");
    row("one digit", "[1:2.5]one", "62.500- one");
    row("a space after the time", "[00:01.00] one ", "1.000- one");
    row("Windows line ends", "[00:01.00]one\r\n[00:02.00]two\r\n", "1.000- one | 2.000- two");
    row("old Mac line ends", "[00:01.00]one\r[00:02.00]two", "1.000- one | 2.000- two");

    row("a chorus", "[00:10.00][00:30.00] [00:20.00]again", "10.000- again | 20.000- again | 30.000- again");
    row("out of order", "[00:03.00]three\n[00:01.00]one\n[00:02.00]two", "1.000- one | 2.000- two | 3.000- three");
    row("a translation", "[00:01.00]eins\n[00:01.00]one\n[00:02.00]zwei", "1.000- eins/one | 2.000- zwei");
    row("a translation further down", "[00:01.00]eins\n[00:02.00]zwei\n[00:01.00]one\n[00:02.00]two",
        "1.000- eins/one | 2.000- zwei/two");

    row("an empty line ends the one before", "[00:01.00]one\n[00:03.00]\n[00:05.00]two",
        "1.000-3.000 one | 5.000- two");
    row("an empty line at the very end", "[00:01.00]one\n[00:03.00] ", "1.000-3.000 one");
    row("nothing but empty lines", "[00:01.00]\n[00:03.00]", "");
    row("an empty line at a line's own time", "[00:01.00]\n[00:01.00]one\n[00:02.00]two", "1.000- one | 2.000- two");
    row("two empty lines", "[00:01.00]one\n[00:03.00]\n[00:04.00]", "1.000-3.000 one");

    row("times of words", "[00:01.00]<00:01.00>one <00:01.50>two", "1.000- one two");
    row("and of the end", "[00:01.00]<00:01.00>one <00:01.50>two<00:02.25>", "1.000-2.250 one two");
    row("spaces around them", "[00:01.00] <00:01.00> one <00:01.50> two <00:02.25> ", "1.000-2.250 one two");
    row("square ones", "[00:01.00]one [00:01.50]two[00:02.25]", "1.000-2.250 one two");
    row("inside a word", "[00:01.00]o<00:01.20>ne", "1.000- one");
    row("an end in a chorus is its first", "[00:01.00][00:09.00]one<00:02.00>", "1.000-2.000 one | 9.000- one");
    row("an end before the start", "[00:05.00]one<00:02.00>", "5.000- one");
    row("the later end of two rows", "[00:01.00]eins<00:02.00>\n[00:01.00]one<00:03.00>", "1.000-3.000 eins/one");

    row("sooner", "[offset:500]\n[00:01.00]one", "0.500- one");
    row("sooner, with a sign", "[offset:+500]\n[00:01.00]one<00:02.00>", "0.500-1.500 one");
    row("later", "[offset: -250 ]\n[00:01.00]one", "1.250- one");
    row("said at the end", "[00:01.00]one\n[offset:500]", "0.500- one");
    row("in capitals", "[OFFSET:500]\n[00:01.00]one", "0.500- one");
    row("an offset that is no number", "[offset:soon]\n[00:01.00]one", "1.000- one");

    row("tags", "[ti:Title]\n[ar:Someone]\n[length:03:20]\n[by:a: b]\n[#:note]\n[00:01.00]one", "1.000- one");
    row("no times at all", "one\n\ntwo", "untimed 2");
    row("some have none", "[00:01.00]one\ntwo\n[Chorus]\n[00:03.00]three", "1.000- one | 3.000- three | untimed 2");
    row("brackets that are words", "[00:01.00][softly] one [again]", "1.000- [softly] one [again]");
    row("less than and more than", "[00:01.00]1 < 2 > 0", "1.000- 1 < 2 > 0");
    row("not Latin", "[00:01.00]君の名は\n[00:02.00]naïve 🎵", "1.000- 君の名は | 2.000- naïve 🎵");
}

void TestLyrics::readsWhatFilesContain()
{
    QFETCH(QString, lrc);
    QFETCH(QString, lines);
    QCOMPARE(toString(readLyrics(lrc)), lines);
}

void TestLyrics::readsEveryEncoding_data()
{
    QTest::addColumn<QByteArray>("bytes");
    const QString text = QStringLiteral("[00:01.00]Café\n[00:02.00]là");
    const auto encoded = [&text](QStringConverter::Encoding encoding, bool mark) {
        QStringEncoder encoder(encoding, mark ? QStringConverter::Flag::WriteBom
                                              : QStringConverter::Flag::Default);
        return QByteArray(encoder(text));
    };
    QTest::newRow("UTF-8") << encoded(QStringConverter::Utf8, false);
    QTest::newRow("UTF-8, marked") << encoded(QStringConverter::Utf8, true);
    QTest::newRow("UTF-16, little end first") << encoded(QStringConverter::Utf16LE, true);
    QTest::newRow("UTF-16, big end first") << encoded(QStringConverter::Utf16BE, true);
    QTest::newRow("Latin-1") << encoded(QStringConverter::Latin1, false);
    QTest::newRow("Windows line ends") << encoded(QStringConverter::Utf8, false).replace("\n", "\r\n");
}

void TestLyrics::readsEveryEncoding()
{
    QFETCH(QByteArray, bytes);
    QTemporaryDir dir;
    QFile file(dir.filePath(QStringLiteral("song.lrc")));
    QVERIFY(file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size());
    file.close();

    const LyricsFile read = loadLyricsFile(file.fileName());
    QCOMPARE(read.error, QString());
    // As it goes into the project and the inspector: no mark, and one kind of line end.
    QCOMPARE(read.text, QStringLiteral("[00:01.00]Café\n[00:02.00]là"));
}

void TestLyrics::aFileThatIsNoLyricsIsRefused_data()
{
    QTest::addColumn<QByteArray>("bytes");
    QTest::newRow("a picture") << QByteArray::fromHex("89504e470d0a1a0a0000000d49484452");
    QTest::newRow("too large") << QByteArray(2 * 1024 * 1024, 'a');
    QTest::newRow("empty") << QByteArray();
}

void TestLyrics::aFileThatIsNoLyricsIsRefused()
{
    QFETCH(QByteArray, bytes);
    QTemporaryDir dir;
    QFile file(dir.filePath(QStringLiteral("song.lrc")));
    QVERIFY(file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size());
    file.close();

    const auto refused = [](const QString &path) {
        const LyricsFile read = loadLyricsFile(path);
        return read.text.isEmpty() && !read.error.isEmpty();
    };
    QVERIFY(refused(file.fileName()));
    QVERIFY(refused(dir.path()));
    QVERIFY(refused(dir.filePath(QStringLiteral("not here.lrc"))));
}

void TestLyrics::aLineIsOnFromItsTimeToItsEnd_data()
{
    QTest::addColumn<QString>("lrc");
    QTest::addColumn<double>("from");
    QTest::addColumn<double>("to");
    // Gone 0.1 s before the next, and after 5 s at the latest.
    QTest::newRow("until its own end") << "[00:10.00]one<00:12.00>\n[00:20.00]two" << 10.0 << 12.0;
    QTest::newRow("until an empty line") << "[00:10.00]one\n[00:12.00]\n[00:20.00]two" << 10.0 << 12.0;
    QTest::newRow("until the next") << "[00:10.00]one\n[00:13.00]two" << 10.0 << 12.9;
    QTest::newRow("until it has been long enough") << "[00:10.00]one\n[00:40.00]two" << 10.0 << 15.0;
    QTest::newRow("the last") << "[00:10.00]one" << 10.0 << 15.0;
    QTest::newRow("its own end can be further off") << "[00:10.00]one<00:19.00>" << 10.0 << 19.0;
    QTest::newRow("but not past the next") << "[00:10.00]one<00:19.00>\n[00:13.00]two" << 10.0 << 12.9;
    QTest::newRow("nor an empty line's") << "[00:10.00]one\n[00:13.00]\n[00:13.05]two" << 10.0 << 12.95;
}

void TestLyrics::aLineIsOnFromItsTimeToItsEnd()
{
    QFETCH(QString, lrc);
    QFETCH(double, from);
    QFETCH(double, to);
    LyricsNode node;
    node.setProperty("lyrics", lrc);
    node.setProperty("inTime", 0.0);
    node.setProperty("outTime", 0.0);
    QCOMPARE(shownAt(node, from - 0.001), QString());
    QCOMPARE(shownAt(node, from + 0.001), QStringLiteral("one 1.00"));
    QCOMPARE(shownAt(node, (from + to) / 2), QStringLiteral("one 1.00"));
    QCOMPARE(shownAt(node, to - 0.001), QStringLiteral("one 1.00"));
    QCOMPARE(shownAt(node, to + 0.001), QString());
}

void TestLyrics::aLineComesOnAndGoesOff()
{
    LyricsNode node;
    node.setProperty("lyrics", QStringLiteral("[00:10.00]one\n[00:12.00]"));
    node.setProperty("inTime", 0.2);
    node.setProperty("outTime", 0.4);
    QCOMPARE(shownAt(node, 10.05), QStringLiteral("one 0.25"));
    QCOMPARE(shownAt(node, 10.15), QStringLiteral("one 0.75"));
    QCOMPARE(shownAt(node, 10.21), QStringLiteral("one 1.00"));
    QCOMPARE(shownAt(node, 11.59), QStringLiteral("one 1.00"));
    QCOMPARE(shownAt(node, 11.70), QStringLiteral("one 0.75 leaving"));
    QCOMPARE(shownAt(node, 11.90), QStringLiteral("one 0.25 leaving"));
    QCOMPARE(node.pieces(), (QVariantList{QVariantMap{{"text", "one"}, {"at", 0}}}));
}

void TestLyrics::theSpeedMovesTheTimesAndNotTheFade()
{
    LyricsNode node;
    node.setProperty("lyrics", QStringLiteral("[01:00.00]one\n[02:00.00]two\n[02:02.50]three"));
    // At 1.25 the song gets to 60 s in 48.
    QCOMPARE(shownAt(node, 47.99, 1.25), QString());
    QCOMPARE(shownAt(node, 48.1, 1.25), QStringLiteral("one 0.50"));
    // The 5 s it may stay are the song's: 4 here.
    QCOMPARE(shownAt(node, 51.9, 1.25), QStringLiteral("one 0.50 leaving"));
    QCOMPARE(shownAt(node, 52.01, 1.25), QString());
    // The 0.1 s of nothing before the next line are not. That starts at 98.
    QCOMPARE(shownAt(node, 97.8, 1.25), QStringLiteral("two 0.50 leaving"));
    QCOMPARE(shownAt(node, 97.91, 1.25), QString());
    // Half as fast.
    QCOMPARE(shownAt(node, 120.1, 0.5), QStringLiteral("one 0.50"));
}

void TestLyrics::aDelayIsInTheSongsTime()
{
    LyricsNode node;
    node.setProperty("lyrics", QStringLiteral("[00:10.00]one\n[00:12.00]"));
    node.setProperty("inTime", 0.0);
    node.setProperty("outTime", 0.0);
    node.setProperty("delay", 5.0);
    QCOMPARE(shownAt(node, 14.9), QString());
    QCOMPARE(shownAt(node, 15.1), QStringLiteral("one 1.00"));
    QCOMPARE(shownAt(node, 17.1), QString());
    QCOMPARE(shownAt(node, 7.6, 2.0), QStringLiteral("one 1.00"));
    QCOMPARE(shownAt(node, 7.4, 2.0), QString());
    node.setProperty("delay", -20.0);
    QCOMPARE(shownAt(node, 0.0), QString()); // over before the track starts
}

void TestLyrics::aShortLineSharesItsTime()
{
    LyricsNode node;
    node.setProperty("lyrics", QStringLiteral("[00:10.00]one\n[00:10.20]"));
    QCOMPARE(shownAt(node, 10.05), QStringLiteral("one 0.50"));
    QCOMPARE(shownAt(node, 10.15), QStringLiteral("one 0.50 leaving"));
    // In proportion: three quarters of it for one that takes three times as long.
    node.setProperty("inTime", 0.6);
    QCOMPARE(shownAt(node, 10.075), QStringLiteral("one 0.50"));
    QCOMPARE(shownAt(node, 10.175), QStringLiteral("one 0.50 leaving"));
}

void TestLyrics::wordsAndLetters_data()
{
    QTest::addColumn<QString>("line");
    QTest::addColumn<QString>("words");
    QTest::addColumn<QString>("letters");
    const auto row = [](const char *name, const char *line, const char *words, const char *letters) {
        QTest::newRow(name) << QString::fromUtf8(line) << QString::fromUtf8(words)
                            << QString::fromUtf8(letters);
    };
    row("words", "So we go", "So@0 we@3 go@6", "S@0 o@1 w@3 e@4 g@6 o@7");
    row("more room than one space", " So  we ", "So@1 we@5", "S@1 o@2 w@5 e@6");
    row("two rows", "So\nwe", "So@0 we@3", "S@0 o@1 w@3 e@4");
    row("punctuation", "Oh, no!", "Oh,@0 no!@4", "O@0 h@1 ,@2 n@4 o@5 !@6");
    // Whatever somebody would call one letter stays in one piece, however many characters it is.
    row("an accent of its own", "ne\u0301e", "ne\u0301e@0", "n@0 e\u0301@1 e@3");
    row("a picture", "a\U0001F30A", "a\U0001F30A@0", "a@0 \U0001F30A@1");
    row("a picture of several", "\U0001F469\u200D\U0001F467 a", "\U0001F469\u200D\U0001F467@0 a@6",
        "\U0001F469\u200D\U0001F467@0 a@6");
    row("Japanese", "夜の海", "夜の海@0", "夜@0 の@1 海@2");
    // Letters that join would change their shape on their own, so these words stay whole. The
    // others in the line do not have to.
    row("Arabic", "أضواء على go", "أضواء@0 على@6 go@10", "أضواء@0 على@6 g@10 o@11");
    row("Hindi", "नमस्ते go", "नमस्ते@0 go@7", "नमस्ते@0 g@7 o@8");
}

void TestLyrics::wordsAndLetters()
{
    QFETCH(QString, line);
    QFETCH(QString, words);
    QFETCH(QString, letters);
    const auto split = [&line](LyricUnit unit) {
        QStringList pieces;
        const QVector<LyricPiece> all = splitLine(line, unit);
        for (const LyricPiece &piece : all)
            pieces << piece.text + u'@' + QString::number(piece.at);
        return pieces.join(u' ');
    };
    QCOMPARE(split(LyricUnit::Words), words);
    QCOMPARE(split(LyricUnit::Letters), letters);
    QCOMPARE(split(LyricUnit::Line), line + QStringLiteral("@0"));
}

void TestLyrics::piecesTakeTurns_data()
{
    QTest::addColumn<double>("overlap");
    QTest::addColumn<QString>("order");
    QTest::addColumn<QString>("half");
    QTest::addColumn<QString>("halfGone");
    // Four words, half way through coming on and half way through going off.
    QTest::newRow("one after another") << 0.0 << "forward" << "1.00 1.00 0.00 0.00" << "0.00 0.00 1.00 1.00";
    QTest::newRow("all at once") << 1.0 << "forward" << "0.50 0.50 0.50 0.50" << "0.50 0.50 0.50 0.50";
    // Each takes two fifths of the time and starts one fifth after the one before.
    QTest::newRow("half and half") << 0.5 << "forward" << "1.00 0.75 0.25 0.00" << "0.00 0.25 0.75 1.00";
    QTest::newRow("last to first") << 0.5 << "backward" << "0.00 0.25 0.75 1.00" << "1.00 0.75 0.25 0.00";
    QTest::newRow("from the middle") << 0.0 << "middle" << "0.00 1.00 1.00 0.00" << "1.00 0.00 0.00 1.00";
    // Past either end of the range is the end of it.
    QTest::newRow("less than nothing") << -2.0 << "forward" << "1.00 1.00 0.00 0.00" << "0.00 0.00 1.00 1.00";
    QTest::newRow("more than all") << 3.0 << "forward" << "0.50 0.50 0.50 0.50" << "0.50 0.50 0.50 0.50";
}

void TestLyrics::piecesTakeTurns()
{
    QFETCH(double, overlap);
    QFETCH(QString, order);
    QFETCH(QString, half);
    QFETCH(QString, halfGone);
    LyricsNode node;
    node.setProperty("lyrics", QStringLiteral("[00:10.00]a b c d\n[00:20.00]"));
    for (const char *way : {"in", "out"}) {
        const QByteArray name(way);
        node.setProperty(name + "Time", 2.0);
        node.setProperty(name + "Pieces", QStringLiteral("words"));
        node.setProperty(name + "Overlap", overlap);
        node.setProperty(name + "Order", order);
    }
    QCOMPARE(shownAt(node, 11.0), QStringLiteral("a b c d ") + half);
    QCOMPARE(shownAt(node, 15.0), QStringLiteral("a b c d 1.00 1.00 1.00 1.00"));
    QCOMPARE(shownAt(node, 19.0), QStringLiteral("a b c d ") + halfGone + QStringLiteral(" leaving"));
}

void TestLyrics::everyPieceGetsThere()
{
    // All the way, and not to 0.9999999999: that is a line drawn as one that is still moving,
    // for as long as it is on.
    LyricsNode node;
    node.setProperty("inPieces", QStringLiteral("letters"));
    node.setProperty("inTime", 0.3);
    for (int letters = 1; letters < 60; ++letters) {
        node.setProperty("lyrics", QStringLiteral("[00:01.00]") + QString(letters, u'a'));
        for (const double overlap : {0.0, 0.1, 0.33, 0.5, 0.7, 1.0}) {
            node.setProperty("inOverlap", overlap);
            node.showAt(3.0, 1.0);
            QCOMPARE(node.amounts().size(), letters);
            for (const qreal amount : node.amounts())
                QVERIFY2(amount == 1.0, qPrintable(QStringLiteral("%1 letters, overlap %2").arg(letters).arg(overlap)));
        }
    }
}

void TestLyrics::everyOrderIsOneOfThePieces()
{
    for (int count = 0; count < 9; ++count) {
        for (const LyricOrder order : {LyricOrder::Forward, LyricOrder::Backward, LyricOrder::Random}) {
            QVector<int> places = pieceOrder(count, order, 7);
            std::sort(places.begin(), places.end());
            QVector<int> each(count);
            std::iota(each.begin(), each.end(), 0);
            QCOMPARE(places, each);
        }
    }
    QCOMPARE(pieceOrder(5, LyricOrder::Middle, 0), (QVector<int>{2, 1, 0, 1, 2}));
    QCOMPARE(pieceOrder(4, LyricOrder::Middle, 0), (QVector<int>{1, 0, 0, 1}));
}

void TestLyrics::randomIsTheSameEveryTime()
{
    // On every computer, too, or a video exported on another would not be the one that was
    // previewed. So the numbers are written out.
    QCOMPARE(pieceOrder(8, LyricOrder::Random, 0), (QVector<int>{2, 5, 0, 3, 4, 6, 1, 7}));
    QCOMPARE(pieceOrder(8, LyricOrder::Random, 1), (QVector<int>{4, 3, 2, 7, 5, 6, 0, 1}));

    // Every line of a song has one of its own.
    QSet<QString> orders;
    for (quint32 line = 0; line < 40; ++line) {
        QStringList places;
        const QVector<int> order = pieceOrder(8, LyricOrder::Random, line);
        for (const int place : order)
            places << QString::number(place);
        orders << places.join(u' ');
    }
    QVERIFY(orders.size() >= 38);

    LyricsNode node;
    node.setProperty("lyrics", QStringLiteral("[00:01.00]a b c d e f g h\n[00:05.00]a b c d e f g h\n[00:09.00]"));
    node.setProperty("inPieces", QStringLiteral("words"));
    node.setProperty("inOrder", QStringLiteral("random"));
    const QString first = shownAt(node, 1.1);
    QVERIFY(shownAt(node, 5.1) != first);
    QCOMPARE(shownAt(node, 1.1), first);
}

void TestLyrics::movementsStartAndEndInPlace()
{
    for (const LyricMovement movement : {LyricMovement::Even, LyricMovement::Soft, LyricMovement::Overshoot}) {
        QCOMPARE(settle(0.0, movement), 0.0);
        QCOMPARE(settle(1.0, movement), 1.0);
        QCOMPARE(settle(-0.5, movement), 0.0);
        QCOMPARE(settle(1.5, movement), 1.0);
    }
    QCOMPARE(settle(0.25, LyricMovement::Even), 0.25);
    QCOMPARE(settle(0.5, LyricMovement::Soft), 0.875);
    double most = 0.0;
    for (int i = 0; i <= 100; ++i) {
        const double soft = settle(i / 100.0, LyricMovement::Soft);
        QVERIFY(soft >= settle((i - 1) / 100.0, LyricMovement::Soft));
        most = std::max(most, settle(i / 100.0, LyricMovement::Overshoot));
    }
    QVERIFY2(most > 1.09 && most < 1.11, qPrintable(QString::number(most)));

    LyricsNode node;
    node.setProperty("lyrics", QStringLiteral("[00:10.00]one\n[00:20.00]"));
    node.setProperty("inTime", 1.0);
    node.setProperty("outTime", 1.0);
    node.setProperty("inMovement", QStringLiteral("soft"));
    node.setProperty("outMovement", QStringLiteral("soft"));
    QCOMPARE(shownAt(node, 10.5), QStringLiteral("one 0.88"));
    QCOMPARE(shownAt(node, 15.0), QStringLiteral("one 1.00"));
    QCOMPARE(shownAt(node, 19.5), QStringLiteral("one 0.88 leaving"));
    QCOMPARE(shownAt(node, 19.9), QStringLiteral("one 0.27 leaving"));
}

void TestLyrics::goingOffHasSettingsOfItsOwn()
{
    LyricsNode node;
    node.setProperty("lyrics", QStringLiteral("[00:10.00]So we\n[00:20.00]"));
    node.setProperty("inPieces", QStringLiteral("letters"));
    node.setProperty("outPieces", QStringLiteral("words"));
    const auto pieces = [&node](double seconds) {
        node.showAt(seconds, 1.0);
        QStringList texts;
        for (const QVariant &piece : node.pieces())
            texts << piece.toMap().value(QStringLiteral("text")).toString();
        return texts.join(u'|');
    };
    QCOMPARE(pieces(10.1), QStringLiteral("S|o|w|e"));
    QCOMPARE(pieces(15.0), QStringLiteral("S|o|w|e"));
    QCOMPARE(pieces(19.9), QStringLiteral("So|we"));
    QCOMPARE(node.amounts().size(), 2);

    // In the capitals it is shown in, which can be more letters than were written.
    node.setProperty("capitals", QStringLiteral("upper"));
    node.setProperty("lyrics", QStringLiteral("[00:10.00]Maß\n[00:20.00]"));
    QCOMPARE(pieces(15.0), QStringLiteral("M|A|S|S"));
    QCOMPARE(node.amounts().size(), 4);
}

void TestLyrics::anyOrderOfFramesGivesTheSame()
{
    LyricsNode node;
    node.setProperty("inPieces", QStringLiteral("letters"));
    node.setProperty("inOrder", QStringLiteral("random"));
    node.setProperty("inMovement", QStringLiteral("overshoot"));
    node.setProperty("outPieces", QStringLiteral("letters"));
    node.setProperty("outOrder", QStringLiteral("random"));
    node.setProperty("lyrics", QStringLiteral("[00:01.00]one\n[00:01.80]two\n[00:02.50]\n[00:02.90]three<00:03.60>"));
    QStringList forwards;
    for (int frame = 0; frame < 240; ++frame)
        forwards << shownAt(node, frame / 60.0);
    QVERIFY(forwards.contains(QStringLiteral("three 1.00 1.00 1.00 1.00 1.00")));
    for (int frame = 239; frame >= 0; --frame)
        QCOMPARE(shownAt(node, frame / 60.0), forwards.at(frame));
    for (int i = 0; i < 240; ++i) {
        const int frame = i * 97 % 240;
        QCOMPARE(shownAt(node, frame / 60.0), forwards.at(frame));
    }
}

void TestLyrics::nothingIsSaidWhileNothingMoves()
{
    LyricsNode node;
    node.setProperty("lyrics", QStringLiteral("[00:01.00]one\n[00:03.00]"));
    QSignalSpy line(&node, &LyricsNode::lineChanged);
    QSignalSpy moved(&node, &LyricsNode::moved);
    QSignalSpy changed(&node, &Node::changed);
    for (int frame = 0; frame < 60; ++frame)
        node.showAt(frame / 60.0, 1.0);
    QCOMPARE(line.count() + moved.count(), 0);
    node.showAt(1.1, 1.0);
    QCOMPARE(line.count(), 1);
    QCOMPARE(moved.count(), 1);
    node.showAt(1.15, 1.0);
    QCOMPARE(line.count(), 1);
    QCOMPARE(moved.count(), 2);
    node.showAt(1.5, 1.0);
    moved.clear();
    for (int frame = 0; frame < 60; ++frame)
        node.showAt(1.5 + frame / 60.0, 1.0);
    QCOMPARE(line.count(), 1);
    QCOMPARE(moved.count(), 0);
    node.showAt(3.5, 1.0);
    QCOMPARE(line.count(), 2);
    // Not an edit: the project is as it was.
    QCOMPARE(changed.count(), 0);
}

void TestLyrics::theCapitalsAreTheSettings()
{
    LyricsNode node;
    node.setProperty("lyrics", QStringLiteral("[00:01.00]Straße, É là"));
    node.showAt(2.0, 1.0);
    QCOMPARE(node.line(), QStringLiteral("Straße, É là"));
    node.setProperty("capitals", QStringLiteral("upper"));
    node.showAt(2.0, 1.0);
    QCOMPARE(node.line(), QStringLiteral("STRASSE, É LÀ"));
    node.setProperty("capitals", QStringLiteral("lower"));
    node.showAt(2.0, 1.0);
    QCOMPARE(node.line(), QStringLiteral("straße, é là"));
}

void TestLyrics::theNodeSaysWhatItRead()
{
    LyricsNode node;
    QCOMPARE(node.lineCount(), 0);
    node.setProperty("lyrics", QStringLiteral("what\n[00:10.00]one\n[02:27.00]two"));
    QCOMPARE(node.lineCount(), 2);
    QCOMPARE(node.untimedLines(), 1);
    QCOMPARE(node.firstTime(), 10.0);
    QCOMPARE(node.lastTime(), 147.0);
    node.setProperty("lyrics", QStringLiteral("[00:10.00]one\n[00:12.00]"));
    QCOMPARE(node.untimedLines(), 0);
    QCOMPARE(node.lastTime(), 12.0);
}

void TestLyrics::aFileIsReadWholeOrNotAtAll()
{
    QTemporaryDir dir;
    QFile file(dir.filePath(QStringLiteral("a song.lrc")));
    QVERIFY(file.open(QIODevice::WriteOnly) && file.write("[00:01.00]one\r\n") > 0);
    file.close();

    LyricsNode node;
    QSignalSpy changed(&node, &Node::changed);
    QCOMPARE(node.readFile(QUrl::fromLocalFile(file.fileName())), QString());
    QCOMPARE(node.property("lyrics").toString(), QStringLiteral("[00:01.00]one\n"));
    QCOMPARE(changed.count(), 1);

    QVERIFY(node.readFile(QUrl::fromLocalFile(dir.path())).contains(QStringLiteral("could not be opened")));
    QCOMPARE(node.property("lyrics").toString(), QStringLiteral("[00:01.00]one\n"));
    QCOMPARE(changed.count(), 1);
}

QTEST_GUILESS_MAIN(TestLyrics)
#include "tst_lyrics.moc"
