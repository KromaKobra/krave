# Guide · Make a release

**Sources:** `packaging/linux/*`, `.github/workflows/release.yml`, `KRAVE_BUNDLE` in `src/app/`

A release is two files for Linux, both with Qt inside: an **AppImage**, and a **tar** of the
same thing as a folder. One of each does for every distribution. Why those and not packages:
[ADR-0025](../decisions/0025-appimage-and-tar.md).

---

## Make the files

Needs `podman`, and the network the first time.

```bash
./packaging/linux/release.sh          # builds and runs the tests, into build/dist
./packaging/linux/test-release.sh     # starts both on a clean Fedora, Arch and Ubuntu 22.04
```

The first run downloads Qt and takes a few minutes. Neither opens anything on your screen.

## Publish

1. Set the version in `CMakeLists.txt` and `packaging/nix/package.nix`, and commit.
2. Tag that commit `v` and the version, and push the tag:

   ```bash
   git tag v1.0.0 && git push origin v1.0.0
   ```

3. GitHub runs the two scripts above and leaves a **draft** release with the files and their
   checksums. Read it over, and publish it by hand.

For a rehearsal, start **Release** from the repository's Actions page: it does everything but
the draft.

---

## What the scripts do

| File | |
|---|---|
| `Containerfile` | the system they are built on: Ubuntu 22.04, and Qt's own build of Qt |
| `release.sh` | makes that image, and runs `bundle.sh` in it |
| `bundle.sh` | compiles, tests, installs with `KRAVE_BUNDLE`, adds the license texts, packs |
| `CMakeLists.txt` | what `KRAVE_BUNDLE` installs beside Krave, and which libraries it leaves to the system |
| `test-release.sh` | starts the results where there is no Qt |
| `add-to-launcher` | goes in the tar: the launcher entry and icon, for one user |
| `THIRD-PARTY.md` | goes in both: what comes with Krave, and under which license |

**The Qt version is in two places** that have to agree: `QT_VERSION` in the `Containerfile` and
`quilt_qt` in `cmake/Quilt.cmake`. The build stops if there is no compiled Quilt for it.

## Traps

- **Never set `LD_LIBRARY_PATH`.** Krave starts the system's ffmpeg, which would inherit it,
  load the libraries in the bundle and crash or misbehave. They are found through the paths
  written into them instead. `test-release.sh` checks.
- **Not everything may be bundled.** The graphics driver is the system's, so what it shares
  with Krave has to be as well. An old copy in the bundle can mean no window at all on a
  newer machine.
- **Qt's step reports success when it has failed**, and by itself leaves out Wayland.
  `bundle.sh` looks for the parts that went missing while this was being written.
- **File dialogs** come from the desktop's portal, which is the only way a Qt that is not the
  distribution's gets the real ones. Where there is no portal `main.cpp` has Qt draw its own.
- **Three messages in the terminal are harmless:** `No QtMultimedia backends found`, since
  sound goes another way; `Failed to register with host portal`; and, without PipeWire,
  `Couldn't load pipewire-0.3 library`, after which PulseAudio is used.

---

## See also

- [build-and-run](build-and-run.md) — to work on Krave
- [ADR-0025](../decisions/0025-appimage-and-tar.md) — why an AppImage and a tar
