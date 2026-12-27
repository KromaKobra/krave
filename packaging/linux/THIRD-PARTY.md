# What comes with Krave

Krave's AppImage and tar include these as separate files, in `lib/`, `plugins/` and `qml/`.
They are as their makers built them, except that the Ubuntu ones were told to look for each
other in `lib/`. You may replace any of them with a version of your own. The texts of the
licenses are in `licenses/`.

| | License | Source |
|---|---|---|
| Qt | LGPL 3 | <https://download.qt.io/official_releases/qt/> |
| ICU, which comes with Qt | Unicode License | <https://icu.unicode.org> |
| Libraries from Ubuntu 22.04 | each has a file in `licenses/` | <https://packages.ubuntu.com/jammy/> |

Compiled into Krave, all under the MIT License: [Quilt](https://github.com/KromaKobra/quilt), and
[Signalsmith Stretch](https://github.com/Signalsmith-Audio/signalsmith-stretch) with
[Signalsmith Linear](https://github.com/Signalsmith-Audio/linear), which change the length of a track
without changing its pitch.

ffmpeg does not come with Krave. It uses the one on your system.
