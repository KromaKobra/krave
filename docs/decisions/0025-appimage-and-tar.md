# ADR-0025 — Krave is released as an AppImage and a tar

**Status:** Accepted · **Source:** `packaging/linux/`, `src/app/main.cpp` · **Pinned by:** *no `ctest` case* — `packaging/linux/test-release.sh`, which the release workflow runs

## Context

Krave has to work on Fedora and Arch. For a short while it had a package recipe for each. A
package is worth most when a distribution's repository carries it, and nobody was keeping one
there, so all they did was let people compile Krave themselves.

They also had a flaw that could not be fixed. The exporter uses `QRhi`, a private part of Qt,
and a program that does only fits the Qt it was compiled with. On Arch, Qt going from 6.12 to
6.13 would have stopped an installed Krave from starting.

## Decision

**One AppImage, and a tar of the same files**, for every distribution. Kroma Player is
released the same way.

- **They bring their own Qt**, so the system's can change without breaking them.
- **They do not bring ffmpeg.** It is large, the choice of encoders has patents attached, and
  Krave already copes with whichever one it finds.
- **They are built on Ubuntu 22.04, in a container**, because a program only starts on systems
  as new as the one it was built on. The same script runs on any machine and in the workflow.
- **Qt's own install step does the bundling**, not a separate tool. The list of what to leave
  out is ours; see `packaging/linux/CMakeLists.txt`.
- **`KRAVE_BUNDLE` is off in every other build.** A Krave built from source uses the
  distribution's Qt and gets the desktop's file dialogs from it.

## Consequences

One thing to build and to test, where there were two, and the version number is in two files
rather than four.

A download is about 45 MB, most of it Qt.

People install ffmpeg themselves, and an AppImage does not put itself in the launcher. The tar
has `add-to-launcher` for that; for the AppImage it takes a tool such as Gear Lever. Until
then, a Wayland desktop that ignores the icon a window brings, as GNOME does, shows a blank one.

Nothing updates Krave by itself.

## Revisiting it

If somebody wants to look after an AUR or COPR package, the old recipes are a start:
`git show 3e60518:packaging/arch/PKGBUILD` and `packaging/fedora/krave.spec` beside it. They
should ask for the exact Qt version.
