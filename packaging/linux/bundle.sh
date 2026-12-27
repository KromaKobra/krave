#!/usr/bin/env bash
#
# Builds the AppImage and the tar. Runs inside the image the Containerfile makes: start it
# with release.sh.
#
# Expects the repository in /src and leaves everything in /out. The two hold the same files:
#
#   bin/krave   lib/   plugins/   qml/   share/
#
# Nothing in them sets LD_LIBRARY_PATH. Krave runs the system's ffmpeg, and a program
# started with that set would load the libraries in here instead of its own.
set -euo pipefail

version=$(sed -nE 's/^ +VERSION ([0-9]+\.[0-9]+\.[0-9]+)$/\1/p' /src/CMakeLists.txt)
[[ -n $version ]] || { echo "No version found in CMakeLists.txt" >&2; exit 1; }

build=/out/build
appdir=/out/AppDir
folder=krave-$version-linux-x86_64
appimage=/out/krave-$version-x86_64.AppImage
tarball=/out/$folder.tar.gz

rm -rf "$appdir" "/out/$folder" "$appimage" "$tarball"

echo "== Krave $version: compiling"
cmake -S /src -B "$build" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_PREFIX_PATH=/opt/qt/current \
    -DCMAKE_INSTALL_PREFIX=/usr \
    -DCMAKE_INSTALL_LIBDIR=lib \
    -DKRAVE_BUNDLE=ON \
    -DQT_NO_PRIVATE_MODULE_WARNING=ON
cmake --build "$build"

echo "== Testing"
ctest --test-dir "$build" --output-on-failure -j "$(nproc)"

echo "== Bundling"
DESTDIR=$appdir cmake --install "$build" > "$build/install.log" 2>&1 \
    || { cat "$build/install.log"; exit 1; }
tree=$appdir/usr

# Qt's step can fail to find something and still say that all went well.
for part in lib/libQt6Quick.so.6 plugins/platforms/libqwayland.so plugins/platforms/libqxcb.so \
            plugins/imageformats/libqwebp.so qml/QtQuick/Dialogs qml/QtQuick/Controls/Basic; do
    [[ -e $tree/$part ]] || { cat "$build/install.log"; echo "Missing: $part" >&2; exit 1; }
done

# Qt's libraries look for each other in their own folder. Ubuntu's look in Ubuntu's, so
# they are told to do the same. The notices of the ones that are here come along too.
notices=$tree/share/doc/krave
mkdir -p "$notices/licenses"
for lib in "$tree"/lib/*.so*; do
    [[ -L $lib ]] && continue
    package=$(dpkg-query -S "*/$(basename "$lib")" 2>/dev/null | head -1 | cut -d: -f1 || true)
    [[ -n $package ]] || continue
    patchelf --set-rpath '$ORIGIN' "$lib"
    cp "/usr/share/doc/$package/copyright" "$notices/licenses/$package.txt"
done
cp /usr/share/common-licenses/{GPL-2,GPL-3,LGPL-2,LGPL-2.1,LGPL-3} "$notices/licenses/"
cp "$build/_deps/quilt_release-src/LICENSE" "$notices/licenses/Quilt.txt"
cp /src/third_party/signalsmith/LICENSE-stretch.txt "$notices/licenses/Signalsmith-Stretch.txt"
cp /src/third_party/signalsmith/LICENSE-linear.txt "$notices/licenses/Signalsmith-Linear.txt"
cp /src/packaging/linux/THIRD-PARTY.md "$notices/"

echo "== Packing"
cp -a "$tree" "/out/$folder"
ln -s bin/krave "/out/$folder/krave"
install -m 755 /src/packaging/linux/add-to-launcher "/out/$folder/"
tar -C /out --owner=0 --group=0 -czf "$tarball" "$folder"

# What an AppImage has on top: a way in, and its entry and icon where tools look for them.
# A script and not a link, so that the program is called krave in a list of what is running.
cat > "$appdir/AppRun" <<'APPRUN'
#!/bin/sh
exec "$(dirname "$(readlink -f "$0")")/usr/bin/krave" "$@"
APPRUN
chmod +x "$appdir/AppRun"
cp "$tree/share/applications/krave.desktop" "$appdir/"
cp "$tree/share/icons/hicolor/512x512/apps/krave.png" "$appdir/"
ln -s krave.png "$appdir/.DirIcon"
# The tool is an AppImage itself, and a container cannot mount one.
ARCH=x86_64 /opt/appimagetool --appimage-extract-and-run --no-appstream \
    --runtime-file /opt/appimage-runtime "$appdir" "$appimage"

rm -rf "$appdir" "/out/$folder"
(cd /out && sha256sum "$(basename "$appimage")" "$(basename "$tarball")" | tee SHA256SUMS)
