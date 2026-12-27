#include "Lyrics.h"

#include <QFile>
#include <QFileInfo>
#include <QObject>
#include <QRegularExpression>
#include <QStringDecoder>
#include <QStringList>
#include <QTextBoundaryFinder>

#include <algorithm>
#include <cmath>
#include <map>

namespace mv {
namespace {

/// A time in either kind of bracket. The seconds may have one, two or three digits after a
/// point, a comma or a colon.
const QRegularExpression &timePattern()
{
    static const QRegularExpression pattern(
        QStringLiteral("[\\[<](\\d{1,3}):(\\d{1,2})(?:[.,:](\\d{1,3}))?[\\]>]"));
    return pattern;
}

/// In milliseconds and whole, so that two lines at one time are found to be at one time.
qint64 msOf(const QRegularExpressionMatch &time)
{
    const QString fraction = time.captured(3).leftJustified(3, u'0');
    return time.captured(1).toLongLong() * 60'000 + time.captured(2).toLongLong() * 1000
        + fraction.toLongLong();
}

struct Row
{
    QString text;
    qint64 end = -1;
};

/// Takes the times out of the middle of a line, which say when each word is sung. One with
/// nothing after it is when the last word is over.
Row withoutTimes(const QString &written)
{
    Row row;
    qsizetype from = 0;
    auto times = timePattern().globalMatch(written);
    while (times.hasNext()) {
        const QRegularExpressionMatch time = times.next();
        row.text += QStringView(written).sliced(from, time.capturedStart() - from);
        from = time.capturedEnd();
        if (QStringView(written).sliced(from).trimmed().isEmpty())
            row.end = msOf(time);
    }
    if (from == 0) {
        row.text = written.trimmed();
        return row;
    }
    row.text += QStringView(written).sliced(from);
    // There was a space on either side of some of them.
    row.text = row.text.simplified();
    return row;
}

/// Does a letter of this word look different beside its neighbours than on its own?
bool joinsItsLetters(const QString &word)
{
    const QList<uint> characters = word.toUcs4();
    return std::any_of(characters.cbegin(), characters.cend(), [](char32_t c) {
        switch (QChar::joiningType(c)) {
        case QChar::Joining_Dual:
        case QChar::Joining_Right:
        case QChar::Joining_Left:
            return true;
        default:
            // Class 9 is the mark that has the scripts of India and around it stack two letters.
            return QChar::combiningClass(c) == 9;
        }
    });
}

} // namespace

Lyrics readLyrics(const QString &lrc)
{
    static const QRegularExpression lineEnd(QStringLiteral("\r\n|\r|\n"));
    // [ar:Somebody], [offset:200]. A name starts with a letter, where a time has a digit.
    static const QRegularExpression tag(QStringLiteral("^\\s*\\[([a-zA-Z#][^:\\]]*):(.*)\\]\\s*$"));

    Lyrics lyrics;
    qint64 offset = 0;
    // In the order of their times, and rows that share one in the order of the file. An empty row
    // is kept: it is what clears the screen.
    std::map<qint64, QVector<Row>> rowsAt;

    const QStringList written = lrc.split(lineEnd);
    for (const QString &line : written) {
        QVector<qint64> starts;
        qsizetype from = 0;
        for (;;) {
            while (from < line.size() && line.at(from).isSpace())
                ++from;
            if (from >= line.size() || line.at(from) != u'[')
                break;
            const QRegularExpressionMatch time = timePattern().match(
                line, from, QRegularExpression::NormalMatch,
                QRegularExpression::AnchorAtOffsetMatchOption);
            if (!time.hasMatch())
                break;
            starts << msOf(time);
            from = time.capturedEnd();
        }

        if (starts.isEmpty()) {
            const QRegularExpressionMatch known = tag.match(line);
            if (!known.hasMatch())
                lyrics.untimed += !line.trimmed().isEmpty();
            else if (known.captured(1).trimmed().compare(QLatin1String("offset"), Qt::CaseInsensitive) == 0)
                offset = known.captured(2).trimmed().toLongLong(); // 0 for what is no number
            continue;
        }

        const Row row = withoutTimes(line.sliced(from));
        for (const qint64 start : std::as_const(starts))
            rowsAt[start] << row;
    }

    // Above 0 is sooner.
    const auto seconds = [offset](qint64 ms) { return double(ms - offset) / 1000.0; };
    bool open = false; // is the last line one that nothing has ended yet?
    for (const auto &[start, rows] : rowsAt) {
        LyricLine line;
        line.start = seconds(start);
        qint64 end = -1;
        QStringList texts;
        for (const Row &row : rows) {
            if (row.text.isEmpty())
                continue;
            texts << row.text;
            end = std::max(end, row.end);
        }
        if (texts.isEmpty()) {
            if (open)
                lyrics.lines.last().end = line.start;
            open = false;
            continue;
        }
        // A line that is repeated has the end of its first time only.
        if (end > start)
            line.end = seconds(end);
        line.text = texts.join(u'\n');
        lyrics.lines << line;
        open = line.end < 0;
    }
    return lyrics;
}

LyricsFile loadLyricsFile(const QString &path)
{
    // The words of a long song are a few kilobytes.
    constexpr qint64 kMost = 1024 * 1024;

    const QFileInfo info(path);
    const QString name = info.fileName();
    QFile file(path);
    if (info.isDir() || !file.open(QIODevice::ReadOnly))
        return {{}, QObject::tr("%1 could not be opened.").arg(name)};
    const LyricsFile noLyrics{{}, QObject::tr("%1 is not a file of lyrics.").arg(name)};
    if (file.size() > kMost)
        return noLyrics;
    const QByteArray bytes = file.readAll();

    // By its mark, or by the bracket nearly every one of these files starts with. Failing both it
    // is UTF-8, unless that makes no sense of it.
    QStringDecoder decoder(QStringConverter::encodingForData(bytes, u'[')
                               .value_or(QStringConverter::Utf8));
    QString text = decoder(bytes);
    if (decoder.hasError())
        text = QString::fromLatin1(bytes);
    if (text.trimmed().isEmpty() || text.contains(QChar(0)))
        return noLyrics;

    text.replace(QLatin1String("\r\n"), QLatin1String("\n"));
    text.replace(u'\r', u'\n');
    return {text, {}};
}

QVector<LyricPiece> splitLine(const QString &line, LyricUnit unit)
{
    if (unit == LyricUnit::Line)
        return {{line, 0}};

    QVector<LyricPiece> pieces;
    for (qsizetype at = 0; at < line.size();) {
        if (line.at(at).isSpace()) {
            ++at;
            continue;
        }
        qsizetype end = at;
        while (end < line.size() && !line.at(end).isSpace())
            ++end;
        const QString word = line.mid(at, end - at);
        if (unit == LyricUnit::Words || joinsItsLetters(word)) {
            pieces << LyricPiece{word, int(at)};
        } else {
            QTextBoundaryFinder letters(QTextBoundaryFinder::Grapheme, word);
            for (qsizetype from = 0, to = 0; (to = letters.toNextBoundary()) > 0; from = to)
                pieces << LyricPiece{word.mid(from, to - from), int(at + from)};
        }
        at = end;
    }
    return pieces;
}

QVector<int> pieceOrder(int count, LyricOrder order, quint32 seed)
{
    QVector<int> places(count);
    for (int i = 0; i < count; ++i) {
        switch (order) {
        case LyricOrder::Backward: places[i] = count - 1 - i; break;
        // Twice the distance from the middle, halved: 0 for the one there, or for the two.
        case LyricOrder::Middle: places[i] = std::abs(2 * i - (count - 1)) / 2; break;
        default: places[i] = i; break;
        }
    }
    if (order == LyricOrder::Random) {
        // Our own, down to the last digit. What std::shuffle and its distributions do with a
        // seed is up to each compiler, and a video has to come out as it was previewed.
        quint64 state = seed;
        const auto next = [&state] { // splitmix64
            quint64 z = (state += 0x9e3779b97f4a7c15u);
            z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9u;
            z = (z ^ (z >> 27)) * 0x94d049bb133111ebu;
            return z ^ (z >> 31);
        };
        for (int i = count - 1; i > 0; --i)
            std::swap(places[i], places[int(next() % quint64(i + 1))]);
    }
    return places;
}

double settle(double amount, LyricMovement movement)
{
    const double a = std::clamp(amount, 0.0, 1.0);
    const double left = 1.0 - a;
    switch (movement) {
    case LyricMovement::Soft:
        return 1.0 - left * left * left;
    case LyricMovement::Overshoot: {
        // The usual curve for this. The number is the one that makes it a tenth.
        constexpr double kBack = 1.70158;
        return a <= 0.0 ? 0.0 : 1.0 - left * left * ((kBack + 1.0) * left - kBack);
    }
    case LyricMovement::Even:
        break;
    }
    return a;
}

} // namespace mv
