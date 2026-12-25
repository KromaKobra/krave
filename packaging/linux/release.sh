#!/usr/bin/env bash
#
# Makes the two downloads, the AppImage and the tar, in build/dist. Needs podman, and
# the network the first time.
#
#   ./packaging/linux/release.sh
#
# They are built in a container with an old Ubuntu in it, whatever this machine runs,
# because a program only starts on systems as new as the one it was built on.
# docs/guides/release.md is the whole story.
set -euo pipefail

root=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
out=$root/build/dist
mkdir -p "$out"

podman build -t krave-release -f "$root/packaging/linux/Containerfile" "$root/packaging/linux"

# The label option is for SELinux, on Fedora: without it the container cannot read a home
# folder, and the other way to allow that relabels every file in the repository.
podman run --rm --security-opt label=disable \
    -v "$root:/src:ro" -v "$out:/out" \
    krave-release bash /src/packaging/linux/bundle.sh

echo
echo "In $out:"
ls -lh "$out" | awk '/krave-/ { print "  " $5 "  " $9 }'
