#!/bin/sh
# Установка LinuxCraft.
#   curl -fsSL https://raw.githubusercontent.com/sttupiduser404/linuxcraft/main/install.sh | sh
# Параметры (через "sh -s -- ПАРАМЕТР" или ./install.sh ПАРАМЕТР):
#   --deb         только пакет .deb
#   --appimage    только AppImage, без sudo
#   --source      собрать из исходников, запускать из папки проекта
#   --uninstall   удалить программу, серверы и миры останутся
set -eu

REPO=sttupiduser404/linuxcraft
PREFIX="${PREFIX:-$HOME/.local}"
MODE=auto

say() { printf '%s\n' "$*"; }
die() { printf 'Ошибка: %s\n' "$*" >&2; exit 1; }
has() { command -v "$1" >/dev/null 2>&1; }
root() { if [ "$(id -u)" = 0 ]; then "$@"; else sudo "$@"; fi; }
fetch() { if has curl; then curl -fL --retry 3 ${3:-} -o "$2" "$1"; else wget -O "$2" "$1"; fi; }

remove_local() { # копия в ~/.local, в том числе под старым именем
    for n in linuxcraft cubedock; do
        rm -f "$PREFIX/bin/$n" "$PREFIX/share/applications/$n.desktop" "$PREFIX"/share/icons/hicolor/*/apps/$n.png
    done
    rm -rf "$PREFIX/lib/linuxcraft"
}
refresh_menu() {
    if has update-desktop-database; then update-desktop-database "$PREFIX/share/applications" 2>/dev/null || true; fi
    if has gtk-update-icon-cache; then gtk-update-icon-cache -q -t "$PREFIX/share/icons/hicolor" 2>/dev/null || true; fi
}
deb_installed() { has dpkg-query && dpkg-query -W -f='${Status}' linuxcraft 2>/dev/null | grep -q 'ok installed'; }

uninstall() {
    remove_local
    refresh_menu
    if deb_installed; then root apt-get remove -y linuxcraft; fi
    say "LinuxCraft удалён. Серверы остались в ~/.local/share/linuxcraft"
}

find_release() {
    if [ -z "${LINUXCRAFT_URL:-}" ]; then
        fetch "https://api.github.com/repos/$REPO/releases?per_page=1" "$TMP/release.json" -s
        TAG=$(sed -n 's/.*"tag_name": *"\([^"]*\)".*/\1/p' "$TMP/release.json" | head -n 1)
        [ -n "$TAG" ] || die "не нашёл релиз на GitHub"
        LINUXCRAFT_URL="https://github.com/$REPO/releases/download/$TAG"
        say "Версия: $TAG"
    fi
    fetch "$LINUXCRAFT_URL/SHA256SUMS" "$TMP/SHA256SUMS" -s
}
download() { # download РАСШИРЕНИЕ, имя файла попадает в FILE
    FILE=$(awk '{print $2}' "$TMP/SHA256SUMS" | grep "$1\$" | head -n 1)
    [ -n "$FILE" ] || die "в релизе нет файла $1"
    say "Скачиваю $FILE"
    fetch "$LINUXCRAFT_URL/$FILE" "$TMP/$FILE" -#
    (cd "$TMP" && grep " $FILE\$" SHA256SUMS | sha256sum -c - >/dev/null) || die "файл повреждён, контрольная сумма не совпала"
}

install_deb() {
    download amd64.deb
    chmod 755 "$TMP"; chmod 644 "$TMP/$FILE" # apt читает пакет от своего пользователя
    if ! apt-get install -s "$TMP/$FILE" >/dev/null 2>&1; then
        root apt-get update
        apt-get install -s "$TMP/$FILE" >/dev/null 2>&1 || return 1
    fi
    root apt-get install -y "$TMP/$FILE"
    remove_local
    refresh_menu
    say "Готово. LinuxCraft есть в меню приложений, команда: linuxcraft"
}

install_appimage() {
    download x86_64.AppImage
    remove_local
    LIB="$PREFIX/lib/linuxcraft"
    mkdir -p "$LIB" "$PREFIX/bin" "$PREFIX/share/applications"
    chmod +x "$TMP/$FILE"
    (cd "$TMP" && "./$FILE" --appimage-extract >/dev/null) || die "не удалось распаковать AppImage"
    if has fusermount3 || has fusermount; then
        mv "$TMP/$FILE" "$LIB/LinuxCraft.AppImage"
        ln -sf "$LIB/LinuxCraft.AppImage" "$PREFIX/bin/linuxcraft"
    else # без FUSE образ не запустится, ставим распакованным
        cp -r "$TMP/squashfs-root" "$LIB/app"
        chmod -R u+rwX,go+rX "$LIB/app"
        printf '#!/bin/sh\nAPPIMAGE="%s" exec "%s" "$@"\n' "$LIB/app/AppRun" "$LIB/app/AppRun" > "$PREFIX/bin/linuxcraft"
        chmod +x "$PREFIX/bin/linuxcraft"
    fi
    cp -r "$TMP/squashfs-root/usr/share/icons" "$PREFIX/share/"
    sed "s|^Exec=.*|Exec=\"$PREFIX/bin/linuxcraft\"|" "$TMP/squashfs-root/usr/share/applications/linuxcraft.desktop" \
        > "$PREFIX/share/applications/linuxcraft.desktop"
    refresh_menu
    say "Готово. LinuxCraft есть в меню приложений, команда: $PREFIX/bin/linuxcraft"
}

install_source() {
    [ -f CMakeLists.txt ] && [ -f src/main.cpp ] || die "запусти ./install.sh --source из папки проекта"
    if has apt-get; then
        root apt-get update
        root apt-get install -y g++ cmake ninja-build qt6-base-dev qt6-webengine-dev qt6-translations-l10n libgl1-mesa-dev tar
    elif has pacman; then
        root pacman -S --needed --noconfirm gcc cmake ninja qt6-base qt6-webengine qt6-translations tar
    elif has dnf; then
        root dnf install -y gcc-c++ cmake ninja-build qt6-qtbase-devel qt6-qtwebengine-devel qt6-qttranslations tar
    elif has zypper; then
        root zypper install -y gcc-c++ cmake ninja qt6-base-devel qt6-webenginewidgets-devel tar
    else
        say "Не знаю этот дистрибутив. Нужны компилятор C++20, cmake, ninja, Qt 6 (base и webengine)."
    fi
    cmake -S . -B build-install -G Ninja -DCMAKE_BUILD_TYPE=Release -DLINUXCRAFT_TESTS=OFF -DCMAKE_INSTALL_PREFIX="$PREFIX"
    cmake --build build-install
    remove_local
    cmake --install build-install
    # Полный путь в ярлыке: ~/.local/bin есть в PATH не у всех.
    sed -i "s|^Exec=.*|Exec=\"$PREFIX/bin/linuxcraft\"|" "$PREFIX/share/applications/linuxcraft.desktop"
    refresh_menu
    say "Готово. LinuxCraft есть в меню приложений, команда: $PREFIX/bin/linuxcraft"
}

main() {
    for a in "$@"; do
        case "$a" in
            --deb) MODE=deb ;;
            --appimage) MODE=appimage ;;
            --source) MODE=source ;;
            --uninstall) uninstall; exit 0 ;;
            *) die "неизвестный параметр $a" ;;
        esac
    done
    [ "$(uname -s)" = Linux ] || die "программа работает только в Linux"
    if [ "$MODE" = source ]; then install_source; exit 0; fi
    [ "$(uname -m)" = x86_64 ] || die "готовые сборки есть только для x86_64. Скачай проект и запусти ./install.sh --source"
    has curl || has wget || die "нужен curl или wget"

    TMP=$(mktemp -d)
    trap 'rm -rf "$TMP"' EXIT
    find_release
    if [ "$MODE" = deb ] || { [ "$MODE" = auto ] && has apt-get && has dpkg; }; then
        if install_deb; then exit 0; fi
        [ "$MODE" = auto ] || die "пакет не подходит этой системе: нужны Ubuntu 24.04+ или Debian 13+. Попробуй --appimage"
        say "Для этой системы пакет .deb не подходит, ставлю AppImage"
    fi
    install_appimage
}

main "$@" # в самом конце: оборванная загрузка скрипта ничего не выполнит
