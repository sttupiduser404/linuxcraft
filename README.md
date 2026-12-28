<p align="center"><img src="packaging/icons/256x256/linuxcraft.png" width="160" alt="Пингвин из блока дёрна"></p>

# LinuxCraft

**Русский** · [English](README.en.md)

*Linux app that sets up a Minecraft server in a few clicks: downloads it, edits the config and gives you an address for friends. C++ / Qt 6.*

Программа для Linux, которая поднимает сервер Minecraft Java Edition. Выбираешь версию, а скачивание, Java, настройки и адрес для друзей она берёт на себя.

![Настройки сервера](docs/settings.png)

## Что умеет

- **Скачивает сервер** с официальных сайтов: Paper, Vanilla, Fabric, Forge и NeoForge. Контрольные суммы сверяет у всех, кроме Fabric: он их не публикует.
- **Ставит плагины и моды** из каталога Modrinth в один клик, вместе с нужными зависимостями и под твою версию.
- **Меняет версию игры.** Мир остаётся, а перед заменой его копия ложится в папку `backups`.
- **Управляет игроками:** админы, белый список, кик и бан.
- **Редактирует `server.properties`** через понятные поля. Есть и таблица со всеми параметрами. Комментарии и незнакомые параметры сохраняются.
- **Виден в локальных серверах.** Запущенный сервер сам появляется в «Сетевой игре» у всех в домашней сети.
- **Открывает сервер друзьям** через [playit.gg](https://playit.gg): без проброса портов и настройки роутера.
- **Подбирает Java.** Если нужной версии в системе нет, скачивает Eclipse Temurin в свою папку. Системная Java не меняется.
- **Говорит на русском и английском.** Язык переключается внизу слева.

![Каталог плагинов](docs/plugins.png)

![Игроки](docs/players.png)

## Установка

```sh
curl -fsSL https://raw.githubusercontent.com/sttupiduser404/linuxcraft/main/install.sh | sh
```

На Ubuntu 24.04+ и Debian 13+ скрипт поставит `.deb` и спросит пароль sudo. На остальных дистрибутивах поставит AppImage в `~/.local`, без sudo.

Файлы можно скачать и вручную со страницы [Releases](https://github.com/sttupiduser404/linuxcraft/releases). Удалить программу: `./install.sh --uninstall`, серверы и миры останутся.

> Сейчас доступна тестовая версия (alpha). Делай копии важных миров.

<details>
<summary>Собрать из исходников</summary>

Нужны компилятор C++20, CMake 3.21+ и Qt 6.2+ (модули Widgets, Network и по желанию WebEngine).

Скрипт поставит зависимости и соберёт программу сам (Debian, Ubuntu, Arch, Fedora, openSUSE):

```sh
git clone https://github.com/sttupiduser404/linuxcraft.git
cd linuxcraft
./install.sh --source
```

Или вручную:

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/linuxcraft
```

| Параметр | Что делает |
|---|---|
| `-DLINUXCRAFT_WEBVIEW=OFF` | Собрать без Qt WebEngine. Вход в playit.gg откроется в обычном браузере |
| `-DLINUXCRAFT_TESTS=OFF` | Не собирать тесты |
| `-DLINUXCRAFT_CONTACT=...` | Ссылка на репозиторий для User-Agent, её требует PaperMC. В форке укажи свою |

Тесты запускаются командой `ctest --test-dir build`. Интернет им не нужен. Пакеты собирают скрипты `packaging/build-deb.sh` и `packaging/build-appimage.sh`.
</details>

## Как позвать друзей

1. На вкладке «Друзья» нажми «Привязать аккаунт».
2. Войди в playit.gg и подтверди привязку. Это делается один раз.
3. Запусти сервер. Адрес появится на той же вкладке.

Google не разрешает вход во встроенных окнах, поэтому для него страница откроется в браузере.

![Адрес для друзей](docs/share.png)

## Где что лежит

Всё находится в `~/.local/share/linuxcraft`, выбранный язык в `~/.config/linuxcraft`:

| Папка | Содержимое |
|---|---|
| `servers/` | Серверы с мирами, плагинами и модами. Копии миров лежат внутри, в `backups/` |
| `java/` | Скачанные версии Java |
| `playit/` | Ключ playit.gg, агент и его журнал |
| `web/` | Куки встроенного окна входа |

Ключ и куки доступны только твоему пользователю. **Не выкладывай папки `playit/` и `web/`**: с ними можно попасть в твой аккаунт playit.gg. Пароль программа не сохраняет.

## Безопасность сервера

По адресу playit.gg может зайти кто угодно. Если играете только с друзьями, включи белый список. Выключать проверку лицензии (`online-mode`) без белого списка и плагина с паролями опасно: любой войдёт под ником админа.

Плагины и моды работают с правами твоего пользователя. Ставь только то, чему доверяешь.

## Лицензия

Код под лицензией [MIT](LICENSE). Серверы Minecraft, Java, дополнения и агент playit скачиваются с сайтов их авторов и распространяются на их условиях.

LinuxCraft не связан с Mojang, Microsoft, Modrinth и playit.gg. Not an official Minecraft product.
