#!/bin/sh
# Собирает .AppImage в dist/. Qt берётся из QMAKE или из системы (нужен модуль WebEngine).
set -eu
cd "$(dirname "$0")/.."
export QMAKE="${QMAKE:-$(command -v qmake6)}"
export APPIMAGE_EXTRACT_AND_RUN=1 NO_STRIP=1
QT_PREFIX=$("$QMAKE" -query QT_INSTALL_PREFIX)
ROOT=$PWD

cmake -B build-appimage -G Ninja -DCMAKE_BUILD_TYPE=Release -DLINUXCRAFT_TESTS=OFF \
    -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_PREFIX_PATH="$QT_PREFIX" ${VERSION:+-DLINUXCRAFT_VERSION="$VERSION"} "$@"
cmake --build build-appimage
rm -rf build-appimage/AppDir
DESTDIR="$ROOT/build-appimage/AppDir" cmake --install build-appimage --strip

mkdir -p build-appimage/tools dist
cd build-appimage/tools
get() { [ -x "$2" ] || { curl -fsSL -o "$2" "https://github.com/linuxdeploy/$1/releases/download/$3/$2" && chmod +x "$2"; }; }
get linuxdeploy linuxdeploy-x86_64.AppImage 1-alpha-20251107-1
get linuxdeploy-plugin-qt linuxdeploy-plugin-qt-x86_64.AppImage 1-alpha-20250213-1
get linuxdeploy-plugin-appimage linuxdeploy-plugin-appimage-x86_64.AppImage 1-alpha-20250213-1
cd ..

export LD_LIBRARY_PATH="$("$QMAKE" -query QT_INSTALL_LIBS)"
NAME=$(sed -n 's/^LINUXCRAFT_VERSION:[A-Z]*=//p' CMakeCache.txt)
export LDAI_OUTPUT="LinuxCraft-$NAME-x86_64.AppImage"
export PATH="$PWD/tools:$PATH"
linuxdeploy-x86_64.AppImage --appdir AppDir --plugin qt --output appimage
cp "$LDAI_OUTPUT" "$ROOT/dist/"
