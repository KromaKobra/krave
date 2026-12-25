#!/usr/bin/env bash
#
# Starts what release.sh made on a clean Fedora, a clean Arch, and the oldest Ubuntu it is
# meant for, in containers, side by side. Needs podman, and opens nothing on your screen.
#
#   ./packaging/linux/test-release.sh           # all three
#   ./packaging/linux/test-release.sh arch      # one
#
# On each, the tar and the AppImage have to find every library, open Krave's window without
# a complaint, and load a track with the system's ffmpeg.
set -euo pipefail

root=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)

declare -A image=(
    [fedora]=registry.fedoraproject.org/fedora:45
    [arch]=docker.io/library/archlinux:latest
    [ubuntu]=docker.io/library/ubuntu:22.04
)
# Only what every desktop has, plus ffmpeg, which people are told to install, and the two
# X programs this needs. Whatever else Krave wants is a thing the bundle forgot.
declare -A install=(
    [fedora]="dnf install -qy --setopt=install_weak_deps=False alsa-lib dbus-libs ffmpeg-free
              fontconfig google-noto-sans-fonts libwayland-client mesa-dri-drivers mesa-libEGL
              mesa-libGL xorg-x11-server-Xvfb xwininfo"
    [arch]="pacman -Syu --noconfirm --needed alsa-lib dbus ffmpeg fontconfig mesa noto-fonts
            wayland xorg-server-xvfb xorg-xwininfo"
    [ubuntu]="apt-get update && apt-get install -qy --no-install-recommends ffmpeg fontconfig
              fonts-noto-core libasound2 libdbus-1-3 libegl1 libgl1 libgl1-mesa-dri
              libwayland-client0 x11-utils xvfb"
)

# ---------------------------------------------------------------- inside a container
startAndCheck() { # what to call it, then the command
    local name=$1 log=/tmp/$1.log pid
    shift
    rm -rf /tmp/home /tmp/ffmpeg-was-run
    mkdir -p /tmp/home/.config/kroma/Krave
    printf '{"version":1,"lastProject":"/src/examples/skyline.mvproj","lastAudio":"/tmp/tone.wav"}' \
        > /tmp/home/.config/kroma/Krave/session.json

    # In a process group of its own, because an AppImage is two processes to stop.
    HOME=/tmp/home MV_FFMPEG=/tmp/ffmpeg setsid "$@" > "$log" 2>&1 &
    pid=$!
    for _ in $(seq 60); do
        xwininfo -root -tree 2>/dev/null | grep -q '("krave"' \
            && [[ -s /tmp/ffmpeg-was-run ]] && break
        kill -0 $pid 2>/dev/null || break
        sleep 0.5
    done
    sleep 2
    local problem=
    kill -0 $pid 2>/dev/null || problem="it stopped"
    xwininfo -root -tree | grep -q '("krave"' || problem=${problem:-"it has no window"}
    [[ -s /tmp/ffmpeg-was-run ]] || problem=${problem:-"it did not run ffmpeg"}
    grep -q '^LD_LIBRARY_PATH=\|failed' /tmp/ffmpeg-was-run 2>/dev/null \
        && problem=${problem:-"ffmpeg did not run cleanly: $(cat /tmp/ffmpeg-was-run)"}
    # With no desktop running there is no D-Bus, and saying so is all right.
    grep -viE 'dbus|d-bus|portal|XDG_RUNTIME_DIR|pulse|audio' "$log" \
        | grep -iE 'error|fail|cannot|could not|not installed|not a type|unavailable|undefined' \
        && problem=${problem:-"it complained"}
    kill -- -$pid 2>/dev/null || true
    wait $pid 2>/dev/null || true

    if [[ -n $problem ]]; then
        echo "FAILED: $name: $problem"; echo "--- what it said:"; cat "$log"
        return 1
    fi
    echo "ok: $name"
}

inside() {
    local failed=0 missing
    mkdir /tmp/tar && tar -xzf /out/krave-*-linux-x86_64.tar.gz -C /tmp/tar
    cd /tmp/tar/krave-*

    missing=$(find . -type f \( -name '*.so*' -o -path ./bin/krave \) \
        -exec sh -c 'ldd "$1" 2>/dev/null | sed -n "s|\(.*\) => not found.*|$1 wants \1|p"' _ {} \;)
    if [[ -n $missing ]]; then echo "FAILED: libraries"; echo "$missing"; failed=1
    else echo "ok: libraries"; fi

    # Krave's ffmpeg for the day: the real one, with a note of how it was started.
    cat > /tmp/ffmpeg <<'WRAPPER'
#!/bin/sh
{ echo "ffmpeg $*"; env | grep '^LD_LIBRARY_PATH='; } >> /tmp/ffmpeg-was-run
/usr/bin/ffmpeg "$@" || { code=$?; echo "failed: $code" >> /tmp/ffmpeg-was-run; exit $code; }
WRAPPER
    chmod +x /tmp/ffmpeg
    /usr/bin/ffmpeg -loglevel error -f lavfi -i sine=d=3 /tmp/tone.wav

    Xvfb :7 -screen 0 1400x900x24 > /dev/null 2>&1 &
    export DISPLAY=:7
    sleep 1
    startAndCheck tar ./krave || failed=1
    # A container has no FUSE, which is what mounts an AppImage, so it unpacks itself.
    startAndCheck AppImage /out/krave-*-x86_64.AppImage --appimage-extract-and-run || failed=1
    exit $failed
}
if [[ ${1:-} == --inside ]]; then inside; fi

# ------------------------------------------------------------------------- outside
systems=("$@")
[[ $# -gt 0 ]] || systems=(fedora arch ubuntu)
ls "$root"/build/dist/krave-*.AppImage > /dev/null 2>&1 \
    || { echo "Nothing to test yet. First: ./packaging/linux/release.sh" >&2; exit 1; }

declare -A running
for system in "${systems[@]}"; do
    [[ -n ${image[$system]:-} ]] || { echo "Unknown system: $system" >&2; exit 2; }
    # The limit is for a mirror that hangs; all of it takes about a minute.
    podman run --rm --timeout 300 --security-opt label=disable \
        -v "$root:/src:ro" -v "$root/build/dist:/out:ro" "${image[$system]}" bash -c \
        "{ ${install[$system]//$'\n'/ }; } > /tmp/install.log 2>&1 || { cat /tmp/install.log; exit 1; }
         /src/packaging/linux/test-release.sh --inside" 2>&1 | sed "s/^/$system: /" &
    running[$system]=$!
done

result=0
for system in "${systems[@]}"; do wait "${running[$system]}" || result=1; done
[[ $result == 0 ]] && echo "Both downloads work on: ${systems[*]}"
exit $result
