<p align="center"><img src="packaging/icons/256x256/linuxcraft.png" width="160" alt="Пингвин из блока дёрна"></p>

# LinuxCraft

*Linux app that sets up a Minecraft server in a few clicks: downloads it, edits the config and gives you an address for friends. C++ / Qt 6. The interface is in Russian.*

Программа для Linux, которая поднимает сервер Minecraft Java Edition. Выбираешь версию, а скачивание, Java, настройки и адрес для друзей она берёт на себя.

![Настройки сервера](docs/settings.png)

## Что умеет

- **Скачивает сервер** Paper, Vanilla или Fabric с официальных сайтов. У Paper и Vanilla сверяет контрольную сумму, для Fabric её не публикуют.
- **Подбирает Java.** Если нужной версии в системе нет, скачивает Eclipse Temurin в свою папку. Системная Java не меняется.
- **Редактирует `server.properties`** через понятные поля. Есть и таблица со всеми параметрами. Комментарии и незнакомые параметры сохраняются.
- **Открывает сервер друзьям** через [playit.gg](https://playit.gg): без проброса портов и настройки роутера.
- **Показывает консоль**, список игроков и останавливает сервер с сохранением мира.

## Установка

```sh
git clone https://github.com/sttupiduser404/linuxcraft.git
cd linuxcraft
./install.sh
```

Скрипт знает Debian, Ubuntu, Arch, Fedora и openSUSE. Он спросит пароль sudo, чтобы поставить зависимости, а саму программу положит в `~/.local`.

<details>
<summary>Собрать вручную</summary>

Нужны компилятор C++20, CMake 3.21+ и Qt 6.2+ (модули Widgets, Network и по желанию WebEngine).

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

Тесты запускаются командой `ctest --test-dir build`. Интернет им не нужен.
</details>

## Как позвать друзей

1. На вкладке «Друзья» нажми «Привязать аккаунт».
2. Войди в playit.gg и подтверди привязку. Это делается один раз.
3. Запусти сервер. Адрес появится на той же вкладке.

Google не разрешает вход во встроенных окнах, поэтому для него страница откроется в браузере.

![Адрес для друзей](docs/share.png)

## Где что лежит

Всё находится в `~/.local/share/linuxcraft`:

| Папка | Содержимое |
|---|---|
| `servers/` | Серверы с мирами, плагинами и модами |
| `java/` | Скачанные версии Java |
| `playit/` | Ключ playit.gg, агент и его журнал |
| `web/` | Куки встроенного окна входа |

Ключ и куки доступны только твоему пользователю. **Не выкладывай папки `playit/` и `web/`**: с ними можно попасть в твой аккаунт playit.gg. Пароль программа не сохраняет.

## Безопасность сервера

По адресу playit.gg может зайти кто угодно. Если играете только с друзьями, включи белый список. Выключать проверку лицензии (`online-mode`) без белого списка и плагина с паролями опасно: любой войдёт под ником админа.

## Лицензия

Код под лицензией [MIT](LICENSE). Серверы Minecraft, Java и агент playit скачиваются с сайтов их авторов и распространяются на их условиях.

LinuxCraft не связан с Mojang, Microsoft и playit.gg. Not an official Minecraft product.
