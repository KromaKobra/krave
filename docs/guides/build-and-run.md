# Guide · Build and run

**Sources:** `CMakePresets.json`, `cmake/Quilt.cmake`, `packaging/*`, `scripts/build.sh`, `scripts/build.ps1`, `flake.nix`, `.vscode/tasks.json`

**Fedora and Arch are what Krave is built and tested on.** [Windows](#windows) and
[Nix](#nix) have build files that are kept in step but not run; supporting them is for a
later release.

---

## Requirements

| | |
|---|---|
| Qt | 6.8+ with **Quick, QuickControls2, Multimedia, Concurrent, ShaderTools** and private Gui headers |
| Compiler | GCC 13+ or Clang 17+. MSVC 2022+ on Windows |
| CMake | 3.21+, Ninja |
| ffmpeg | on `PATH`, or set `MV_FFMPEG` to its full path |

**ffmpeg is required for import as well as export** — it is the decoder as well as the
encoder. Without it, both are disabled and the title bar says so.

`GuiPrivate` is not optional: `QRhi` lives behind private Gui headers and the export path
needs it. `ShaderTools` provides `qt_add_shaders`.

### Where Quilt comes from

The UI kit, [Quilt](https://github.com/KromaKobra/quilt), is fetched by the first configure,
so that one needs the network and `git`. There is nothing to install.

| Situation | What is used |
|---|---|
| Qt is exactly the version the release was built for | the compiled release, checked against a pinned SHA-256 |
| Any other Qt, or `-DKRAVE_QUILT=source` | the same version's source, at a pinned commit, built with Krave (about twenty seconds more) |
| `-DFETCHCONTENT_SOURCE_DIR_QUILT=/path/to/quilt` | that checkout, as it is — for working on both at once |
| A Quilt on `CMAKE_PREFIX_PATH` | that one, if it is new enough |

Configure prints which. `nix build` has no network and uses the source, pinned again in
`packaging/nix/package.nix`; the two pins have to be moved together. →
[ADR-0023](../decisions/0023-the-editor-is-built-on-quilt.md)

---

## Fedora

```bash
sudo dnf builddep packaging/fedora/krave.spec
```

installs the compiler, CMake, Qt and ffmpeg: the package recipe is the one list of what a
build needs. Then use [the build script](#the-build-script).

**MP4 export works on Fedora's own ffmpeg**, which leaves out `libx264` for patent reasons.
Krave uses `libopenh264` there instead (`src/core/H264Encoder.cpp`). RPM Fusion's `ffmpeg`
has `libx264`, which makes smaller files at the same quality; Krave picks it up by itself.

## Arch

```bash
sudo pacman -S --needed base-devel cmake git ninja ffmpeg \
    qt6-base qt6-declarative qt6-multimedia qt6-shadertools
```

## The build script

```bash
./scripts/build.sh                  # debug build
./scripts/build.sh --config release
./scripts/build.sh --test           # build then run ctest
./scripts/build.sh --run            # build then launch
./scripts/build.sh --clean
```

It drives the CMake presets, which work by hand just as well:

```bash
cmake --preset linux-debug && cmake --build --preset linux-debug && ctest --preset linux-debug
./build/linux-debug/bin/krave
```

---

## Install it

As a package, so that it is in the launcher with its icon, brings what it needs, and
uninstalls cleanly. Both recipes build the checkout they are in and run the tests.

```bash
# Fedora, from the repository's root
rpmbuild -bb --build-in-place packaging/fedora/krave.spec
sudo dnf install ~/rpmbuild/RPMS/x86_64/krave-[0-9]*.rpm

# Arch
cd packaging/arch && makepkg -si
```

`rpmbuild` is in the package `rpm-build`.

> **Build it again when Qt goes up a version**, from 6.12 to 6.13 say. The exporter uses
> `QRhi`, a private part of Qt, and a program that does only fits the Qt it was compiled
> with. On Fedora `dnf` holds that update back; on Arch it goes through and Krave stops
> starting.

### The icon

`assets/logo-*.png` is the only copy. It reaches the desktop in two ways, because neither
is enough alone:

| | Needs |
|---|---|
| `packaging/linux/krave.desktop` and the icon beside it, which the desktop looks up by the name in `setDesktopFileName("krave")` | Krave to be installed |
| `setWindowIcon()` in `src/app/main.cpp`, the picture itself | X11, Windows, or a Wayland desktop that takes icons from windows, as KDE does |

**The name `krave` has to be the same in both places**, or an installed Krave has a blank
icon on Wayland.

A copy run from the build folder, with no Krave installed, prints `Could not register app ID:
App info not found for 'krave'`. That is the desktop not finding the first of the two, and is
harmless.

---

## Windows

Not supported yet: this is from before Krave moved to Quilt, and has not been run since.

`cmake` and `ninja` ship inside the VS Build Tools and are usually not on `PATH`, and Ninja
needs the MSVC environment. The script handles all of that:

```bash
pwsh ./scripts/build.ps1
pwsh ./scripts/build.ps1 -Config Release -Test
```

It writes a temporary batch file that calls `vcvars64`, configures, builds, and deletes
itself in a `finally`.

> The PowerShell script does **not** use the presets — it configures into `build/$Config`
> directly, whereas the presets use `build/$presetName`. Do not mix the two.

## Nix

Not supported yet either, though the flake is kept in step. `nix build` builds the package
in `packaging/nix/package.nix`, and `nix develop` opens a shell with the whole toolchain;
`scripts/build.sh` enters that by itself where there is no cmake.

- An in-tree binary only runs from inside that shell. It finds Qt's plugins and QML through
  the variables the shell sets.
- For the same reason every build writes them to `build/<preset>/dev.env`, which the VS Code
  launch configurations read. On other systems the file has nothing in it that matters.
- Take the CodeLLDB extension from nixpkgs (`vscode-extensions.vadimcn.vscode-lldb`). The
  marketplace's has a prebuilt binary that will not run there.

---

## Presets

Four configure presets over two hidden bases, all Ninja, all emitting
`compile_commands.json`, all building into `build/<presetName>`:

| Preset | Build type | Host |
|---|---|---|
| `debug` | Debug | Windows |
| `release` | RelWithDebInfo | Windows |
| `linux-debug` | Debug | Linux |
| `linux-release` | RelWithDebInfo | Linux |

Build presets mirror all four. **Test presets exist only for `debug` and `linux-debug`.**

`windows-base` hard-codes `CMAKE_PREFIX_PATH=C:/Qt/6.8.3/msvc2022_64` and the ninja inside
VS Build Tools.

---

## Running it

```bash
./build/linux-debug/bin/krave        # build/Debug/bin/krave.exe on Windows
```

> **No command-line flags work.** `main.cpp` contains no `QCommandLineParser` and never
> inspects `argv`. The README's `krave --audio track.mp3` example and the headless
> `--render` mode both date from before `5fa7fa8` removed all CLI parsing. See
> [Known discrepancies](../README.md#known-discrepancies).

Import a track with `Ctrl+I` instead. The editor reopens the last project, the last track
and the volume automatically — that state lives in `session.json` under the platform
config dir, not in the project.
→ [ADR-0017](../decisions/0017-no-audio-path-in-project.md)

### Shortcuts

`Space` play/pause · `Ctrl+N/O/S/Shift+S` document · `Ctrl+I` import · `Ctrl+E` export ·
`Ctrl+Q` quit · `F2` rename · `Del` delete the selected node.

---

## VS Code / VSCodium

`.vscode/tasks.json` and `launch.json` carry both hosts; the Linux debug configs are
suffixed `(Linux)`. Each task calls the platform's build script rather than cmake.

Debugging uses **CodeLLDB** (`vadimcn.vscode-lldb`), not `cppdbg`: that type comes from
`ms-vscode.cpptools`, which is proprietary, absent from Open VSX, and cannot be installed
on VSCodium at all.

> Two launch configs (`launch.json:63` and `:137`) still pass `--render --audio … --out …`.
> They silently open the editor instead, because unknown arguments are ignored.

---

## Targets

| Target | Kind | Links |
|---|---|---|
| `krave_core` | static lib | `Qt6::Core`, `Qt6::Concurrent` |
| `krave_document` | static lib | `krave_core`, `Qt6::Core`, `Qt6::Gui`, `Qt6::Qml` |
| `krave_canvas` | static lib, QML module `krave.canvas` | `Qt6::Quick` |
| `krave_engine` | static lib | `krave_document`, `krave_core`, `krave_canvas`, + Quick, Multimedia, GuiPrivate |
| `krave_gui` | static lib, QML module `krave` | `krave_engine`, `Quilt::Quilt`, `Quilt::Themes::Quilt`, + Quick, QuickControls2 |
| `krave` | executable | `krave_gui`, `krave_guiplugin` |
| `tst_fft`, `tst_h264` | tests | `krave_core` |
| `tst_graph`, `tst_project`, `tst_session` | tests | `krave_document` |
| `tst_canvas` | test | `krave_document`, `krave_canvas`, `krave_canvasplugin` |
| `tst_ui` | test | `krave_gui`, `krave_guiplugin` |

`MV_BUILD_TESTS` (default ON) controls the test subdirectory, which is also skipped if
`Qt6::Test` is not found.

> **Adding a `.qml` file requires listing it** in `gui/CMakeLists.txt`, or in
> `gui/canvas/CMakeLists.txt`. All 55 are listed explicitly; there is no glob.

---

## See also

- [testing-and-debugging](testing-and-debugging.md)
- [2 · Containers](../2-containers/README.md) — what links what and why
