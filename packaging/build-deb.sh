#!/bin/sh
# Собирает .deb в dist/. Запускать на той системе, для которой нужен пакет.
set -eu
cd "$(dirname "$0")/.."
cmake -B build-deb -G Ninja -DCMAKE_BUILD_TYPE=Release -DLINUXCRAFT_TESTS=OFF ${VERSION:+-DLINUXCRAFT_VERSION="$VERSION"} "$@"
cmake --build build-deb
(cd build-deb && cpack -G DEB)
mkdir -p dist && cp build-deb/linuxcraft_*.deb dist/
