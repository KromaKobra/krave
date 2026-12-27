#pragma once

#include <QString>
#include <QVector>

namespace mv {

/// One line of a song, in the seconds of the file it came from.
struct LyricLine
{
    double start = 0.0;
    /// When it is over, or less than 0 when the file does not say.
    double end = -1.0;
    /// More than one row when several texts share a time, as with a translation.
    QString text;
};

struct Lyrics
{
    QVector<LyricLine> lines; ///< by start, no two at the same one
    int untimed = 0;          ///< texts that had no time, and so cannot be shown
};

/// Reads the text of an .lrc file.
///
/// There is no standard for these, only what programs write. So this takes every way of putting
/// a time that is about, and passes over what it does not know rather than giving up on the file.
Lyrics readLyrics(const QString &lrc);

/// What is in a file, or what is wrong with it: one of the two is empty.
struct LyricsFile
{
    QString text;
    QString error;
};
LyricsFile loadLyricsFile(const QString &path);

// ---------------------------------------------- a line coming on or going off

/// What moves by itself.
enum class LyricUnit { Line, Words, Letters };

struct LyricPiece
{
    QString text;
    int at = 0; ///< where in the line it begins, in QChars
};

/// The pieces of a line, first to last, without the white space between them.
///
/// A letter is what a reader would call one: with its accents, or a picture made of five
/// characters. In a script that joins its letters, or stacks them, one that is moved away from
/// the others changes its shape. A word of those stays whole even when letters are asked for.
QVector<LyricPiece> splitLine(const QString &line, LyricUnit unit);

enum class LyricOrder { Forward, Backward, Middle, Random };

/// Each piece's place in the queue, from 0. From the middle, two of them share a place.
/// `seed` picks one of the random orders, and picks the same one on every computer.
QVector<int> pieceOrder(int count, LyricOrder order, quint32 seed);

enum class LyricMovement { Even, Soft, Overshoot };

/// How far a piece has moved when `amount` of its time has gone by: from 0 to 1 either way, but
/// Overshoot goes a tenth past its place and comes back.
double settle(double amount, LyricMovement movement);

} // namespace mv
