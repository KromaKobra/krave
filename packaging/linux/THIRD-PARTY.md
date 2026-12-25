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

[Quilt](https://github.com/KromaKobra/quilt), under the MIT License, is compiled into Krave.

ffmpeg does not come with Krave. It uses the one on your system.
