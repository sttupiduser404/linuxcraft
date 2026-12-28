#!/bin/sh
# Ставит зависимости, собирает LinuxCraft и устанавливает его в ~/.local для текущего пользователя.
set -eu
cd "$(dirname "$0")"

if [ "$(id -u)" = 0 ]; then SUDO=""; else SUDO="sudo"; fi
if command -v apt-get >/dev/null; then
    $SUDO apt-get update
    $SUDO apt-get install -y g++ cmake ninja-build qt6-base-dev qt6-webengine-dev qt6-translations-l10n libgl1-mesa-dev tar
elif command -v pacman >/dev/null; then
    $SUDO pacman -S --needed --noconfirm gcc cmake ninja qt6-base qt6-webengine qt6-translations tar
elif command -v dnf >/dev/null; then
    $SUDO dnf install -y gcc-c++ cmake ninja-build qt6-qtbase-devel qt6-qtwebengine-devel qt6-qttranslations tar
elif command -v zypper >/dev/null; then
    $SUDO zypper install -y gcc-c++ cmake ninja qt6-base-devel qt6-webenginewidgets-devel tar
else
    echo "Не знаю этот дистрибутив. Поставь сам: компилятор C++20, cmake, ninja, Qt 6 (base и webengine)." >&2
fi

PREFIX="${PREFIX:-$HOME/.local}"
cmake -S . -B build-install -G Ninja -DCMAKE_BUILD_TYPE=Release -DLINUXCRAFT_TESTS=OFF -DCMAKE_INSTALL_PREFIX="$PREFIX"
cmake --build build-install
cmake --install build-install

# Программа раньше называлась CubeDock: убираем старую копию. Серверы не трогаем, их перенесёт сама программа.
rm -f "$PREFIX/bin/cubedock" "$PREFIX/share/applications/cubedock.desktop" "$PREFIX"/share/icons/hicolor/*/apps/cubedock.png

# Полный путь в ярлыке: ~/.local/bin есть в PATH не у всех.
sed -i "s|^Exec=.*|Exec=\"$PREFIX/bin/linuxcraft\"|" "$PREFIX/share/applications/linuxcraft.desktop"
command -v update-desktop-database >/dev/null && update-desktop-database "$PREFIX/share/applications" || true
command -v gtk-update-icon-cache >/dev/null && gtk-update-icon-cache -q -t "$PREFIX/share/icons/hicolor" 2>/dev/null || true
echo "Готово. LinuxCraft есть в меню приложений, из терминала: $PREFIX/bin/linuxcraft"
