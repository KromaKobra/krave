#!/usr/bin/env bash
#
# Configure and build on Linux. The counterpart to scripts/build.ps1.
#
# Builds with the compiler and the Qt your distribution packages; without them it says
# what to install. docs/guides/build-and-run.md has the list for Fedora and for Arch.
#
#   ./scripts/build.sh                  # debug build
#   ./scripts/build.sh --config release
#   ./scripts/build.sh --test           # build then run ctest
#   ./scripts/build.sh --run            # build then launch the app
#   ./scripts/build.sh --clean          # wipe the build dir first
set -euo pipefail

root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)

config=debug
clean=0
test=0
run=0

while [[ $# -gt 0 ]]; do
    case "$1" in
        --config) config=${2,,}; shift 2 ;;
        --clean)  clean=1; shift ;;
        --test)   test=1; shift ;;
        --run)    run=1; shift ;;
        -h|--help) sed -n '2,12p' "${BASH_SOURCE[0]}"; exit 0 ;;
        *) echo "Unknown option: $1" >&2; exit 2 ;;
    esac
done

case "$config" in
    debug)             preset=linux-debug ;;
    release|relwithdebinfo) preset=linux-release ;;
    *) echo "Unknown config: $config (expected debug or release)" >&2; exit 2 ;;
esac

whatToInstall() {
    echo "To install everything Krave is built with:" >&2
    echo "  Fedora:  sudo dnf install cmake gcc-c++ git ninja-build /usr/bin/ffmpeg \\" >&2
    echo "               qt6-qtbase-private-devel qt6-qtdeclarative-devel \\" >&2
    echo "               qt6-qtmultimedia-devel qt6-qtshadertools-devel" >&2
    echo "  Arch:    sudo pacman -S --needed base-devel cmake git ninja ffmpeg \\" >&2
    echo "               qt6-base qt6-declarative qt6-multimedia qt6-shadertools" >&2
    exit 1
}

if ! command -v cmake >/dev/null 2>&1; then
    # On a Nix machine the toolchain comes from the flake, so re-run inside it.
    if command -v nix >/dev/null 2>&1; then
        echo "cmake not on PATH - re-running inside 'nix develop'"
        exec nix develop "$root" --command "${BASH_SOURCE[0]}" \
            --config "$config" \
            $([[ $clean == 1 ]] && echo --clean) \
            $([[ $test  == 1 ]] && echo --test) \
            $([[ $run   == 1 ]] && echo --run)
    fi
    echo "cmake was not found." >&2
    whatToInstall
fi

build_dir="$root/build/$preset"

if [[ $clean == 1 && -d $build_dir ]]; then
    echo "Removing $build_dir"
    rm -rf "$build_dir"
fi

# Presets resolve paths relative to the source dir, so drive them from there.
cd "$root"

# Test for build.ninja, not CMakeCache.txt: a configure that fails partway (say, on
# a missing Qt component) still writes the cache but never the generator output.
# Keying on the cache would skip configure from then on, and every later build
# would die on "loading 'build.ninja'" with the real error nowhere in sight.
[[ -f "$build_dir/build.ninja" ]] || cmake --preset "$preset" || whatToInstall
cmake --build --preset "$preset"

# What launch.json reads as its envFile, because VS Code's debug session does not inherit
# the shell. Only a Nix shell has anything to say here: there the binary finds Qt's plugins
# and QML through these variables. Everywhere else Qt is in the system's own folders.
{
    for var in PATH LD_LIBRARY_PATH QT_PLUGIN_PATH QML2_IMPORT_PATH QML_IMPORT_PATH XDG_DATA_DIRS; do
        [[ -n ${!var:-} ]] && echo "$var=${!var}"
    done
} > "$build_dir/dev.env"

echo "Build succeeded: $build_dir"

if [[ $test == 1 ]]; then
    ctest --output-on-failure --test-dir "$build_dir" -j "$(nproc)"
    echo "Tests passed"
fi

if [[ $run == 1 ]]; then
    exec "$build_dir/bin/krave"
fi
