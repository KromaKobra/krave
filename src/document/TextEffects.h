#pragma once

#include <QList>

namespace mv {

/// What a glitch does to a text at one moment.
struct Tear
{
    /// 0 up to 1, the same for the whole of the half second it is in. A text that is to glitch
    /// in a quarter of all moments does so while this is below 0.25.
    double chance = 1.0;
    /// How far each slice of the line has jumped, from the top down, within -1..1. 0 is a slice
    /// that stays, and most of them do: a line with every part out of place cannot be read.
    QList<qreal> slices;
};

/// PURE FUNCTIONS OF THE TIME IN THE TRACK, both of them, for the reason Wiggle.h gives: the
/// preview, a jump along the timeline and an export have to show the same frame.
///
/// That is also why a glitch goes by chance in moments of a fixed length, and not by "one hit in
/// four": counting hits means remembering them, and a jump along the timeline has seen none.
///
/// There is no seed. A title and the artist's name under it are hit by the same thing.
Tear tearAt(double seconds);

/// How far across the text a streak of light is, 0 up to 1, or -1 while there is none. One sets
/// out every `every` seconds, the first at 0, and is there after `takes`.
double sweepAt(double seconds, double every, double takes);

} // namespace mv
